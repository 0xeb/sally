// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#if defined(__linux__)

#include "../QtNetworkServices.h"

#include "common/SalWinTypes.h"
#include "linux/PosixPath.h"
#include "linux/PosixVolumes.h"
#include "texts.rh2"

#include <QCoreApplication>
#include <QMetaObject>
#include <dlfcn.h>

#include <atomic>
#include <mutex>
#include <system_error>
#include <thread>

namespace sally::qt
{
namespace
{
struct GErrorView
{
    std::uint32_t domain;
    int code;
    char* message;
};

constexpr int IoNotFound = 1, IoInvalidArgument = 13, IoPermissionDenied = 14, IoNotSupported = 15, IoAlreadyMounted = 17,
              IoCancelled = 19, IoTimedOut = 24, IoHostNotFound = 28, IoFailedHandled = 30;
constexpr int OperationHandled = 0, OperationAborted = 1;
constexpr unsigned AskAnonymousSupported = 16;
constexpr int PasswordSaveNever = 0;

using ReadyCallback = void (*)(void* source, void* result, void* data);

struct Gio
{
    void* (*fileNewForUri)(const char*);
    void (*fileMountEnclosingVolume)(void* file, int flags, void* operation, void* cancellable, ReadyCallback, void*);
    int (*fileMountEnclosingVolumeFinish)(void* file, void* result, GErrorView**);
    char* (*fileGetPath)(void* file);
    void* (*fileEnumerateChildren)(void* file, const char* attributes, int flags, void* cancellable, GErrorView**);
    void* (*enumeratorNextFile)(void* enumerator, void* cancellable, GErrorView**);
    const char* (*infoGetAttributeString)(void* info, const char* attribute);
    void* (*mountOperationNew)();
    void (*setUsername)(void*, const char*);
    void (*setDomain)(void*, const char*);
    void (*setPassword)(void*, const char*);
    void (*setPasswordSave)(void*, int);
    void (*setAnonymous)(void*, int);
    void (*reply)(void*, int);
    void* (*cancellableNew)();
    void (*cancellableCancel)(void*);
    std::uint32_t (*ioErrorQuark)();
    void* (*objectRef)(void*);
    void (*objectUnref)(void*);
    unsigned long (*signalConnectData)(void*, const char*, void (*)(), void*, void (*)(void*, void*), int);
    void (*signalStopEmissionByName)(void*, const char*);
    void* (*contextNew)();
    void (*contextUnref)(void*);
    void (*contextPush)(void*);
    void (*contextPop)(void*);
    int (*contextIteration)(void*, int mayBlock);
    void (*contextWakeup)(void*);
    void (*errorFree)(GErrorView*);
    void (*free)(void*);

    static const Gio* Load()
    {
        static const Gio* const loaded = []() -> const Gio* {
            static Gio gio;
            void* const library = dlopen("libgio-2.0.so.0", RTLD_LAZY | RTLD_LOCAL | RTLD_NODELETE);
            if (library == nullptr)
                return nullptr;
            bool all = true;
            auto take = [library, &all](auto& function, const char* name) {
                function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(dlsym(library, name));
                all = all && function != nullptr;
            };
            take(gio.fileNewForUri, "g_file_new_for_uri");
            take(gio.fileMountEnclosingVolume, "g_file_mount_enclosing_volume");
            take(gio.fileMountEnclosingVolumeFinish, "g_file_mount_enclosing_volume_finish");
            take(gio.fileGetPath, "g_file_get_path");
            take(gio.fileEnumerateChildren, "g_file_enumerate_children");
            take(gio.enumeratorNextFile, "g_file_enumerator_next_file");
            take(gio.infoGetAttributeString, "g_file_info_get_attribute_string");
            take(gio.mountOperationNew, "g_mount_operation_new");
            take(gio.setUsername, "g_mount_operation_set_username");
            take(gio.setDomain, "g_mount_operation_set_domain");
            take(gio.setPassword, "g_mount_operation_set_password");
            take(gio.setPasswordSave, "g_mount_operation_set_password_save");
            take(gio.setAnonymous, "g_mount_operation_set_anonymous");
            take(gio.reply, "g_mount_operation_reply");
            take(gio.cancellableNew, "g_cancellable_new");
            take(gio.cancellableCancel, "g_cancellable_cancel");
            take(gio.ioErrorQuark, "g_io_error_quark");
            take(gio.objectRef, "g_object_ref");
            take(gio.objectUnref, "g_object_unref");
            take(gio.signalConnectData, "g_signal_connect_data");
            take(gio.signalStopEmissionByName, "g_signal_stop_emission_by_name");
            take(gio.contextNew, "g_main_context_new");
            take(gio.contextUnref, "g_main_context_unref");
            take(gio.contextPush, "g_main_context_push_thread_default");
            take(gio.contextPop, "g_main_context_pop_thread_default");
            take(gio.contextIteration, "g_main_context_iteration");
            take(gio.contextWakeup, "g_main_context_wakeup");
            take(gio.errorFree, "g_error_free");
            take(gio.free, "g_free");
            return all ? &gio : nullptr;
        }();
        return loaded;
    }
};

std::string Uri(const SmbLocation& location) { return SalUtf8FromWide(SmbShareUrl(location, true)); }

struct Mailbox
{
    std::mutex lock;
    void* context = nullptr;
    void* cancellable = nullptr;
    bool cancelled = false;
    bool answered = false;
    std::optional<QtShareLogon> logon;
    std::wstring share;
};

class LinuxShareConnection final : public QtShareConnection, public std::enable_shared_from_this<LinuxShareConnection>
{
public:
    LinuxShareConnection(const Gio& gio, QtShareRequest request)
        : gio_(gio), location_(request.location), mail_(std::make_shared<Mailbox>()), request_(std::move(request))
    {
    }

