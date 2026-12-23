// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtInstanceHandover.h"
#include "common/SalSync.h"
#include "QtWin32TaskListHub.h"
#include "common/ConfigProfile.h"
#include "common/IProcess.h"
#include "registry_names.h"

#include <QApplication>
#include <QCoreApplication>
#include <QMetaObject>
#include <QTimer>

namespace sally::qt
{
QtWin32TaskListHub& QtWin32TaskListHub::Instance()
{
    static QtWin32TaskListHub hub;
    return hub;
}

DWORD QtWin32TaskListHub::GetSalmonPidThunk(void* ctx)
{
    return static_cast<QtWin32TaskListHub*>(ctx)->salmonPid_;
}

void QtWin32TaskListHub::OnHighlightThunk(void* ctx)
{
    auto* hub = static_cast<QtWin32TaskListHub*>(ctx);
    QCoreApplication* app = QCoreApplication::instance();
    if (app == nullptr)
        return;
    QMetaObject::invokeMethod(
        app,
        [hub] {
            if (QWidget* w = hub->highlightTarget_.data())
            {
                QApplication::alert(w, 100);
                if (w->testAttribute(Qt::WA_WState_Created))
                    FlashWindow(reinterpret_cast<HWND>(w->winId()), TRUE);
            }
        },
        Qt::QueuedConnection);
}

void QtWin32TaskListHub::OnBreakThunk(void*)
{
    RaiseException(SALLY_EXCEPTION_BREAK, 0, 0, nullptr);
}

void QtWin32TaskListHub::OnActivationPendingThunk(void* ctx)
{
    auto* hub = static_cast<QtWin32TaskListHub*>(ctx);
    QCoreApplication* app = QCoreApplication::instance();
    if (app == nullptr)
        return;
    QMetaObject::invokeMethod(
        app, [hub] { hub->DrainActivation(); }, Qt::QueuedConnection);
}

bool QtWin32TaskListHub::EnsureInit()
{
    if (core_.IsInitialized())
        return true;
    Win32TaskListHooks hooks;
    hooks.getSalmonPid = GetSalmonPidThunk;
    hooks.onHighlight = OnHighlightThunk;
    hooks.onBreak = OnBreakThunk;
    hooks.onActivationPending = OnActivationPendingThunk;
    hooks.context = this;
    return core_.Init(hooks) != FALSE;
}

void QtWin32TaskListHub::Shutdown()
{
    take_ = {};
    highlightTarget_.clear();
    core_.Shutdown();
}

void QtWin32TaskListHub::SetHighlightTarget(QWidget* frame)
{
    highlightTarget_ = frame;
}

void QtWin32TaskListHub::SetActivationListener(QtInstanceHandover::Take take)
{
    take_ = std::move(take);
    if (EnsureInit())
    {
        HWND hwnd = highlightTarget_ != nullptr && highlightTarget_->testAttribute(Qt::WA_WState_Created)
                        ? reinterpret_cast<HWND>(highlightTarget_->winId())
                        : nullptr;
        core_.SetProcessState(PROCESS_STATE_RUNNING, hwnd);
        DrainActivation();
    }
}

void QtWin32TaskListHub::ClearActivationListener()
{
    take_ = {};
}

void QtWin32TaskListHub::MarkRunning(QWidget* frame)
{
    highlightTarget_ = frame;
    if (!core_.IsInitialized())
        return;
    HWND hwnd = frame != nullptr && frame->testAttribute(Qt::WA_WState_Created)
                    ? reinterpret_cast<HWND>(frame->winId())
                    : nullptr;
    core_.SetProcessState(PROCESS_STATE_RUNNING, hwnd);
}

void QtWin32TaskListHub::SetSalmonPid(DWORD salmonPid)
{
    salmonPid_ = salmonPid;
    if (core_.IsInitialized())
        core_.SetSalmonPid(salmonPid);
}

void QtWin32TaskListHub::DrainActivation()
{
    if (!core_.IsInitialized() || !take_)
        return;
    if (core_.TryConsumePendingActivationRequest(lastRequestUID_, take_))
        return;
    if (!retryScheduled_ && core_.HasPendingActivationRequest(lastRequestUID_))
    {
        retryScheduled_ = true;
        QTimer::singleShot(50, QCoreApplication::instance(), [this] {
            retryScheduled_ = false;
            DrainActivation();
        });
    }
}

namespace
{
class Win32InstanceHandover final : public QtInstanceHandover
{
public:
    explicit Win32InstanceHandover(const std::wstring& profile) : profile_(profile)
    {
        const auto root = profile.empty() ? std::wstring(SAL_REG_ROOT_SALLY_CURRENT_W) :
                                            sally::profile::ProfileRegistryRoot(SAL_REG_ROOT_SALLY_CURRENT_W, profile);
        root_ = GlobalAddAtomW(root.c_str());
    }
    RegistryResult BeginStartup() override
    {
        std::wstring sid;
        std::vector<uint8_t> binary;
        const auto user = GetWin32Process()->GetCurrentUserId(binary, sid);
        if (!user.success) return RegistryResult::Error(user.errorCode);
        const auto prefix = profile::ProfileObjectPrefix(sid, SAL_REG_ROOT_SALLY_CURRENT_W);
        const auto name = profile::ProfileUsageName(prefix, profile_) + L".Startup";
        const HANDLE gate = SalOpenNamedMutexForWait(name.c_str());
        if (!gate) return RegistryResult::Error(GetLastError());
        const DWORD wait = SalWaitForSingleObject(gate, 30000);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
        {
            const DWORD error = wait == WAIT_TIMEOUT ? ERROR_BUSY : GetLastError();
            SalCloseMutex(gate);
            return RegistryResult::Error(error);
        }
        startup_ = gate;
        return RegistryResult::Ok();
    }
    void EndStartup() override
    {
        if (startup_)
        {
            SalReleaseMutex(startup_);
            SalCloseMutex(startup_);
            startup_ = nullptr;
        }
    }
    bool PublishRoot(QWidget& frame) override
    {
        return root_ && SetPropW(reinterpret_cast<HWND>(frame.winId()), L"Sally.ConfigurationRoot",
                                reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(root_)));
    }
    ~Win32InstanceHandover() override
    {
        EndStartup();
        if (listening_)
            QtWin32TaskListHub::Instance().ClearActivationListener();
        if (root_) GlobalDeleteAtom(root_);
    }

