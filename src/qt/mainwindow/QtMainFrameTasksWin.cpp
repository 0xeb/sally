// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainFrame.h"

#include "../app/QtWin32TaskListHub.h"
#include "../app/QtProfileCatalog.h"
#include "../controls/QtControlPainter.h"
#include "../dialogs/QtTaskListDialog.h"

#include <QCoreApplication>
#include <QDate>
#include <QTime>
#include <QTimer>

#include <vector>

namespace sally::qt
{
namespace
{
std::uint64_t PackLocalSystemTime(const SYSTEMTIME& st)
{
    const QDateTime dt(QDate(st.wYear, st.wMonth, st.wDay), QTime(st.wHour, st.wMinute, st.wSecond, st.wMilliseconds));
    return dt.isValid() ? static_cast<std::uint64_t>(dt.toMSecsSinceEpoch()) : 0u;
}

QDateTime UnpackLocalSystemTime(std::uint64_t packed)
{
    return packed != 0 ? QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(packed)) : QDateTime::currentDateTime();
}

class Win32TaskListSource final : public QtTaskListSource
{
public:
    explicit Win32TaskListSource(Win32TaskListCore& core) : core_(core) {}

    std::vector<sally::tasks::TaskProcess> List() override
    {
        std::vector<CProcessListItem> raw(MAX_TL_ITEMS);
        DWORD stateUid = 0;
        const int count = core_.GetItems(raw.data(), &stateUid);
        generation_ = stateUid;
        std::vector<sally::tasks::TaskProcess> out;
        out.reserve(static_cast<size_t>(count > 0 ? count : 0));
        for (int i = 0; i < count; i++)
        {
            sally::tasks::TaskProcess proc;
            proc.pid = static_cast<int>(raw[static_cast<size_t>(i)].PID);
            proc.start = PackLocalSystemTime(raw[static_cast<size_t>(i)].StartTime);
            proc.order = static_cast<std::uint64_t>(i);
            out.push_back(proc);
        }
        return out;
    }

    std::uint64_t Generation() override
    {
        DWORD stateUid = 0;
        core_.GetItems(nullptr, &stateUid);
        generation_ = stateUid;
        return generation_;
    }

    bool Request(int pid, sally::tasks::TaskCommand command) override
    {
        DWORD todo = 0;
        switch (command)
        {
        case sally::tasks::TaskCommand::Highlight:
            todo = TASKLIST_TODO_HIGHLIGHT;
            break;
        case sally::tasks::TaskCommand::Break:
            todo = TASKLIST_TODO_BREAK;
            break;
        case sally::tasks::TaskCommand::Terminate:
            todo = TASKLIST_TODO_TERMINATE;
            break;
        }
        if (todo == 0)
            return false;
        return core_.FireEvent(todo, static_cast<DWORD>(pid)) != FALSE;
    }

    QDateTime StartedAt(std::uint64_t start) const override
    {
        return UnpackLocalSystemTime(start);
    }

    [[noreturn]] void TerminateSelf() override
    {
        Win32TaskListCore::TerminateCurrentProcess(668);
    }

private:
    Win32TaskListCore& core_;
    std::uint64_t generation_ = 0;
};
}

void QtMainFrame::StartTaskRegistry()
{
    QtWin32TaskListHub& hub = QtWin32TaskListHub::Instance();
    if (!hub.EnsureInit())
        return;
    if (spec_.profiles)
        spec_.profiles->unknownPeer = [] { return QtWin32TaskListHub::Instance().Core().HasUnknownProfilePeer(); };
    hub.SetHighlightTarget(this);
    taskSource_ = std::make_unique<Win32TaskListSource>(hub.Core());

    QPointer<QtMainFrame> self(this);
    QTimer::singleShot(0, this, [self] {
        if (self != nullptr)
            QtWin32TaskListHub::Instance().MarkRunning(self.data());
    });

    connect(qApp, &QCoreApplication::aboutToQuit, this, [] {
        QtWin32TaskListHub& h = QtWin32TaskListHub::Instance();
        h.Core().SetProcessState(PROCESS_STATE_ENDING, nullptr);
        h.Shutdown();
    });
}

void QtMainFrame::OpenTaskList()
{
    const CLanguageCatalog* catalog = spec_.client.catalog;
    if (catalog == nullptr || !taskSource_ || QtTaskListDialog::Template(*catalog) == nullptr)
        return;
    auto* dialog = new QtTaskListDialog(*catalog, *taskSource_, QtControls(), this);
    dialog->Open([dialog](int) { dialog->deleteLater(); });
}
}