    bool Start()
    {
        try
        {
            std::thread([self = shared_from_this()] { self->Run(); }).detach();
            return true;
        }
        catch (const std::system_error&)
        {
            return false;
        }
    }

    void Cancel() override
    {
        ended_ = true;
        request_ = QtShareRequest();
        void* cancellable = nullptr;
        {
            const std::lock_guard<std::mutex> held(mail_->lock);
            mail_->cancelled = true;
            if (mail_->context != nullptr)
                gio_.contextWakeup(mail_->context);
            if (mail_->cancellable != nullptr)
                cancellable = gio_.objectRef(mail_->cancellable);
        }
        if (cancellable != nullptr)
        {
            gio_.cancellableCancel(cancellable);
            gio_.objectUnref(cancellable);
        }
    }

    void Finish(const QtShareResult& result)
    {
        if (ended_)
            return;
        ended_ = true;
        const auto done = std::move(request_.done);
        request_ = QtShareRequest();
        if (done)
            done(result);
    }

private:

    template <class Call>
    void OnWindowThread(Call call)
    {
        const std::lock_guard<std::mutex> held(mail_->lock);
        if (!mail_->cancelled && QCoreApplication::instance() != nullptr)
            QMetaObject::invokeMethod(QCoreApplication::instance(), std::move(call), Qt::QueuedConnection);
    }

    bool Cancelled() const
    {
        const std::lock_guard<std::mutex> held(mail_->lock);
        return mail_->cancelled;
    }

    bool WaitForAnswer()
    {
        for (;;)
        {
            {
                const std::lock_guard<std::mutex> held(mail_->lock);
                if (mail_->cancelled)
                    return false;
                if (mail_->answered)
                {
                    mail_->answered = false;
                    return true;
                }
            }
            gio_.contextIteration(context_, 1);
        }
    }

    void Answer(const std::function<void(Mailbox&)>& write)
    {
        const std::lock_guard<std::mutex> held(mail_->lock);
        write(*mail_);
        mail_->answered = true;
        if (mail_->context != nullptr)
            gio_.contextWakeup(mail_->context);
    }

    static void AskPassword(void* operation, const char*, const char* user, const char* domain, unsigned flags, void* self)
    {
        static_cast<LinuxShareConnection*>(self)->OnAskPassword(operation, user, domain, flags);
    }

