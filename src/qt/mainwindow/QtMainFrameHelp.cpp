// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainFrame.h"
#include "qt/dialogs/QtDiagnosticReportDialog.h"

#include "../controls/QtControlPainter.h"
#include "QtBottomToolBar.h"
#include "QtMainClient.h"
#include "QtMenuBar.h"
#include "../dialogs/QtAboutDialog.h"
#include "../dialogs/QtSupporterWindow.h"
#include "../dialogs/QtUpdateWindow.h"
#include "../dialogs/QtMessageBox.h"
#include "../update/QtUpdateApply.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtPluginHost.h"
#include "common/SallyUrls.h"
#include "common/lang/LanguageCatalog.h"
#include "common/supporter/Supporter.rh"
#include "common/supporter/SupporterSummary.h"
#include "common/update/UpdateSchedule.h"
#include <QTimer>
#include "common/ui/CommandRecord.h"

#include <QApplication>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWindow>
#include <QDateTime>
#include <QPointer>
#include "web_help_url.h"
#include "resource.rh2"
#include "texts.rh2"

#include <filesystem>
#include <iterator>
#include <optional>

namespace sally::qt
{
namespace
{
const WebHelpTopic WebHelpTopics[] = {
#include "help_topics.inc"
};

std::wstring Text(const CLanguageCatalog* catalog, std::uint32_t id)
{
    const std::wstring* s = catalog != nullptr ? catalog->FindStringPointer(id) : nullptr;
    return s != nullptr ? *s : std::wstring();
}
}

bool QtMainFrame::OpenManual(int request, unsigned long helpId, bool quiet, const std::wstring& helpFile)
{
    const std::wstring manual = WebHelpManualKey(helpFile.empty() ? nullptr : helpFile.c_str());
    const auto kind = static_cast<WebHelpRequest>(request);
    const wchar_t* page = kind == WebHelpRequest::Topic
                              ? FindWebHelpPage(WebHelpTopics, std::size(WebHelpTopics), manual, helpId)
                              : nullptr;
    const std::wstring url = BuildWebHelpUrl(Sally::Urls::Website, manual, kind, page);
    if (QtPlatformOpenWebAddress(static_cast<std::uintptr_t>(winId()), url))
        return true;
    if (!quiet)
    {
        const CLanguageCatalog* catalog = spec_.client.catalog;
        QtMessageBox::Start(Text(catalog, IDS_HELPERROR), Text(catalog, IDS_FAILED_TO_LAUNCH_HELP) + L"\n\n" + url,
                            QtSystemIcon::Exclamation, QtControls(), this);
    }
    return false;
}

namespace
{
QtAboutSupporter AboutSupporter(const CLanguageCatalog* catalog, const Sally::Supporter::Preferences& state)
{
    using Sally::Supporter::Status;
    const auto certificate = Sally::Supporter::VerifyCertificate(state.Token, Sally::Supporter::NowUtc(),
                                                                 Sally::Supporter::BuiltinPublicKeys());
    QtAboutSupporter out;
    out.summary = Sally::Supporter::FormatSupporterSummary(certificate, [catalog](unsigned id)
                                                           { return Text(catalog, id); }, [](const std::string& value)
                                                           { return QString::fromStdString(value).toStdWString(); });
    out.offerSupport = certificate.State != Status::Active && certificate.State != Status::NotYetValid;
    return out;
}
}

void QtMainFrame::OpenAbout()
{
    OpenAbout(spec_.appearance.identity, this);
}

void QtMainFrame::OpenAbout(const Sally::Artwork::IdentityStyle& style, QWidget* owner)
{
    const CLanguageCatalog* catalog = spec_.client.catalog;
    if (catalog == nullptr || QtAboutDialog::Template(*catalog) == nullptr)
    {
        qWarning("Cannot open About: invalid IDD_ABOUT template");
        if (catalog)
            ShowError(Text(catalog, IDS_ERRORTITLE), QtPlatformErrorText(ERROR_INVALID_DATA));
        return;
    }
    const QtAboutSupporter supporter =
        AboutSupporter(catalog, supporterState_ ? supporterState_() : Sally::Supporter::Preferences());
    auto* about = new QtAboutDialog(*catalog, spec_.versionText, supporter, style, QtLightControls(), owner);
    QPointer<QtMainFrame> self(this);
    QPointer<QtAboutDialog> aboutAlive(about);
    about->openAddress = [aboutAlive](const std::wstring& url)
    {
        if (aboutAlive)
            QtPlatformOpenWebAddress(static_cast<std::uintptr_t>(aboutAlive->winId()), url);
    };
    about->supportSally = [self, aboutAlive]
    {
        if (!self || !aboutAlive)
            return;
        self->OpenSupportHub(aboutAlive, [self, aboutAlive]
                             {
            if (self != nullptr && aboutAlive != nullptr)
                aboutAlive->Refresh(AboutSupporter(self->spec_.client.catalog,
                                              self->supporterState_ ? self->supporterState_() : Sally::Supporter::Preferences())); });
    };
    about->aboutPlugin = [self, aboutAlive](const QRect& anchor)
    {
        auto* host = self && self->mainClient_ ? self->mainClient_->PluginHost() : nullptr;
        if (!host || !aboutAlive || !self->menuBar_ || host->Plugins().empty())
            return;
        std::vector<QtMenuPopupRow> rows;
        std::vector<std::shared_ptr<const int>> owners;
        for (const auto& plugin : host->Plugins())
        {
            owners.push_back(plugin.instance);
            auto& row = rows.emplace_back();
            row.id = static_cast<unsigned>(owners.size());
            row.text = plugins::EscapeMenuAmpersands(plugin.name);
        }
        self->menuBar_->OpenDropDown(rows, anchor, Text(self->spec_.client.catalog, IDS_MENU_HELP_ABOUTPLUGINS), {}, false, -1, [self, aboutAlive, owners](unsigned id)
                                     {
            if (!self || !aboutAlive || !id || id > owners.size())
                return;
            QTimer::singleShot(0, aboutAlive, [self, aboutAlive, owner = owners[id - 1]] {
                auto* current = self && self->mainClient_ ? self->mainClient_->PluginHost() : nullptr;
                if (!current || !aboutAlive || !aboutAlive->isVisible())
                    return;
                const auto& records = current->Plugins();
                for (size_t i = 0; i < records.size(); ++i)
                    if (records[i].instance == owner)
                    {
                        current->About(i, static_cast<std::uintptr_t>(aboutAlive->winId()));
                        return;
                    }
            }); }, 0, true);
    };
    about->Open([about](int) { about->deleteLater(); });
}

class QtHelpModeFilter final : public QObject
{
public:
    explicit QtHelpModeFilter(QtMainFrame& frame) : QObject(&frame), frame_(frame) {}

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (const QtMenuBar* bar = frame_.MenuBar(); bar != nullptr && (bar->InMenuLoop() || bar->OpenedPopup() != nullptr))
            return false;
        if (QApplication::activePopupWidget() != nullptr)
            return false;
        if (menuOpen_ && event->type() != QEvent::MouseButtonPress)
            return false;
        if (event->type() == QEvent::MouseButtonPress)
            menuOpen_ = false;
        switch (event->type())
        {
        case QEvent::KeyPress:
            if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
                frame_.LeaveHelpMode();
            return true;
        case QEvent::MouseButtonDblClick:
            return true;
        case QEvent::MouseButtonPress:
        {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            const QPoint global = mouse->globalPosition().toPoint();
            QWidget* under = qobject_cast<QWidget*>(watched);
            if (under == nullptr)
            {
                QWidget* top = frame_.window();
                if (watched == top->windowHandle())
                {
                    under = top->childAt(mouse->position().toPoint());
                    if (under == nullptr)
                        under = top;
                }
                else
                    under = QApplication::widgetAt(global);
            }
            for (QWidget* w = under; w != nullptr; w = w->parentWidget())
                if (w->objectName() == QLatin1String("menuBar") && w->window() == frame_.window())
                {
                    menuOpen_ = true;
                    pending_.reset();
                    return false;
                }
            if (under != nullptr && under->window() == frame_.window())
                pending_ = frame_.HelpIdAt(under, global);
            else
                pending_.reset();
            return true;
        }
        case QEvent::MouseButtonRelease:
            if (pending_)
            {
                const unsigned long id = *pending_;
                frame_.LeaveHelpMode();
                if (id != 0)
                    frame_.OpenManual(static_cast<int>(WebHelpRequest::Topic), id, false);
            }
            return true;
        default:
            return false;
        }
    }

private:
    QtMainFrame& frame_;
    std::optional<unsigned long> pending_;
    bool menuOpen_ = false;
};

