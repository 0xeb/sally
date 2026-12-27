// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtUpdateApply.h"
#include "QtUpdatePlatform.h"
#include "../controls/QtControlPainter.h"
#include "../dialogs/QtDialogControls.h"
#include "../dialogs/QtDialogHost.h"
#include "../platform/QtPlatformServices.h"
#include "common/lang/LanguageCatalog.h"
#include "common/update/PlatformUpdateFileOps.h"
#include "common/update/UpdateInstall.h"
#include "common/update/UpdatePackage.h"
#include "common/update/UpdatePlatform.h"
#include "common/update/UpdaterCommand.h"
#include "salupdate/salupdate.rh"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <initializer_list>
#include <filesystem>
#include <memory>

namespace sally::qt
{
namespace
{
using namespace Sally::Update;

constexpr DWORD kSallyExitTimeoutMs = 60 * 1000;
constexpr DWORD kFolderIdleTimeoutMs = 30 * 1000;

std::wstring Wide(const std::string& utf8)
{
    return QString::fromUtf8(utf8.data(), static_cast<int>(utf8.size())).toStdWString();
}

class Texts
{
public:
    Texts()
    {
        const std::filesystem::path english =
            std::filesystem::path(QtPlatformDataDirectory().toStdWString()) / "utils" / "lang" / "english.json";
        std::string error;
        if (!catalog_.LoadFiles(english, english, error))
            loaded_ = false;
    }
    std::wstring Get(unsigned id, const wchar_t* fallback, std::initializer_list<std::wstring> values = {}) const
    {
        const std::wstring* found = loaded_ ? catalog_.FindStringPointer(id) : nullptr;
        std::wstring text = found != nullptr ? *found : fallback;
        size_t from = 0;
        for (const std::wstring& value : values)
        {
            const size_t at = text.find(L"%s", from);
            if (at == std::wstring::npos)
                break;
            text.replace(at, 2, value);
            from = at + value.size();
        }
        return text;
    }

private:
    CLanguageCatalog catalog_;
    bool loaded_ = true;
};

class UpdateLog
{
public:
    explicit UpdateLog(const std::wstring& resultFile)
        : path_(QDir(QFileInfo(QString::fromStdWString(resultFile)).absolutePath()).filePath(QStringLiteral("sally-qt-update.log")))
    {
    }
    void Add(const std::wstring& text) const
    {
        QFile file(path_);
        if (file.open(QIODevice::Append | QIODevice::Text))
            file.write((QDateTime::currentDateTime().toString(Qt::ISODate) + QLatin1Char(' ') + QString::fromStdWString(text) +
                        QLatin1Char('\n'))
                           .toUtf8());
    }

private:
    QString path_;
};

SalLangDialog ProgressTemplate(const std::wstring& title)
{
    SalLangDialog d;
    d.Name = "SallyUpdateProgress";
    d.Style = {"WS_POPUP", "WS_CAPTION", "DS_MODALFRAME", "DS_SETFONT", "DS_FIXEDSYS"};
    d.Caption = title;
    d.HasFont = true;
    d.Font.Face = L"MS Shell Dlg 2";
    d.Font.Size = 8;
    d.Font.Weight = 400;
    d.Rect = {0, 0, 250, 44};
    SalLangControl text;
    text.Name = "text";
    text.Id = 100;
    text.Class = L"Static";
    text.Style = {"WS_CHILD", "WS_VISIBLE", "SS_LEFT", "SS_NOPREFIX"};
    text.Rect = {8, 7, 234, 10};
    d.Controls.push_back(text);
    SalLangControl bar;
    bar.Name = "bar";
    bar.Id = 101;
    bar.Class = L"Static";
    bar.Style = {"WS_CHILD", "WS_VISIBLE"};
    bar.Rect = {8, 22, 234, 12};
    d.Controls.push_back(bar);
    return d;
}

class ProgressWindow final : public QtDialogHost
{
public:
    explicit ProgressWindow(const std::wstring& title) : QtDialogHost(ProgressTemplate(title), QtControls(), nullptr)
    {
        setObjectName(QStringLiteral("updateProgress"));
        bar_ = ReplaceControl<QtDialogProgressBar>(101);
        MakeModelessWindow();
        setWindowFlags(Qt::Window | Qt::CustomizeWindowHint | Qt::WindowTitleHint);
        setWindowIcon(QIcon(QStringLiteral(":/sally/main-icon")));
    }
    void Set(const std::wstring& text, size_t done, size_t total)
    {
        if (QtDialogControl* c = Control(100))
            c->SetText(text);
        if (bar_ != nullptr)
        {
            bar_->SetVisible(total > 0);
            if (total > 0)
                bar_->SetProgress(static_cast<int>(std::min(done, total) * 1000 / total));
        }
        Repaint();
    }
    void Command(std::uint32_t) override {}

private:
    QtDialogProgressBar* bar_ = nullptr;
};

class Host : public IUpdateHost
{
public:
    Host(const UpdateLog& log, std::function<void(InstallStage, size_t, size_t)> report) : log_(log), report_(std::move(report)) {}
    void Log(const std::wstring& text) override { log_.Add(text); }
    void Progress(InstallStage stage, size_t done, size_t total) override
    {
        if (report_)
            report_(stage, done, total);
    }

private:
    const UpdateLog& log_;
    std::function<void(InstallStage, size_t, size_t)> report_;
};

std::wstring Release(const UpdaterCommand& command)
{
    const std::wstring files = StagedFilesFolder(command.Staging);
    return command.Root.empty() || command.Root == L"." ? files : JoinPath(files, command.Root);
}
}

bool QtIsUpdateApply(const std::vector<std::string>& utf8Arguments)
{
    return utf8Arguments.size() > 1 && utf8Arguments[1] == "--apply";
}

int QtRunUpdateApply(int argc, char* argv[], const std::vector<std::string>& utf8Arguments)
{
    std::vector<std::wstring> arguments;
    for (size_t i = 1; i < utf8Arguments.size(); ++i)
        arguments.push_back(Wide(utf8Arguments[i]));
    UpdaterCommand command;
    std::wstring error;
    if (!ParseUpdaterCommand(arguments, command, error) || command.Mode != UpdaterMode::Apply || command.Entry.empty())
        return 2;

    QApplication application(argc, argv);
    const Texts texts;
    const UpdateLog log(command.ResultFile);
    log.Add(L"apply " + Release(command) + L" -> " + command.InstallRoot);
    UpdateResult result;
    result.InstallRoot = command.InstallRoot;
    result.FromVersion = command.FromVersion;
    result.ToVersion = command.ToVersion;

    std::unique_ptr<ProgressWindow> window;
    if (command.Progress)
    {
        window = std::make_unique<ProgressWindow>(texts.Get(IDS_UPDATER_TITLE, L"Sally Update"));
        window->Set(texts.Get(IDS_UPDATER_WAITING, L"Waiting for Sally to close..."), 0, 0);
        window->Open(nullptr);
        window->raise();
        window->activateWindow();
    }
    QPointer<ProgressWindow> shown(window.get());
    const auto report = [&texts, shown, version = command.ToVersion](InstallStage stage, size_t done, size_t total) {
        std::wstring text = stage == InstallStage::Waiting
                                ? texts.Get(IDS_UPDATER_WAITING, L"Waiting for Sally to close...")
                                : texts.Get(IDS_UPDATER_INSTALLING, L"Installing Sally %s...", {version});
        if (stage == InstallStage::Installing && total > 0)
            text += L" " + std::to_wstring(done) + L"/" + std::to_wstring(total) + L" (" + std::to_wstring(done * 100 / total) + L" %)";
        QMetaObject::invokeMethod(QCoreApplication::instance(), [shown, text, done, total] {
            if (shown != nullptr)
                shown->Set(text, done, total);
        }, Qt::QueuedConnection);
    };

    FolderWait wait = FolderWait::Idle;
    QThread* worker = QThread::create([&] {
        Host host(log, report);
        wait = WaitForInstallFolder(command.WaitPids, command.InstallRoot, static_cast<DWORD>(QCoreApplication::applicationPid()),
                                    kSallyExitTimeoutMs, kFolderIdleTimeoutMs, host, result);
        if (wait == FolderWait::Idle)
        {
            PlatformUpdateFileOps ops;
            ApplyStagedRelease(Release(command), command.InstallRoot, ops, host, result);
        }
        QMetaObject::invokeMethod(QCoreApplication::instance(), [] { QCoreApplication::exit(0); }, Qt::QueuedConnection);
    });
    worker->start();
    application.exec();
    worker->wait();
    delete worker;
    window.reset();

    log.Add(L"result " + std::to_wstring(static_cast<int>(result.Status)) +
            (result.Message.empty() ? std::wstring() : L" - " + result.Message));
    if (!WriteUpdateResult(command.ResultFile, result))
        log.Add(L"cannot write the result file " + command.ResultFile);
    if (wait != FolderWait::StillRunning && command.Relaunch)
    {
        const QString program = QString::fromStdWString(JoinPath(command.InstallRoot, command.Entry));
        if (!QProcess::startDetached(program, {}, QString::fromStdWString(command.InstallRoot)))
            log.Add(L"cannot start " + program.toStdWString());
    }
    return wait == FolderWait::StillRunning ? 3 : result.Status == UpdateStatus::Updated ? 0 : 1;
}

QtUpdateReport QtTakeUpdateReport()
{
    QtUpdateReport report;
    const std::wstring install = QtInstallRoot();
    if (install.empty())
        return report;
    PlatformUpdateFileOps ops;
    UpdateFailure failure;
    if (ops.Query(JoinPath(install, kJournalFileName)) == PathKind::File)
        RecoverInterruptedUpdate(install, ops, failure);
    CleanUpdateLeftovers(install, ops);

    const std::wstring work = QtUpdateWorkFolder();
    if (work.empty())
        return report;
    const std::wstring resultFile = UpdateResultPath(work);
    UpdateResult result;
    if (!ReadUpdateResult(resultFile, result))
        return report;
    const auto same = [](const std::wstring& a, const std::wstring& b) {
        return QDir::cleanPath(QString::fromStdWString(a)) == QDir::cleanPath(QString::fromStdWString(b));
    };
    if (!same(result.InstallRoot, install))
        return report;
    DWORD error = 0;
    DeleteUpdateFile(resultFile, error);
    for (const QString& staged : QDir(QString::fromStdWString(work)).entryList({QStringLiteral("v*")}, QDir::Dirs | QDir::NoDotAndDotDot))
        RemoveUpdateTree(JoinPath(work, staged.toStdWString()), ops, error);

    const Texts texts;
    report.Title = texts.Get(IDS_UPDATER_TITLE, L"Sally Update");
    report.Updated = result.Status == UpdateStatus::Updated;
    std::wstring detail = result.Message;
    if (!result.FailedPath.empty())
        detail += L"\n" + result.FailedPath;
    switch (result.Status)
    {
    case UpdateStatus::Updated:
        report.Text = texts.Get(IDS_UPDATER_DONE, L"Sally was updated from %s to %s.", {result.FromVersion, result.ToVersion});
        break;
    case UpdateStatus::Aborted:
        report.Text = texts.Get(IDS_UPDATER_ABORTED, L"The update to %s did not take place because Sally did not close.",
                         {result.ToVersion});
        break;
    default:
        report.Text = result.RollbackComplete
                   ? texts.Get(IDS_UPDATER_FAILED, L"The update to %s failed and nothing was changed:\n%s", {result.ToVersion, detail})
                   : texts.Get(IDS_UPDATER_INCOMPLETE,
                               L"The update to %s failed and some files could not be restored:\n%s\n\nPlease unpack the "
                               L"release into the Sally folder again.",
                               {result.ToVersion, detail});
    }
    return report;
}
}