    void OnAskPassword(void* operation, const char* user, const char* domain, unsigned flags)
    {
        gio_.signalStopEmissionByName(operation, "ask-password");
        QtShareLogon logon;
        if (serverLogon_ && !tried_)
            logon = *serverLogon_;
        else if (location_.hasPassword && !tried_)
            logon = {location_.domain, location_.user, location_.password};
        else
        {
            QtShareLogon suggested = last_;
            if (suggested.user.empty())
            {
                suggested.user = !location_.user.empty() ? location_.user : SalWideFromUtf8(user != nullptr ? user : "");
                suggested.domain = !location_.user.empty() ? location_.domain : SalWideFromUtf8(domain != nullptr ? domain : "");
            }
            suggested.password.clear();
            OnWindowThread([self = shared_from_this(), suggested, refused = tried_] {
                if (self->ended_ || !self->request_.askLogon)
                    return;
                self->request_.askLogon(suggested, refused, [self](std::optional<QtShareLogon> answer) {
                    self->Answer([&answer](Mailbox& mail) { mail.logon = std::move(answer); });
                });
            });
            std::optional<QtShareLogon> answer;
            if (WaitForAnswer())
            {
                const std::lock_guard<std::mutex> held(mail_->lock);
                answer.swap(mail_->logon);
            }
            if (!answer)
            {
                gaveUp_ = true;
                gio_.reply(operation, OperationAborted);
                return;
            }
            logon = std::move(*answer);
        }
        tried_ = true;
        last_ = {logon.domain, logon.user, std::wstring()};
        used_ = logon;
        const bool anonymous = logon.user.empty() && logon.password.empty() && (flags & AskAnonymousSupported) != 0;
        gio_.setAnonymous(operation, anonymous ? 1 : 0);
        gio_.setUsername(operation, SalUtf8FromWide(logon.user).c_str());
        gio_.setDomain(operation, SalUtf8FromWide(logon.domain).c_str());
        gio_.setPassword(operation, SalUtf8FromWide(logon.password).c_str());
        gio_.setPasswordSave(operation, PasswordSaveNever);
        gio_.reply(operation, OperationHandled);
    }

    struct Ready
    {
        const Gio& gio;
        bool done = false;
        GErrorView* error = nullptr;
    };

    bool Succeeded(GErrorView* error, QtShareResult& result)
    {
        if (error == nullptr)
            return true;
        const bool io = error->domain == gio_.ioErrorQuark();
        const int code = io ? error->code : 0;
        if (code != IoAlreadyMounted)
        {
            result.cancelled = gaveUp_ || code == IoCancelled || code == IoFailedHandled;
            switch (code)
            {
            case IoNotFound: result.error = ERROR_BAD_NET_NAME; break;
            case IoPermissionDenied: result.error = tried_ ? ERROR_LOGON_FAILURE : ERROR_ACCESS_DENIED; break;
            case IoInvalidArgument: result.error = ERROR_BAD_NET_NAME; break;
            case IoTimedOut:
            case IoHostNotFound: result.error = ERROR_BAD_NETPATH; break;
            case IoNotSupported: result.textId = IDS_SHARE_NEEDS_GVFS; break;
            default:
                result.error = ERROR_BAD_NETPATH;
                result.text = SalWideFromUtf8(error->message != nullptr ? error->message : "");
                break;
            }
        }
        gio_.errorFree(error);
        return code == IoAlreadyMounted;
    }

    bool Mount(const std::string& uri, QtShareResult& result)
    {
        void* const file = gio_.fileNewForUri(uri.c_str());
        void* const operation = gio_.mountOperationNew();
        gio_.signalConnectData(operation, "ask-password", reinterpret_cast<void (*)()>(&LinuxShareConnection::AskPassword), this, nullptr, 0);
        Ready ready{gio_};
        gio_.fileMountEnclosingVolume(
            file, 0, operation, cancellable_,
            [](void* source, void* answer, void* data) {
                auto& r = *static_cast<Ready*>(data);
                r.gio.fileMountEnclosingVolumeFinish(source, answer, &r.error);
                r.done = true;
            },
            &ready);
        while (!ready.done)
            gio_.contextIteration(context_, 1);
        gio_.objectUnref(operation);
        gio_.objectUnref(file);
        return Succeeded(ready.error, result);
    }

    bool ListShares(const std::string& uri, std::vector<std::wstring>& shares, QtShareResult& result)
    {
        void* const file = gio_.fileNewForUri(uri.c_str());
        GErrorView* error = nullptr;
        void* const list = gio_.fileEnumerateChildren(file, "standard::name,standard::display-name,standard::target-uri", 0, cancellable_, &error);
        if (list != nullptr)
        {
            while (void* const info = gio_.enumeratorNextFile(list, cancellable_, &error))
            {
                SmbLocation held;
                std::wstring name;
                const char* target = gio_.infoGetAttributeString(info, "standard::target-uri");
                if (target != nullptr && SmbParseUrl(SalWideFromUtf8(target), held) == SmbParse::Ok)
                    name = held.share;
                if (name.empty())
                {
                    const char* shown = gio_.infoGetAttributeString(info, "standard::display-name");
                    name = SalWideFromUtf8(shown != nullptr ? shown : "");
                }
                if (!name.empty() && name.back() != L'$')
                    shares.push_back(name);
                gio_.objectUnref(info);
            }
            gio_.objectUnref(list);
        }
        gio_.objectUnref(file);
        if (!Succeeded(error, result))
            return false;
        if (shares.empty())
            result.error = ERROR_BAD_NET_NAME;
        return !shares.empty();
    }