unsigned long HelpContextOfCommand(unsigned id)
{
    if (id >= CM_PLUGINCMD_MIN && id <= CM_PLUGINCMD_MAX)
        return CM_LAST_PLUGIN_CMD;
    const std::pair<unsigned, unsigned> ranges[] = {
        {CM_USERMENU_MIN, CM_USERMENU_MAX},       {CM_DRIVEBAR_MIN, CM_DRIVEBAR_MAX},
        {CM_DRIVEBAR2_MIN, CM_DRIVEBAR2_MAX},     {CM_PLUGINCFG_MIN, CM_PLUGINCFG_MAX},
        {CM_PLUGINABOUT_MIN, CM_PLUGINABOUT_MAX}, {CM_ACTIVEMODE_1, CM_ACTIVEMODE_10},
        {CM_LEFTMODE_1, CM_LEFTMODE_10},          {CM_RIGHTMODE_1, CM_RIGHTMODE_10},
        {CM_LEFTSORTBY_MIN, CM_LEFTSORTBY_MAX},   {CM_RIGHTSORTBY_MIN, CM_RIGHTSORTBY_MAX},
        {CM_LEFTHOTPATH_MIN, CM_LEFTHOTPATH_MAX}, {CM_RIGHTHOTPATH_MIN, CM_RIGHTHOTPATH_MAX},
        {CM_LEFTHISTORYPATH_MIN, CM_LEFTHISTORYPATH_MAX}, {CM_RIGHTHISTORYPATH_MIN, CM_RIGHTHISTORYPATH_MAX},
        {CM_CODING_MIN, CM_CODING_MAX},           {CM_NEWMENU_MIN, CM_NEWMENU_MAX},
    };
    for (const auto& [first, last] : ranges)
        if (id > first && id <= last)
            return first;
    return id;
}

