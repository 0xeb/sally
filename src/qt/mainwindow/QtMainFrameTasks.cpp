// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainFrame.h"

#include "../controls/QtControlPainter.h"
#include "../dialogs/QtTaskListDialog.h"
#include "common/TaskRegistryPosix.h"
#include "resource.rh2"
#include "../app/QtProfileCatalog.h"

#include <QApplication>
#include <QTimer>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <unistd.h>
#include <signal.h>
#include <cerrno>

namespace sally::qt
{
namespace
{
std::optional<std::uint64_t> ProcessStart(int pid)
{
    std::ifstream file("/proc/" + std::to_string(pid) + "/stat");
    std::string line;
    if (!std::getline(file, line))
        return std::nullopt;
    const size_t close = line.rfind(')');
    if (close == std::string::npos || close + 2 >= line.size())
        return std::nullopt;
    if (line[close + 2] == 'Z' || line[close + 2] == 'X')
        return std::nullopt;
    std::istringstream rest(line.substr(close + 2));
    std::string field;
    for (int i = 3; i < 22 && rest >> field; i++)
        ;
    std::uint64_t start = 0;
    if (!(rest >> start))
        return std::nullopt;
    return start;
}

std::filesystem::path RegistryFolder()
{
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    const std::filesystem::path base = runtime != nullptr && *runtime != 0
                                           ? std::filesystem::path(runtime) / "sally"
                                           : std::filesystem::path("/tmp") / ("sally-" + std::to_string(getuid()));
    return base / "default";
}

std::uint64_t NowMs()
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::system_clock::now().time_since_epoch())
                                          .count());
}

class PosixTaskListSource final : public QtTaskListSource
{
public:
    explicit PosixTaskListSource(sally::tasks::TaskRegistry& registry) : registry_(registry) {}
    std::vector<sally::tasks::TaskProcess> List() override { return registry_.List(); }
    std::uint64_t Generation() override { return registry_.Generation(); }
    bool Request(int pid, sally::tasks::TaskCommand command) override { return registry_.Request(pid, command, NowMs()); }
    QDateTime StartedAt(std::uint64_t ticks) const override
    {
        double uptime = 0;
        if (std::FILE* file = std::fopen("/proc/uptime", "r"))
        {
            if (std::fscanf(file, "%lf", &uptime) != 1)
                uptime = 0;
            std::fclose(file);
        }
        const double perSecond = static_cast<double>(sysconf(_SC_CLK_TCK));
        const qint64 boot = QDateTime::currentMSecsSinceEpoch() - static_cast<qint64>(uptime * 1000);
        return QDateTime::fromMSecsSinceEpoch(boot + static_cast<qint64>(static_cast<double>(ticks) / perSecond * 1000));
    }
    [[noreturn]] void TerminateSelf() override { _exit(668); }

private:
    sally::tasks::TaskRegistry& registry_;
};
}

void QtMainFrame::StartTaskRegistry()
{
    tasks_ = std::make_unique<sally::tasks::TaskRegistry>(RegistryFolder(), ProcessStart, [](int pid) {
        return pid > 0 && (kill(pid, 0) == 0 || errno != ESRCH);
    });
    taskSource_ = std::make_unique<PosixTaskListSource>(*tasks_);
    const int pid = static_cast<int>(getpid());
    const auto start = ProcessStart(pid);
    const bool registered = start && tasks_->Register(pid, *start, true);
    if (spec_.profiles)
        spec_.profiles->unknownPeer = [self = QPointer<QtMainFrame>(this), registered, pid] {
            return !registered || !self || self->tasks_->HasUnknownProfilePeer(pid);
        };
    auto* poll = new QTimer(this);
    connect(poll, &QTimer::timeout, this, [this, pid] {
        const std::optional<sally::tasks::TaskCommand> command = tasks_->TakeRequest(pid, NowMs());
        if (!command)
            return;
        switch (*command)
        {
        case sally::tasks::TaskCommand::Highlight:
            QApplication::alert(this, 100);
            break;
        case sally::tasks::TaskCommand::Break:
            std::abort();
        case sally::tasks::TaskCommand::Terminate:
            _exit(666);
        }
    });
    poll->start(200);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this, pid] {
        if (tasks_)
            tasks_->Unregister(pid);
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