    bool ChooseShare(QtShareResult& result)
    {
        std::vector<std::wstring> shares;
        const std::string uri = Uri(location_);
        if (!Mount(uri, result) || !ListShares(uri, shares, result))
            return false;
        OnWindowThread([self = shared_from_this(), shares] {
            if (self->ended_ || !self->request_.chooseShare)
                return;
            self->request_.chooseShare(shares, [self](const std::wstring& share) {
                self->Answer([&share](Mailbox& mail) { mail.share = share; });
            });
        });
        if (WaitForAnswer())
        {
            const std::lock_guard<std::mutex> held(mail_->lock);
            location_.share = mail_->share;
        }
        result.cancelled = location_.share.empty();
        serverLogon_.swap(used_);
        tried_ = false;
        return !result.cancelled;
    }

    std::wstring LocalPath()
    {
        void* const file = gio_.fileNewForUri(Uri(location_).c_str());
        std::wstring path;
        if (char* local = gio_.fileGetPath(file))
        {
            path = SalWidePathFromPosix(local);
            gio_.free(local);
            for (const std::wstring& folder : location_.folders)
                path += L"/" + folder;
        }
        gio_.objectUnref(file);
        return path;
    }

    void Run()
    {
        context_ = gio_.contextNew();
        cancellable_ = gio_.cancellableNew();
        gio_.contextPush(context_);
        {
            const std::lock_guard<std::mutex> held(mail_->lock);
            mail_->context = context_;
            mail_->cancellable = cancellable_;
        }
        QtShareResult result;
        if (!Cancelled() && (!location_.share.empty() || ChooseShare(result)) && Mount(Uri(location_), result))
        {
            result = QtShareResult();
            result.path = LocalPath();
            if (result.path.empty())
                result.textId = IDS_SHARE_NEEDS_GVFS;
        }
        {
            const std::lock_guard<std::mutex> held(mail_->lock);
            mail_->context = nullptr;
            mail_->cancellable = nullptr;
        }
        gio_.contextPop(context_);
        gio_.objectUnref(cancellable_);
        gio_.contextUnref(context_);
        OnWindowThread([self = shared_from_this(), result] { self->Finish(result); });
    }

    const Gio& gio_;
    SmbLocation location_;
    void* context_ = nullptr;
    void* cancellable_ = nullptr;
    bool tried_ = false, gaveUp_ = false;
    QtShareLogon last_;
    std::optional<QtShareLogon> used_, serverLogon_;
    const std::shared_ptr<Mailbox> mail_;
    QtShareRequest request_;
    bool ended_ = false;
};

class NoShareConnection final : public QtShareConnection
{
public:
    explicit NoShareConnection(std::function<void(const QtShareResult&)> done) : done_(std::move(done)) {}
    void Cancel() override { done_ = nullptr; }
    static std::shared_ptr<QtShareConnection> Say(QtShareRequest request, const QtShareResult& result)
    {
        const auto connection = std::make_shared<NoShareConnection>(std::move(request.done));
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [connection, result] {
                if (const auto done = std::move(connection->done_))
                    done(result);
            },
            Qt::QueuedConnection);
        return connection;
    }

private:
    std::function<void(const QtShareResult&)> done_;
};
}

std::wstring QtPlatformMountedShare(const SmbLocation& location)
{
    return SmbMountedPath(SalSmbMounts(), location);
}

std::shared_ptr<QtShareConnection> QtPlatformConnectShare(QtShareRequest request)
{
    QtShareResult failed;
    const Gio* const gio = Gio::Load();
    if (gio == nullptr)
    {
        failed.textId = IDS_SHARE_NEEDS_GVFS;
        return NoShareConnection::Say(std::move(request), failed);
    }
    const auto done = request.done;
    const auto connection = std::make_shared<LinuxShareConnection>(*gio, std::move(request));
    if (connection->Start())
        return connection;
    failed.error = ERROR_NO_SYSTEM_RESOURCES;
    QtShareRequest again;
    again.done = done;
    return NoShareConnection::Say(std::move(again), failed);
}
}

#endif