unsigned long QtMainFrame::HelpIdAt(QWidget* under, const QPoint& global) const
{
    for (QWidget* w = under; w != nullptr && w != this; w = w->parentWidget())
    {
        const QString name = w->objectName();
        if (name == QLatin1String("bottomToolBar"))
        {
            if (const auto* bar = dynamic_cast<const QtBottomToolBar*>(w))
                if (const int button = bar->ButtonAt(global); button >= 0)
                    if (const CommandRecord command = ToolBarButtonRecordOf(button).active; command.Exists())
                        return command.id;
            return IDH_BOTTOMTOOLBAR;
        }
        static const std::pair<const char*, unsigned long> parts[] = {
            {"menuBar", IDH_MENUBAR},         {"topToolBar", IDH_TOPTOOLBAR},     {"pluginBar", IDH_PLUGINSBAR},
            {"middleToolBar", IDH_MIDDLETOOLBAR}, {"userMenuBar", IDH_UMTOOLBAR}, {"hotPathsBar", IDH_HPTOOLBAR},
            {"driveBar", IDH_DRIVEBAR},        {"driveBar2", IDH_DRIVEBAR},       {"commandLine", IDH_COMMANDLINE},
            {"directoryLine", IDH_DIRECTORYLINE}, {"header", IDH_HEADERLINE},     {"statusLine", IDH_INFOLINE},
            {"items", IDH_WORKINGAREA},        {"client", IDH_SPLITBAR},
        };
        for (const auto& [part, id] : parts)
            if (name == QLatin1String(part))
                return id;
    }
    return 0;
}