    bool HandOver(const sally::cmdline::CommandLineRequest& request, int  ) override
    {
        QtWin32TaskListHub& hub = QtWin32TaskListHub::Instance();
        if (!hub.EnsureInit())
            return false;
        const auto matches = [this](HWND window, DWORD pid) {
            DWORD owner = 0;
            GetWindowThreadProcessId(window, &owner);
            return root_ && owner == pid && reinterpret_cast<ULONG_PTR>(GetPropW(window, L"Sally.ConfigurationRoot")) == root_;
        };
        const bool taken = hub.Core().ActivateRunningInstance(&request, matches) != FALSE;
        if (taken)
            hub.Shutdown();
        return taken;
    }

    bool Listen(Take take) override
    {
        QtWin32TaskListHub& hub = QtWin32TaskListHub::Instance();
        if (!hub.EnsureInit())
            return false;
        listening_ = true;
        hub.SetActivationListener(std::move(take));
        return true;
    }

private:
    std::wstring profile_;
    HANDLE startup_ = nullptr;
    ATOM root_ = 0;
    bool listening_ = false;
};
}

std::unique_ptr<QtInstanceHandover> MakeInstanceHandover(const std::wstring& profile, const std::string&)
{
    return std::make_unique<Win32InstanceHandover>(profile);
}
}