void QtMainFrame::EnterHelpMode()
{
    if (helpMode_ != nullptr)
        return;
    helpMode_ = new QtHelpModeFilter(*this);
    qApp->installEventFilter(helpMode_);
    QtSetMenuHelpMode(true);
    QApplication::setOverrideCursor(Qt::WhatsThisCursor);
}

bool QtMainFrame::HelpModeCommand(unsigned id)
{
    if (helpMode_ == nullptr || id == CM_HELP_CONTEXT)
        return false;
    LeaveHelpMode();
    OpenManual(static_cast<int>(WebHelpRequest::Topic), HelpContextOfCommand(id), false);
    return true;
}

void QtMainFrame::LeaveHelpMode()
{
    if (helpMode_ == nullptr)
        return;
    qApp->removeEventFilter(helpMode_);
    QtSetMenuHelpMode(false);
    helpMode_->deleteLater();
    helpMode_ = nullptr;
    QApplication::restoreOverrideCursor();
}

std::wstring QtMainFrame::SupporterTitleSuffix() const
{
    if (!supporterState_)
        return {};
    const auto state = supporterState_();
    if (!state.ShowNameInTitle)
        return {};
    const auto certificate =
        Sally::Supporter::VerifyCertificate(state.Token, Sally::Supporter::NowUtc(), Sally::Supporter::BuiltinPublicKeys());
    if (!certificate.Authentic())
        return {};
    return L" \u2014 " + Text(spec_.client.catalog, IDS_SUP_SUPPORTED_BY) + L" " +
           QString::fromStdString(Sally::Supporter::TitleHolder(certificate.Holder)).toStdWString();
}

void QtMainFrame::OpenSupportHub(QWidget* owner, std::function<void()> done)
{
    if (!spec_.client.catalog)
        return;
    QPointer<QtMainFrame> self(this);
    QPointer<QtSupportHub> hub = new QtSupportHub(*spec_.client.catalog, owner ? owner : this);
    auto refresh = [self, hub]
    {
        if (self && hub)
            hub->Refresh(self->supporterState_ ? self->supporterState_() : Sally::Supporter::Preferences{});
    };
    hub->online = [hub]
    {
        if (hub)
            QtPlatformOpenWebAddress(static_cast<std::uintptr_t>(hub->winId()), Sally::Urls::Support);
    };
    hub->key = [self, hub, refresh]
    {
        if (self && hub)
            self->OpenSupporterWindow(false, refresh, hub);
    };
    refresh();
    hub->Open([hub, done](int)
              {
        if (hub)
            hub->deleteLater();
        if (done)
            done(); });
}

void QtMainFrame::OpenSupporterWindow(bool enterKey, std::function<void()> done, QWidget* owner)
{
    const CLanguageCatalog* catalog = spec_.client.catalog;
    if (catalog == nullptr)
        return;
    QPointer<QtMainFrame> self(this);
    auto read = [self] { return self != nullptr && self->supporterState_ ? self->supporterState_() : Sally::Supporter::Preferences(); };
    auto write = [self](const Sally::Supporter::Preferences& state, unsigned fields) {
        if (self == nullptr || !self->supporterWrite_ || !self->supporterWrite_(state, fields))
            return false;
        self->UpdateTitle();
        return true;
    };
    auto* window = new QtSupporterWindow(*catalog, read, write, enterKey, QtControls(), owner ? owner : this);
    window->SetOpenMenu([this](const std::vector<std::pair<unsigned, std::wstring>>& rows, const QRect& button,
                               std::function<void(unsigned)> chosen) {
        std::vector<QtMenuPopupRow> menu;
        for (const auto& [id, text] : rows)
        {
            QtMenuPopupRow row;
            row.separator = id == 0;
            row.id = id;
            row.text = text;
            menu.push_back(row);
        }
        auto delivered = std::make_shared<bool>(false);
        auto deliver = [delivered, chosen](unsigned id) {
            if (*delivered)
                return;
            *delivered = true;
            chosen(id);
        };
        menuBar_->OpenDropDown(
            menu, QRect(button.left(), button.bottom() + 1, button.width(), 0), std::wstring(),
            [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); }, false, -1, deliver);
    });
    window->Open([window, done](int) {
        window->deleteLater();
        if (done)
            done();
    });
}

void QtMainFrame::ReportUpdateResult()
{
    QPointer<QtMainFrame> self(this);
    QTimer::singleShot(300, this, [self] {
        if (self == nullptr)
            return;
        const QtUpdateReport report = QtTakeUpdateReport();
        if (!report.Text.empty())
            QtMessageBox::Start(report.Title, report.Text, report.Updated ? QtSystemIcon::Asterisk : QtSystemIcon::Hand,
                                QtControls(), self);
    });
}

void QtMainFrame::StartScheduledUpdateCheck(unsigned mode, std::function<std::uint64_t(const wchar_t*)> read,
                                            std::function<void(const wchar_t*, std::uint64_t)> write)
{
    using namespace Sally::Update;
    if (!IsAutomaticCheckEnabled(mode) || !read || !write)
        return;
    auto now = [] {
        return static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch() + 11644473600000LL) * 10000ull;
    };
    QPointer<QtMainFrame> self(this);
    QTimer::singleShot(static_cast<int>(AutomaticCheckDelayMs(mode)), this, [self, mode, read, write, now] {
        if (self == nullptr)
            return;
        const bool onStartup = mode == kCheckOnStartup;
        const std::uint64_t started = now();
        if (!IsCheckDue(mode, read(L"Update Check Last"), read(L"Update Check Not Before"), started))
            return;
        if (!onStartup)
            write(L"Update Check Not Before", started + kFileTimeHour);
        self->OpenUpdateWindow(false, [mode, write, now, started, onStartup](int exitCode) {
            if (exitCode == 0 || exitCode == 1)
            {
                write(L"Update Check Last", started);
                write(L"Update Check Not Before", 0);
            }
            else if (!onStartup)
                write(L"Update Check Not Before", now() + kFileTimeDay);
        });
    });
}

void QtMainFrame::OpenUpdateWindow(bool whatsNew, std::function<void(int)> silentDone)
{
    const CLanguageCatalog* catalog = spec_.client.catalog;
    if (catalog == nullptr)
        return;
    auto updater = std::make_shared<CLanguageCatalog>();
    const std::filesystem::path english =
        std::filesystem::path(QtPlatformDataDirectory().toStdWString()) / "utils" / "lang" / "english.json";
    std::string error;
    if (!updater->LoadFiles(english, english, error))
        updater.reset();
    const QtAboutSupporter supporter =
        AboutSupporter(catalog, supporterState_ ? supporterState_() : Sally::Supporter::Preferences());
    const std::wstring mirror = updateFeedUrl_ ? updateFeedUrl_() : std::wstring();
    auto* window = new QtUpdateWindow(updater, *catalog, supporter.offerSupport,
                                      mirror.empty() ? std::wstring(Sally::Urls::LatestReleaseFeed) : mirror,
                                      QtControls(), this);
    QPointer<QtMainFrame> self(this);
    window->openAddress = [self](const std::wstring& url) {
        if (self != nullptr)
            QtPlatformOpenWebAddress(reinterpret_cast<std::uintptr_t>(self.data()), url);
    };
    window->supportSally = [self] {
        if (self != nullptr)
            QtPlatformOpenWebAddress(reinterpret_cast<std::uintptr_t>(self.data()), Sally::Urls::Support);
    };
    window->supporterToken = [self] {
        return self != nullptr && self->supporterState_ ? self->supporterState_().Token : std::string();
    };
    window->closeForUpdate = [self] {
        if (self != nullptr)
            QTimer::singleShot(0, self, [self] {
                if (self != nullptr)
                    self->close();
            });
    };
    if (silentDone)
    {
        window->silentDone = std::move(silentDone);
        window->CheckSilently();
        return;
    }
    window->Open([window](int) { window->Closed(); });
    if (whatsNew)
        window->ShowWhatsNew(QtPlatformDataDirectory().toStdWString());
    else
        window->Check();
}

void QtMainFrame::ReportBug()
{
    const auto* catalog = spec_.client.catalog;
    QPointer<QtMainFrame> self(this);
    const auto confirmed = [self](int answer)
    {
        if (!self || answer != 6   || !self->mainClient_)
            return;
        const auto* strings = self->spec_.client.catalog;
        QStringList configuration{QStringLiteral("Language: ") + QString::fromStdWString(self->LanguageLoaded()),
                                  self->dark_ ? QStringLiteral("Theme: dark") : QStringLiteral("Theme: light")};
        for (int panel = 0; panel < 2; ++panel)
        {
            const auto location = self->mainClient_->PanelPluginFs(panel) ? QStringLiteral("[plugin filesystem]") : QString::fromStdWString(self->mainClient_->GeneralPath(panel));
            configuration.append((panel ? QStringLiteral("Right panel: ") : QStringLiteral("Left panel: ")) + location);
        }
        const auto path = QtPlatformWriteManualReport(self->spec_.versionText, configuration);
        if (!path.empty())
        {
            auto base = std::filesystem::path(path); base.replace_extension();
            QtOpenDiagnosticReports(*strings,self,base);
        }
        else
            QtMessageBox::Start(Text(strings, IDS_ERRORTITLE), Text(strings, IDS_BUGREPORT_FAILED),
                                QtSystemIcon::Exclamation, QtControls(), self);
    };
    QtMessageBox::Start(Text(catalog, IDS_BUGREPORTCNFRM_TITLE), Text(catalog, IDS_BUGREPORTCNFRM_TEXT),
                        QtSystemIcon::Question, QtControls(), this, confirmed, QtMessageBoxButtons::YesNo);
}

bool QtMainFrame::HelpCommand(unsigned id)
{
    switch (id)
    {
    case CM_HELP_CHECKNEWVERSION:
        OpenUpdateWindow();
        return true;
    case CM_TASKLIST:
        OpenTaskList();
        return true;
    case CM_REPORTBUG:
        ReportBug();
        return true;
    case CM_HELP_SUPPORT:
        OpenSupportHub();
        return true;
    case CM_HELP_SUPPORTER:
        OpenSupporterWindow(true);
        return true;
    case CM_HELP_WHATSNEW:
        OpenUpdateWindow(true);
        return true;
    case CM_HELP_CONTEXT:
        EnterHelpMode();
        return true;
    case CM_HELP_ABOUT:
        OpenAbout();
        return true;
    case CM_VIEWERHLP_KEYBOARD:
        OpenManual(static_cast<int>(WebHelpRequest::Topic), IDH_VIEWERKEYBOARD, false);
        return true;
    case CM_VIEWERHLP_INTRO:
    case CM_HELP_CONTENTS:
        OpenManual(static_cast<int>(WebHelpRequest::Contents), 0, true);
        OpenManual(static_cast<int>(WebHelpRequest::Topic), id == CM_VIEWERHLP_INTRO ? IDH_VIEWERINTRO : IDH_INTRODUCTION, false);
        return true;
    case CM_HELP_INDEX:
    case CM_HELP_SEARCH:
        OpenManual(static_cast<int>(WebHelpRequest::Search), 0, false);
        return true;
    case CM_HELP_KEYBOARD:
        OpenManual(static_cast<int>(WebHelpRequest::Topic), CM_HELP_KEYBOARD, false);
        return true;
    case CM_WEBSITE:
        QtPlatformOpenWebAddress(static_cast<std::uintptr_t>(winId()), Sally::Urls::Website);
        return true;
    case CM_FORUM:
        QtPlatformOpenWebAddress(static_cast<std::uintptr_t>(winId()), Sally::Urls::Discussions);
        return true;
    }
    return false;
}
}
