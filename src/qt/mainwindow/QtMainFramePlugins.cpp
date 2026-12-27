// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainFrame.h"

#include "QtMainClient.h"
#include "QtMenuBar.h"
#include "QtPanel.h"
#include "QtPluginsBar.h"
#include "../app/QtMainMenuPopups.h"
#include "../controls/QtControlPainter.h"
#include "../platform/QtPlatformServices.h"
#include "../dialogs/QtConfigurationDialog.h"
#include "../dialogs/QtFileErrorDialog.h"
#include "../dialogs/QtMasterPasswordDialog.h"
#include "../dialogs/QtMessageBox.h"
#include "../dialogs/QtAboutDialog.h"
#include "../app/QtSettings.h"
#include "../dialogs/QtOverwriteDialog.h"
#include "../dialogs/QtPluginProgressDialog.h"
#include "../dialogs/QtWaitWindow.h"
#include "../dialogs/QtPluginsManagerDialog.h"
#include "../dialogs/QtSallyMessageBox.h"
#include "../platform/QtPluginHost.h"
#include "../platform/plugins/QtPluginBars.h"
#ifdef _WIN32
#include "../platform/plugins/QtPluginActions.h"
#include "plugins/shared/spl_actions.h"
#include "../dialogs/QtCommandPalette.h"
#include "common/BuiltinLanguages.h"
#include "common/ui/CommandPaletteLayout.h"
#endif
#include "../viewer/QtViewerWindow.h"
#ifndef _WIN32
#include "../platform/plugins/QtPluginWindowsPosix.h"
#include "../platform/plugins/QtPluginDialogsPosix.h"
#endif
#include "common/PathModel.h"

#include <QFileInfo>
#include "common/PluginMenuModel.h"
#include "common/commands/PluginMenuActions.h"
#include "common/lang/LanguageCatalog.h"
#include "common/ui/MainMenuTemplate.h"
#include "lang/lang.rh"
#include "resource.rh2"
#include "texts.rh2"

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QPointer>
#include <QScopedValueRollback>
#include <QTimer>

#include <memory>
#include <atomic>
#include <QThread>

namespace sally::qt
{
namespace
{
using plugins::PluginMenuItem;
using plugins::PluginMenuItemType;

class PluginSafeWaitWindow final : public QtPluginSafeWaitWindow
{
public:
    PluginSafeWaitWindow(const std::wstring& text, const std::wstring& caption, int delay, bool closeButton,
                        QWidget* owner, const QtMenuFontSpec& font)
        : text_(text), caption_(caption), owner_(owner), font_(font), closeButton_(closeButton),
          pressed_(std::make_shared<std::atomic<bool>>(false))
    {
        Make(); timer_.setSingleShot(true);
        QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] { if (window_) window_->show(); });
        timer_.start(std::max(0, delay));
    }
    ~PluginSafeWaitWindow() override { Remove(); }
    void SetText(const std::wstring& value) override
    {
        text_ = value;
        if (window_) window_->SetText(value);
        else Make();
    }
    void Show(bool visible) override { timer_.stop(); if (window_) window_->setVisible(visible); }
    bool ClosePressed() const override { return pressed_->load(); }
private:
    void Remove()
    {
        if (window_) { window_->hide(); window_->setObjectName(QString()); window_->deleteLater(); window_.clear(); }
    }
    void Make()
    {
        Remove(); const auto& colors = QtControls().Colors();
        window_ = new QtWaitWindow(text_, font_, QColor(colors.face.R, colors.face.G, colors.face.B),
            QColor(colors.text.R, colors.text.G, colors.text.B), owner_, [pressed = pressed_] { pressed->store(true); });
        window_->setObjectName(QStringLiteral("pluginSafeWaitWindow"));
        window_->setWindowTitle(QString::fromStdWString(caption_));
        window_->setWindowFlag(Qt::WindowCloseButtonHint, closeButton_);
        window_->setEnabled(true);
    }
    std::wstring text_, caption_;
    QPointer<QWidget> owner_;
    QtMenuFontSpec font_;
    bool closeButton_;
    std::shared_ptr<std::atomic<bool>> pressed_;
    QPointer<QtWaitWindow> window_;
    QTimer timer_;
};

std::unique_ptr<QtPluginHost>& Host()
{
    static std::unique_ptr<QtPluginHost> host;
    return host;
}
bool installed = false;

QtSallyMessageBox* activePluginQuestion = nullptr;

QWidget* QuestionOwner(QWidget* frame, void* parent)
{
    if (parent)
    {
#ifdef _WIN32
        auto* widget = QWidget::find(reinterpret_cast<WId>(parent));
#else
        auto* widget = PluginDialogOwner(parent);
#endif
        if (widget && widget->window()->isVisible())
            return widget->window();
    }
    if (auto* about = dynamic_cast<QtAboutDialog*>(QApplication::activeModalWidget()); about && about->parentWidget() == frame)
        return about;
    return frame;
}

int RunPluginQuestion(const CLanguageCatalog& catalog, QWidget* owner, const QtSallyMessageBoxSpec& spec, bool* checked = nullptr,
                      void* foreign = nullptr)
{
    QtPlatformForeignOwner held(foreign);
    QtSallyMessageBox dialog(catalog, spec, QtControls(), owner);
    dialog.setObjectName(QStringLiteral("sallyMessageBox"));
    QScopedValueRollback<QtSallyMessageBox*> current(activePluginQuestion, &dialog);
    dialog.giveActivation = [&held] { return held.Restore(); };
    const int answer = dialog.Execute();
    if (checked)
        *checked = dialog.Checked();
    return answer;
}

QtSallyMessageBoxSpec PluginMessageBox(const std::wstring& text, const std::wstring& title, int type)
{
    QtSallyMessageBoxSpec box;
    box.title = title;
    box.text = text;
    switch (type)
    {
    case 0: box.type = SallyBoxOk, box.icon = QtSystemIcon::Asterisk; break;
    case 1: box.type = SallyBoxOk, box.icon = QtSystemIcon::Exclamation; break;
    case 2: box.type = SallyBoxOkCancel, box.icon = QtSystemIcon::Exclamation; break;
    case 3: box.type = SallyBoxYesNo, box.icon = QtSystemIcon::Question; break;
    case 4: box.type = SallyBoxYesNoCancel, box.icon = QtSystemIcon::Question; break;
    case 5: box.type = SallyBoxOk, box.icon = QtSystemIcon::Exclamation; break;
    default: box.type = SallyBoxYesNoCancel, box.icon = QtSystemIcon::Exclamation; break;
    }
    return box;
}
}

namespace
{
    using ViewerOwners = std::vector<std::shared_ptr<const int>>;

    ViewerOwners CaptureViewerOwners(const QtPluginHost& host)
    {
        ViewerOwners result;
        for (const auto& record : host.Plugins())
            result.push_back(record.instance);
        return result;
    }

    void RemapPluginOwners(const QtPluginHost& host, const ViewerOwners& previous)
    {
        const auto& records = host.Plugins();
        const auto remap = [&](int& type)
        {
            if (type >= 0)
                return true;
            const auto old = static_cast<size_t>(-static_cast<std::int64_t>(type) - 1);
            if (old >= previous.size())
                return true;
            const auto found = std::find_if(records.begin(), records.end(), [&](const auto& record)
                                            { return record.instance == previous[old]; });
            if (found == records.end())
                return false;
            type = -1 - static_cast<int>(found - records.begin());
            return true;
        };
        if (auto& lines = QtArchiveAssociations())
        {
            for (auto it = lines->begin(); it != lines->end();)
            {
                if (!remap(it->unpackerIndex))
                {
                    it = lines->erase(it);
                    continue;
                }
                if (it->usePacker && !remap(it->packerIndex))
                    it->usePacker = false;
                ++it;
            }
        }
        const auto remapList = [&](auto& list)
        {
            if (list)
                for (int i = list->Count() - 1; i >= 0; --i)
                    if (!list->items[i].oldType && !remap(list->items[i].type))
                        list->Delete(i);
        };
        remapList(QtCustomPackers());
        remapList(QtCustomUnpackers());
        auto& associations = QtViewerAssociations();
        const bool defaults = associations.viewers == viewer::DefaultAssociations().viewers;
        for (auto* list : {&associations.viewers, &associations.altViewers})
        {
            for (auto it = list->begin(); it != list->end();)
            {
                if (it->type < 0)
                {
                    const size_t old = static_cast<size_t>(-static_cast<std::int64_t>(it->type) - 1);
                    const auto found = std::find_if(records.begin(), records.end(), [&](const auto& entry)
                                                    {
                    if (old < previous.size())
                        return entry.instance == previous[old];
                    if (!defaults || list != &associations.viewers)
                        return false;
                    const auto module = QFileInfo(QDir::fromNativeSeparators(QString::fromStdWString(entry.dll))).baseName();
                    return (it->type == -2 && module.compare("tar", Qt::CaseInsensitive) == 0) ||
                           (it->type == -4 && module.compare("webviewer", Qt::CaseInsensitive) == 0); });
                    if (found == records.end())
                    {
                        it = list->erase(it);
                        continue;
                    }
                    it->type = -1 - static_cast<int>(found - records.begin());
                }
                ++it;
            }
        }
    }
}

void QtMainFrame::StartPlugins()
{
    const CLanguageCatalog* catalog = spec_.client.catalog;
    auto text = [catalog](std::uint32_t id) {
        const std::wstring* s = catalog != nullptr ? catalog->FindStringPointer(id) : nullptr;
        return s != nullptr ? *s : std::wstring();
    };
    QtPluginHostServices services;
    services.text = text;
    services.pluginStore = spec_.pluginStore;
    QPointer<QtMainFrame> self(this);
    services.configuration = [self]
    {
        QtPluginConfiguration now;
        if (!self || self->mainClient_ == nullptr)
            return now;
        const QtMainClient& client = *self->mainClient_;
        now.general = client.ConfigGeneral();
        now.panels = client.ConfigPanels();
        now.history = client.ConfigHistory();
        now.recycle = client.ConfigRecycle();
        now.drives = client.ConfigDrives();
        now.confirmations = client.ConfigConfirmations();
        now.singleClick = self->spec_.appearance.singleClick;
        now.alwaysOnTop = self->spec_.alwaysOnTop;
        now.topToolBar = self->bars_.topToolBar;
        now.middleToolBar = self->bars_.middleToolBar;
        now.bottomToolBar = self->bars_.bottomToolBar;
        now.userMenuBar = self->bars_.userMenuBar;
        now.packToOtherPanel = client.Archivers().anotherPanelForPack;
        now.unpackToOtherPanel = client.Archivers().anotherPanelForUnpack;
        now.unpackToSubfolder = client.Archivers().subdirByArchive;
        now.informationLine = self->spec_.appearance.infoLineContent;
        now.rescuePath = client.RescuePath();
        return now;
    };
    services.pluginKey = [self](const std::wstring& owner, int id) -> uint16_t
    {
        return self ? self->PluginKey(owner, id) : 0;
    };
    services.openManual = [self](const std::wstring& helpFile, int request, unsigned long helpId, bool quiet)
    {
        return self ? self->OpenManual(request, helpId, quiet, helpFile) : false;
    };
    services.showError = [self, text](const std::wstring& message) {
        if (!self)
            return;
        QEventLoop loop;
        QtMessageBox::Start(text(IDS_ERRORTITLE), message, QtSystemIcon::Exclamation, QtControls(), self,
                            [&loop](int) { loop.quit(); });
        loop.exec();
    };
    services.messageBox = [self, catalog](const std::wstring& message, const std::wstring& title, int type) {
        if (!self || catalog == nullptr)
            return static_cast<int>(SallyBoxIdCancel);
        return RunPluginQuestion(*catalog, QuestionOwner(self, nullptr), PluginMessageBox(message, title, type));
    };
    services.openMenu = [self](const std::vector<QtPluginMenuRow>& rows, const QRect& below,
                               std::function<void(unsigned)> chosen) {
        if (self == nullptr || self->menuBar_ == nullptr)
        {
            chosen(0);
            return;
        }
        auto delivered = std::make_shared<bool>(false);
        auto deliver = [delivered, chosen](unsigned id) {
            if (*delivered)
                return;
            *delivered = true;
            chosen(id);
        };
        self->menuBar_->OpenDropDown(
            PluginMenuRows(rows), below, L"pluginMenu", [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); },
            false, -1, deliver);
    };
    services.openViewer = [self](const std::wstring& file, const std::wstring& caption) {
        auto* client = self ? dynamic_cast<QtMainClient*>(self->Client()) : nullptr;
        if (client == nullptr)
            return false;
        client->OpenPluginViewerFile(file, caption);
        return true;
    };
    services.themeInfo = [self](int& mode, bool& dark) {
        if (!self) return false;
        mode = self->spec_.appearance.themeMode;
        dark = self->dark_;
        return true;
    };
    services.parentWindow = [self]() -> void* {
        void* result = nullptr;
        auto read = [&] { if (self) {
            result = reinterpret_cast<void*>(self->winId());
#ifndef _WIN32
            BindPluginHostWidget(result, self);
#endif
        } };
        if (QThread::currentThread() == QCoreApplication::instance()->thread()) read();
        else QMetaObject::invokeMethod(QCoreApplication::instance(), read, Qt::BlockingQueuedConnection);
        return result;
    };
    services.safeWaitWindow = [self](const std::wstring& text, const std::wstring& caption, int delay, bool closeButton,
                                    std::uintptr_t foreground) -> std::shared_ptr<QtPluginSafeWaitWindow> {
        if (!self) return {};
        QWidget* owner = foreground ? QuestionOwner(self, reinterpret_cast<void*>(foreground)) : nullptr;
        if (!owner) owner = QApplication::activeModalWidget();
        if (!owner || !owner->isVisible()) owner = self;
        return std::make_shared<PluginSafeWaitWindow>(text, caption, delay, closeButton, owner, self->envFont_);
    };
    services.mainPlacement = [self](bool& maximized) {
        maximized = self && self->isMaximized();
        if (!self)
            return QRect();
        return self->isMaximized() || self->isMinimized() || self->isFullScreen() ? self->normalGeometry() : self->geometry();
    };
    services.salMessageBox = [self, catalog](void* owner, const std::wstring& message, const std::wstring& title, unsigned type)
    {
        if (!self || catalog == nullptr)
            return static_cast<int>(SallyBoxIdCancel);
        QtSallyMessageBoxSpec box;
        box.title = title;
        box.text = message;
        box.type = static_cast<int>(type & 0x0F) <= SallyBoxRetryCancel ? static_cast<int>(type & 0x0F) : SallyBoxOk;
        switch (type & 0xF0)
        {
        case 0x10:
            box.icon = QtSystemIcon::Hand;
            break;
        case 0x20:
            box.icon = QtSystemIcon::Question;
            break;
        case 0x30:
            box.icon = QtSystemIcon::Exclamation;
            break;
        case 0x40:
            box.icon = QtSystemIcon::Asterisk;
            break;
        default:
            box.hasIcon = false;
            break;
        }
        return RunPluginQuestion(*catalog, QuestionOwner(self, owner), box, nullptr, owner);
    };
    services.salMessageBoxEx = [self, catalog](void* owner, const std::wstring& message, const std::wstring& title, unsigned flags,
                                               const std::wstring& checkText, bool* checked, const std::wstring& aliases,
                                               const std::wstring& url, const std::wstring& urlText, const std::function<void()>& help)
    {
        if (!self || catalog == nullptr)
            return static_cast<int>(SallyBoxIdCancel);
        QtSallyMessageBoxSpec box;
        box.title = title;
        box.text = message;
        box.type = static_cast<int>(flags & 0x0F) <= SallyBoxYesNoOkCancel ? static_cast<int>(flags & 0x0F) : SallyBoxOk;
        switch (flags & 0xF0)
        {
        case 0x10:
            box.icon = QtSystemIcon::Hand;
            break;
        case 0x20:
            box.icon = QtSystemIcon::Question;
            break;
        case 0x30:
            box.icon = QtSystemIcon::Exclamation;
            break;
        case 0x40:
            box.icon = QtSystemIcon::Asterisk;
            break;
        default:
            box.hasIcon = false;
            break;
        }
        box.defaultButton = static_cast<int>((flags >> 8) & 0x0F);
        box.help = (flags & 0x00004000u) != 0;
        box.escapeEnabled = (flags & 0x20000000u) != 0;
        box.hint = (flags & 0x40000000u) != 0;
        box.checkText = checkText;
        box.checked = checked != nullptr && *checked;
        box.aliases = aliases;
        box.url = url;
        box.urlText = urlText;
        box.onHelp = help;
        return RunPluginQuestion(*catalog, QuestionOwner(self, owner), box, checked, owner);
    };
    services.passwords = &QtPasswordManager();
    services.credentials = [] { return QtCredentials(); };
    services.askMasterPassword = [self, catalog]() {
        if (!self || catalog == nullptr || QtMasterPasswordDialog::Template(*catalog, QtMasterPasswordDialog::Kind::Enter) == nullptr)
            return false;
        QtMasterPasswordDialog dialog(*catalog, QtMasterPasswordDialog::Kind::Enter, QtPasswordManager(), QtControls(), self);
        int answer = 2;
        QEventLoop loop;
        dialog.Open([&answer, &loop](int result) {
            answer = result;
            loop.quit();
        });
        loop.exec();
        return answer == 1;
    };
#ifndef _WIN32
    SetPluginWindowMessageBox(services.salMessageBox);
    pluginwindows::SetDatePictures({spec_.client.datePicture, spec_.client.timePicture, spec_.client.amDesignator, spec_.client.pmDesignator});
#endif
    SetPluginToolTip([self]() { return self ? self->toolTip_ : nullptr; });
    SetPluginToolBarStyle({barColors_, envFont_, devicePixelRatioF()});
    SetPluginWindowMenuBar(
        [self](const std::vector<std::wstring>& labels, const std::vector<std::vector<QtMenuPopupRow>>& rows, QWidget* parent) -> QtMenuBar* {
            return self && self->mainClient_ != nullptr && self->mainClient_->MenuBars() ? self->mainClient_->MenuBars()(labels, rows, parent)
                                                                                        : nullptr;
        },
        menuFont_);
    services.fileError = [self, catalog](unsigned buttons, const std::wstring& file, const std::wstring& error,
                                         const std::wstring& title) {
        static const std::uint32_t templates[] = {IDD_ERROR3, IDD_CREATEDIRERR, IDD_ERROR2, IDD_CANNOTOPEN};
        if (!self || catalog == nullptr || buttons > 3 || catalog->FindDialog(templates[buttons]) == nullptr)
            return 0;
        QtFileErrorDialog dialog(QtFileErrorDialog::Buttons{templates[buttons]}, *catalog, title, file, error,
                                 PathSeparator(NativePathFlavor()), QtControls(), self);
        dialog.setObjectName("fileErrorDialog");
        QtPlatformForeignOwner held;
        dialog.giveActivation = [&held] { return held.Restore(); };
        return dialog.Execute();
    };
    services.overwrite = [self, catalog](const std::wstring& name1, const std::wstring& data1, const std::wstring& name2,
                                         const std::wstring& data2, bool yesNoCancel) {
        if (!self || catalog == nullptr || QtOverwriteDialog::Template(*catalog, !yesNoCancel) == nullptr)
            return 0;
        QtOverwriteDialog dialog(*catalog, name1, data1, name2, data2, PathSeparator(NativePathFlavor()), QtControls(), self,
                                 !yesNoCancel);
        dialog.setObjectName("overwriteDialog");
        QtPlatformForeignOwner held;
        dialog.giveActivation = [&held] { return held.Restore(); };
        return dialog.Execute();
    };
    services.question = [self, catalog](unsigned buttons, const std::wstring& file, const std::wstring& question,
                                        const std::wstring& title) {
        const std::uint32_t id = buttons == 4 ? IDD_SYSTEMORHIDDEN : buttons == 5 ? IDD_QUESTION2 : buttons == 6 ? IDD_QUESTION3 : 0;
        if (!self || catalog == nullptr || id == 0 || catalog->FindDialog(id) == nullptr)
            return 0;
        QtFileErrorDialog dialog(QtFileErrorDialog::Buttons{id}, *catalog, title, file, question, PathSeparator(NativePathFlavor()),
                                 QtControls(), self);
        dialog.setObjectName("questionDialog");
        QtPlatformForeignOwner held;
        dialog.giveActivation = [&held] { return held.Restore(); };
        return dialog.Execute();
    };
    services.confirmOverwrite = [self](bool hidden) {
        return !self || self->mainClient_ == nullptr || self->mainClient_->ConfirmsOverwrite(hidden);
    };
    services.overwriteInfo = [self](const std::wstring& file) {
        return self && self->mainClient_ != nullptr ? self->mainClient_->FileOverwriteInfo(file) : std::wstring();
    };
    services.openProgress = [self, catalog](const std::wstring& title, bool twoBars,
                                            bool fileProgress) -> std::unique_ptr<QtPluginProgressWindow> {
        if (!self || catalog == nullptr || QtPluginProgressDialog::Template(*catalog, twoBars) == nullptr)
            return nullptr;
        return std::make_unique<QtPluginProgressDialog>(*catalog, title, twoBars, fileProgress,
                                                        PathSeparator(NativePathFlavor()), QtControls(), self);
    };
    services.archiverProgram = [self](const std::wstring& variable) {
        return self && self->mainClient_ != nullptr ? self->mainClient_->ArchiverProgram(variable) : std::wstring();
    };
    services.moveFiles = [self](const std::wstring& source, const std::wstring& target, const std::wstring& shown,
                                const std::wstring& shownAs) {
        return self && self->mainClient_ != nullptr && self->mainClient_->MoveUnpacked(source, target, shown, shownAs);
    };
    services.language = spec_.languageLoaded;
    services.pluginCall = [self](bool inside) {
        if (!self)
            return;
        self->inPluginCall_ = inside;
        self->setProperty("pluginCallActive", inside);
        if (self->mainClient_ != nullptr)
            self->mainClient_->StopRefresh(inside);
        if (!inside && std::exchange(self->closeAfterCall_, false))
            QTimer::singleShot(0, self, [self] {
                if (self)
                    self->close();
            });
    };
    services.changePanelPathToPluginFS = [self](int code, const std::wstring& fsName, const std::wstring& userPart,
                                                const std::wstring& focusName) {
        if (!self || self->mainClient_ == nullptr)
            return false;
        const int panel = self->mainClient_->PanelFromCode(code);
        return panel >= 0 &&
               self->mainClient_->ChangePathToPluginFS(panel, fsName, userPart, pluginfs::ChangePathPlugin, false, focusName);
    };
    services.openFile = [self](const std::wstring& folder, const std::wstring& name) {
        if (self && self->mainClient_ != nullptr)
            self->mainClient_->OpenWithAssociation(folder, name);
    };
    services.codeTables = [catalog]() { return catalog != nullptr ? &QtCodeTables(*catalog) : nullptr; };
    services.driveFolder = [self](wchar_t drive) {
        return self && self->mainClient_ != nullptr ? self->mainClient_->DriveFolder(drive) : std::wstring();
    };
    services.diskSize = [self, text](std::uint64_t size, int mode) {
        return self && self->mainClient_ != nullptr
                   ? self->mainClient_->DiskSizeText(size, mode, text(IDS_PLURAL_X_BYTES), text(IDS_SIZE_KB))
                   : std::wstring();
    };
    services.panelState = [self](int code, QtPluginPanelState& state) {
        if (!self || self->mainClient_ == nullptr)
            return false;
        const int panel = self->mainClient_->PanelFromCode(code);
        const bool known = self->mainClient_->PluginPanelState(panel, state);
        state.left = panel == 0;
        return known;
    };
    services.panelPluginFS = [self](int code) -> std::uintptr_t {
        if (!self || self->mainClient_ == nullptr)
            return 0;
        return self->mainClient_->PanelPluginFs(self->mainClient_->PanelFromCode(code));
    };
    services.panelPluginData = [self](int code) -> void* {
        if (!self || self->mainClient_ == nullptr)
            return nullptr;
        return self->mainClient_->PanelPluginData(self->mainClient_->PanelFromCode(code));
    };
    services.refreshPanelPath = [self](int code) {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, code] {
                if (self && self->mainClient_ != nullptr)
                {
                    const int panel = self->mainClient_->PanelFromCode(code);
                    if (panel >= 0)
                        self->mainClient_->RefreshPanel(panel);
                }
            },
            Qt::QueuedConnection);
    };
    const auto onPanel = [self](int code, const std::function<void(QtMainClient&, int panel)>& use) {
        if (!self || self->mainClient_ == nullptr)
            return;
        if (const int panel = self->mainClient_->PanelFromCode(code); panel >= 0)
            use(*self->mainClient_, panel);
    };
    services.changePanelPath = [onPanel](int code, const std::wstring& path, const std::wstring& focusName, int top, bool diskOnly) {
        int reason = 1;
        onPanel(code, [&](QtMainClient& client, int panel) { reason = client.PluginChangePath(panel, path, focusName, top, diskOnly); });
        return reason;
    };
    services.attachPluginFS = [onPanel](int code, std::uintptr_t fs, const std::wstring& focusName) {
        int reason = 1;
        onPanel(code, [&](QtMainClient& client, int panel) { reason = client.AttachPluginFs(panel, fs, focusName); });
        return reason;
    };
    services.closeDetachedFS = [self](std::uintptr_t fs) {
        return self && self->mainClient_ != nullptr && self->mainClient_->CloseDetachedFs(fs, pluginfs::TryClosePluginDetached, false);
    };
    services.leavePluginFS = [onPanel](int code) { onPanel(code, [](QtMainClient& client, int panel) { client.PluginLeaveFs(panel); }); };
    services.focusName = [onPanel](int code, const std::wstring& folder, const std::wstring& name) {
        onPanel(code, [&](QtMainClient& client, int panel) { client.PluginFocusName(panel, folder, name); });
    };
    services.refreshPanelNow = [onPanel](int code, bool force) {
        onPanel(code, [&](QtMainClient& client, int panel) { client.PluginRefresh(panel, force); });
    };
    services.selectItem = [onPanel](int code, int item, bool select) {
        onPanel(code, [&](QtMainClient& client, int panel) { client.PluginSelectItem(panel, item, select); });
    };
    services.focusItem = [onPanel](int code, int item) {
        onPanel(code, [&](QtMainClient& client, int panel) { client.PluginFocusItem(panel, item); });
    };
    services.topItem = [onPanel](int code) {
        int top = 0;
        onPanel(code, [&](QtMainClient& client, int panel) { top = client.PluginTopItem(panel); });
        return top;
    };
    services.workedOn = [onPanel](int code) { onPanel(code, [](QtMainClient& client, int panel) { client.PluginWorkedOn(panel); }); };
    services.commandState = [self](unsigned command, std::wstring& label) {
        if (!self || self->mainClient_ == nullptr)
            return false;
        std::vector<QtMenuPopupRow> rows(1);
        rows.front().id = command;
        rows.front().text = label;
        self->WindowShortcutHints(L"core.main", rows);
        label = rows.front().text;
        return self->mainClient_->MenuCommandEnabled(command, true);
    };
    services.forgetPath = [onPanel](int code) { onPanel(code, [](QtMainClient& client, int panel) { client.PluginForgetPath(panel); }); };
#ifdef _WIN32
    services.networkMenu = [onPanel](int code, bool items, int x, int y, const std::wstring& path) {
        wchar_t drive = 0;
        onPanel(code, [&](QtMainClient& client, int panel) { drive = client.NetworkContextMenu(panel, items, QPoint(x, y), path); });
        return drive;
    };
#endif
    services.skipActivateRefresh = [self] {
        QMetaObject::invokeMethod(
            qApp,
            [self] {
                if (self && self->mainClient_ != nullptr)
                    self->mainClient_->SkipOneActivateRefresh();
            },
            Qt::AutoConnection);
    };
    services.viewerSource = [self](int code, const std::wstring& file, int& source, int& index) {
        if (!self || self->mainClient_ == nullptr)
            return false;
        const int panel = self->mainClient_->PanelFromCode(code);
        if (panel < 0)
            return false;
        source = self->mainClient_->ViewerSource(panel);
        index = self->mainClient_->ViewerIndex(panel, file);
        return file.empty() || index >= 0;
    };
    services.viewerSourcePanel = [self](int source) {
        const int panel = self && self->mainClient_ != nullptr ? self->mainClient_->ViewerSourcePanel(source) : -1;
        return panel < 0 ? 0 : panel == 0 ? pluginfs::PanelLeft : pluginfs::PanelRight;
    };
    services.viewerStep = [self](int source, bool previous, bool preferSelected, const std::wstring& masks, const std::wstring& current, int& index,
                                 std::wstring& file) {
        const int panel = self && self->mainClient_ != nullptr ? self->mainClient_->ViewerSourcePanel(source) : -1;
        return panel < 0 ? -1 : self->mainClient_->ViewerStep(panel, previous, preferSelected, masks, current, index, file);
    };
    services.viewerSelected = [self](int source, const std::wstring& file, std::optional<bool> select) -> std::optional<bool> {
        const int panel = self && self->mainClient_ != nullptr ? self->mainClient_->ViewerSourcePanel(source) : -1;
        return panel < 0 ? std::nullopt : self->mainClient_->ViewerSelected(panel, file, select);
    };
    services.storeSelection = [onPanel](int code) { onPanel(code, [](QtMainClient& client, int panel) { client.PluginStoreSelection(panel); }); };
    services.cacheFolder = [self] { return self && self->mainClient_ != nullptr ? self->mainClient_->PluginCacheFolder() : std::wstring(); };
    services.viewCopy = [self](const std::wstring& file, bool alternate, int with) {
        return self && self->mainClient_ != nullptr && self->mainClient_->PluginViewCopy(file, alternate, with);
    };
    services.securityIcon = [onPanel](int code, bool show, bool locked, const std::wstring& tooltip) {
        onPanel(code, [&](QtMainClient& client, int panel) { client.PluginSecurityIcon(panel, show, locked, tooltip); });
    };
    services.startBusy = [onPanel](int code, const std::wstring& tooltip, int delay) {
        int number = -1;
        onPanel(code, [&](QtMainClient& client, int panel) { number = client.PluginStartBusy(panel, tooltip, delay); });
        return number;
    };
    services.stopBusy = [self](int number) { return self && self->mainClient_ != nullptr && self->mainClient_->PluginStopBusy(number); };
    services.focusSourcePanel = [self] {
        if (self && self->mainClient_ != nullptr && self->isActiveWindow())
            self->mainClient_->FocusPanel(self->mainClient_->ActivePanel() == 0);
    };
    services.pathChanged = [self](const std::wstring& path, bool subfolders) {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, path, subfolders] {
                if (self && self->mainClient_ != nullptr)
                    self->mainClient_->PluginPathChanged(path, subfolders);
            },
            Qt::QueuedConnection);
    };
    services.command = [](unsigned command) {
        QMetaObject::invokeMethod(QCoreApplication::instance(), [command] { QtPostMenuCommand(command); }, Qt::QueuedConnection);
    };
    services.history = [self](int id) { return self && self->mainClient_ != nullptr ? self->mainClient_->PluginHistory(id) : nullptr; };
    services.changePanelPathToRescuePath = [self](int code) {
        if (!self || self->mainClient_ == nullptr)
            return false;
        const int panel = self->mainClient_->PanelFromCode(code);
        if (panel < 0)
            return false;
        self->mainClient_->GoToRescuePath(panel);
        return true;
    };
#ifdef _WIN32
    QtPluginActionFrontend actions;
    actions.publish = [self] { return self && self->EnsureActions(); };
    actions.palette = [self, catalog](HWND owner, const std::vector<commands::NativePaletteItem>& items, const std::vector<std::wstring>& recents) {
        commands::NativePaletteResult result;
        if (!self || catalog == nullptr)
            return result;
        std::vector<commands::SearchRecord> rows;
        std::vector<std::wstring> shortcuts;
        for (const auto& item : items)
        {
            rows.push_back(item.Search);
            shortcuts.push_back(item.Shortcut);
        }
        QtPlatformForeignOwner held(owner);
        QtCommandPalette palette(*catalog, std::move(rows), std::move(shortcuts), recents, QuestionOwner(self, owner));
        palette.giveActivation = [&held] { return held.Restore(); };
        const int answer = palette.Execute();
        if (answer == 1 || answer == ui::PaletteEdit)
            result = {palette.Chosen(), answer == ui::PaletteEdit};
        return result;
    };
    actions.origin = [self]() -> std::optional<commands::Origin> {
        if (!self || self->mainClient_ == nullptr || self->mainClient_->SwitchingTabs())
            return std::nullopt;
        commands::Origin origin;
        const int active = self->mainClient_->ActivePanel();
        origin.Panel = static_cast<std::uint64_t>(active) + 1;
        origin.OtherPanel = static_cast<std::uint64_t>(1 - active) + 1;
        origin.StateGeneration = self->mainClient_->PanelFingerprint(active);
        origin.OtherStateGeneration = self->mainClient_->PanelFingerprint(1 - active);
        return origin;
    };
    actions.runMenu = [self](const std::wstring& action) {
        if (!self || !self->EnsureActions())
            return commands::DispatchResult::StaleOrigin;
        if (!self->HasPluginMenuAction(action))
            return commands::DispatchResult::MissingAction;
        self->DispatchMainAction(action);
        return commands::DispatchResult::Executed;
    };
    actions.panel = [self](std::uint32_t code) {
        if (!self || self->mainClient_ == nullptr || self->mainClient_->SwitchingTabs())
            return -1;
        switch (code)
        {
        case SALLY_ACTION_MAIN_PANEL_SOURCE: return self->mainClient_->PanelFromCode(pluginfs::PanelSource);
        case SALLY_ACTION_MAIN_PANEL_TARGET: return self->mainClient_->PanelFromCode(pluginfs::PanelTarget);
        case SALLY_ACTION_MAIN_PANEL_LEFT: return 0;
        case SALLY_ACTION_MAIN_PANEL_RIGHT: return 1;
        default: return -1;
        }
    };
    actions.fingerprint = [self](int panel) { return self && self->mainClient_ != nullptr ? self->mainClient_->PanelFingerprint(panel) : std::uint64_t(0); };
    actions.withSource = [self](int panel, const std::function<void()>& run) {
        return self && self->mainClient_ != nullptr && self->mainClient_->WithPluginSource(panel, run);
    };
    actions.destination = [self](int source, const std::wstring& family, unsigned supported, const std::wstring& fsName) -> std::optional<tabs::OperationDestination> {
        if (!self || self->mainClient_ == nullptr)
            return std::nullopt;
        tabs::OperationDestination result;
        result.Family = family;
        result.Suggested = self->mainClient_->SuggestedDestination(source, family, supported, [fsName](const tabs::PanelLocation& location) {
            return location.Kind != tabs::LocationKind::PluginFS || fsName.empty() || _wcsicmp(location.Primary.c_str(), fsName.c_str()) == 0;
        });
        result.Complete = [self, family, owner = self->mainClient_->DestinationOwner(source)](const tabs::PanelLocation& actual, bool fullSuccess) {
            if (fullSuccess && !actual.Primary.empty())
                QMetaObject::invokeMethod(QCoreApplication::instance(), [self, family, owner, actual] {
                    if (self && self->mainClient_ != nullptr)
                        self->mainClient_->RecordDestination(owner, family, actual);
                }, Qt::QueuedConnection);
        };
        return result;
    };
    actions.editShortcut = [self](HWND owner, const std::wstring& action) {
        if (!self)
            return false;
        QEventLoop loop;
        bool closed = false;
        self->OpenKeyboardEditor(QuestionOwner(self, owner), action, {}, [&loop, &closed] {
            closed = true;
            loop.quit();
        });
        if (!closed)
            loop.exec();
        return self != nullptr;
    };
    const LANGID language = sally::languages::LangIdFromPersistedName(spec_.languageLoaded.c_str());
    QtSetPluginActionFrontend(std::move(actions), reinterpret_cast<HWND>(winId()), language ? language : LANGID(0x409));
#endif
    if (Host() == nullptr)
    {
        Host() = std::make_unique<QtPluginHost>(services);
        Host()->Restore(spec_.plugins.records, spec_.plugins.lastPluginVer, spec_.plugins.removed, spec_.plugins.keepSorted);
        QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, [] {
            if (Host() != nullptr)
                Host()->UnloadAll();
#ifdef _WIN32
            QtStopPluginActions();
#endif
        });
    }
    else
        Host()->SetServices(services);
    if (QtPluginHost::Available() && mainClient_ != nullptr)
    {
        mainClient_->SetArchivers([] { return Host().get(); });
    }
    if (installed || !QtPluginHost::Available())
    {
        if (QtPluginHost::Available())
            QTimer::singleShot(0, this, &QtMainFrame::RefreshPluginBar);
        if (mainClient_)
            QTimer::singleShot(0, mainClient_, &QtMainClient::RestoreStartupTabs);
        return;
    }
    installed = true;
    const std::wstring directory = !spec_.pluginsDirectory.empty()
                                       ? spec_.pluginsDirectory
                                       : QDir::toNativeSeparators(QtPlatformDataDirectory() + QStringLiteral("/plugins")).toStdWString();
    QPointer<QtMainFrame> frame(this);
    QTimer::singleShot(0, this, [directory, frame] {
        if (Host() == nullptr)
            return;
        sally::plugins::MissingPlugins missing;
        if (frame && frame->afterPluginsStarted_)
        {
            const std::vector<plugins::PluginRecordValues> records = Host()->Records();
            std::vector<sally::plugins::ImportedPlugin> imported;
            for (const plugins::PluginRecordValues& r : records)
                imported.push_back({r.name, r.dll, r.regKeyName});
            auto indexOf = [&imported](const sally::plugins::ImportedPlugin& p) {
                return static_cast<size_t>(&p - imported.data());
            };
            missing = sally::plugins::FindMissingImportedPlugins(
                imported,
                [&directory](const std::wstring& dll) {
                    return QFileInfo::exists(QDir(QString::fromStdWString(directory))
                                                 .filePath(QDir::fromNativeSeparators(QString::fromStdWString(dll))));
                },
                [&indexOf](const sally::plugins::ImportedPlugin& p) { return Host()->Test(indexOf(p)); });
        }
        const auto previous = CaptureViewerOwners(*Host());
        Host()->InstallFromPluginsVer(directory);
        Host()->LoadOnStart();
        RemapPluginOwners(*Host(), previous);
        if (frame)
            ++frame->choiceRevision_;
        if (frame && !frame->EnsureActions())
            qWarning("Cannot initialize the installed plugin shortcuts");
        if (frame && frame->mainClient_)
            frame->mainClient_->RestoreStartupTabs();
        if (frame)
            frame->RefreshPluginBar();
        if (frame && frame->afterPluginsStarted_)
            frame->afterPluginsStarted_(missing);
    });
}

void QtMainFrame::RefreshPluginBar()
{
    std::vector<QtPluginBarSpec::Item> items;
    if (!LivePluginBarItems(items))
        return;
    spec_.pluginBar.items = std::move(items);
    if (pluginBar_)
    {
        QWidget* bar = pluginBar_;
        DestroyBar(bar);
        pluginBar_ = nullptr;
        ApplyBars();
        PublishBars();
    }
    RefreshDriveBars();
}

sally::plugins::PluginsConfigValues QtMainFrame::PluginsNow() const
{
    if (Host() == nullptr || !QtPluginHost::Available())
        return spec_.plugins;
    sally::plugins::PluginsConfigValues values = spec_.plugins;
    values.records = Host()->Records();
    for (auto& record : values.records)
        for (auto& item : record.menu)
            if (item.defaultsKnown && (item.hotKey & plugins::HotKeyDirty) &&
                AppliedBindings().LegacyPluginBindings.count(commands::PluginMenuActionId(record.dll, item.id)))
                item.hotKey = (item.hotKey & plugins::HotKeyHint) | item.declaredHotKey;
    values.stored = true;
    values.lastPluginVer = Host()->LastPluginVer();
    values.keepSorted = Host()->KeepSorted();
    values.removed = Host()->RemovedPlugins();
    return values;
}

void QtMainFrame::ArchiveAssociationsToConfiguration(QtConfigurationValues& values) const
{
    values.packers = QtCustomPackers();
    values.unpackers = QtCustomUnpackers();
    if (Host() == nullptr)
        return;
    values.archiveAssociations = Host()->ArchiveAssociations();
    const std::wstring suffix = spec_.client.catalog != nullptr && spec_.client.catalog->FindStringPointer(IDS_PLUGINSUFFIX) != nullptr
                                   ? *spec_.client.catalog->FindStringPointer(IDS_PLUGINSUFFIX)
                                   : std::wstring();
    const std::vector<QtPluginRecord>& records = Host()->Plugins();
    auto dllStemEquals = [](const std::wstring& dll, const wchar_t* target) {
        const size_t slash = dll.find_last_of(L"\\/");
        std::wstring file = slash == std::wstring::npos ? dll : dll.substr(slash + 1);
        const size_t dot = file.rfind(L'.');
        if (dot != std::wstring::npos)
            file.resize(dot);
        for (wchar_t& ch : file)
            if (ch >= L'A' && ch <= L'Z')
                ch = static_cast<wchar_t>(ch - L'A' + L'a');
        return file == target;
    };
    for (size_t i = 0; i < records.size(); i++)
    {
        if ((records[i].functions & plugins::FunctionPanelArchiverView) != 0)
            values.panelViewPlugins.emplace_back(static_cast<int>(i), records[i].name + suffix);
        if ((records[i].functions & plugins::FunctionPanelArchiverEdit) != 0)
            values.panelEditPlugins.emplace_back(static_cast<int>(i), records[i].name + suffix);
        if ((records[i].functions & plugins::FunctionCustomArchiverPack) != 0)
            values.customPackPlugins.emplace_back(static_cast<int>(i), records[i].name + suffix);
        if ((records[i].functions & plugins::FunctionCustomArchiverUnpack) != 0)
            values.customUnpackPlugins.emplace_back(static_cast<int>(i), records[i].name + suffix);
        if (dllStemEquals(records[i].dll, L"zip"))
            values.zipPluginIndex = static_cast<int>(i);
        else if (dllStemEquals(records[i].dll, L"tar"))
            values.tarPluginIndex = static_cast<int>(i);
        else if (dllStemEquals(records[i].dll, L"pak"))
            values.pakPluginIndex = static_cast<int>(i);
    }
    if (values.packers)
        sally::packers::ConvertOldEntryTypes(*values.packers, true, values.zipPluginIndex, values.tarPluginIndex,
                                             values.pakPluginIndex, true);
    if (values.unpackers)
        sally::packers::ConvertOldEntryTypes(*values.unpackers, true, values.zipPluginIndex, values.tarPluginIndex,
                                             values.pakPluginIndex, true);
}

void QtMainFrame::ArchiveAssociationsFromConfiguration(const QtConfigurationValues& values)
{
    if (values.archiveAssociationsDirty)
        QtArchiveAssociations() = values.archiveAssociations;
    if (values.packersDirty)
        QtCustomPackers() = values.packers;
    if (values.unpackersDirty)
        QtCustomUnpackers() = values.unpackers;
}

void QtMainFrame::PluginEvent(int event, std::uint32_t param)
{
    if (Host() != nullptr)
        Host()->Event(event, param);
}

bool QtMainFrame::UnloadPluginsForClose()
{
    if (Host() == nullptr || !QtPluginHost::Available())
        return true;
#ifndef _WIN32
    if (activePluginQuestion)
    {
        activePluginQuestion->End(SallyBoxIdCancel);
        QTimer::singleShot(10, this, [this] { close(); });
        return false;
    }
    if (EndRunningModelessPluginDialogs())
    {
        QTimer::singleShot(10, this, [this] { close(); });
        return false;
    }
    if (pluginwindows::EndRunningDialogs())
    {
        QTimer::singleShot(0, this, [this] { close(); });
        return false;
    }
#endif
    if (inPluginCall_)
    {
        closeAfterCall_ = true;
        return false;
    }
    if (Host()->ActionsBusy() && closeTries_ < 40)
    {
        ++closeTries_;
        QTimer::singleShot(50, this, [this] { close(); });
        return false;
    }
    closeTries_ = 0;
    if (mainClient_ && mainClient_->ConfigGeneral().autoSave)
    {
        const auto saved = Host()->SaveConfigurations();
        if (!saved.success)
        {
            const auto* title = spec_.client.catalog->FindStringPointer(IDS_ERRORSAVECONFIG);
            ShowError(title ? *title : std::wstring(), QtPlatformErrorText(saved.errorCode));
            return false;
        }
    }
    if (mainClient_ != nullptr && !mainClient_->ClosePluginFileSystems())
        return false;
    const CLanguageCatalog* catalog = spec_.client.catalog;
    auto text = [catalog](std::uint32_t id) {
        const std::wstring* s = catalog != nullptr ? catalog->FindStringPointer(id) : nullptr;
        return s != nullptr ? *s : std::wstring();
    };
    QPointer<QtMainFrame> self(this);
    return Host()->UnloadAllAsking([self, text](const std::wstring& name) {
        if (!self)
            return true;
        std::wstring question = text(IDS_PLUGINFORCEUNLOAD);
        const size_t at = question.find(L"%s");
        if (at != std::wstring::npos)
            question.replace(at, 2, name);
        int answer = 0;
        QEventLoop loop;
        QtMessageBox::Start(text(IDS_QUESTION), question, QtSystemIcon::Question, QtControls(), self,
                            [&answer, &loop](int result) {
                                answer = result;
                                loop.quit();
                            },
                            QtMessageBoxButtons::YesNo);
        loop.exec();
        return answer == 6;
    });
}

std::uint32_t QtMainFrame::PluginEventMask() const
{
    plugins::PluginMenuFacts facts;
    const int active = mainClient_->ActivePanel(), target = 1 - active;
    if (QtPluginPanelState tree; mainClient_->IsTreePanel(active) && mainClient_->PluginPanelState(active, tree))
    {
        facts.activeOnDisk = true;
        facts.targetOnDisk = !mainClient_->IsArchivePanel(target) && !mainClient_->IsPluginFsPanel(target);
        facts.hasUpDir = !PathIsRoot(NativePathFlavor(), tree.path);
        facts.caretOnDir = facts.dirsSelected = !tree.items.empty();
        return plugins::PluginMenuEventMask(facts);
    }
    facts.activeOnDisk = !mainClient_->IsArchivePanel(active) && !mainClient_->IsPluginFsPanel(active);
    facts.targetOnDisk = !mainClient_->IsArchivePanel(target) && !mainClient_->IsPluginFsPanel(target);
    const QtPanel* panel = active == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
    const auto* box = panel->ItemsBox();
    const int rows = box->Model().RowCount();
    facts.hasUpDir = rows > 0 && box->Model().Row(0).kind == PaneRowKind::UpDir;
    const int caret = box->Caret();
    if (caret >= 0 && caret < rows)
    {
        const PaneRowKind kind = box->Model().Row(caret).kind;
        facts.caretOnUpDir = kind == PaneRowKind::UpDir;
        facts.caretOnDir = kind == PaneRowKind::Dir;
        facts.caretOnFile = kind == PaneRowKind::File;
    }
    for (int i = 0; i < rows; i++)
        if (box->Selected(i))
        {
            const PaneRowKind kind = box->Model().Row(i).kind;
            facts.dirsSelected |= kind == PaneRowKind::Dir;
            facts.filesSelected |= kind == PaneRowKind::File;
        }
    return plugins::PluginMenuEventMask(facts);
}

std::uint32_t QtMainFrame::PluginMaskFor(size_t plugin, std::uint32_t mask) const
{
    const int active = mainClient_->ActivePanel();
    mask |= mainClient_->PluginProviderMask(active, plugin, false) | mainClient_->PluginProviderMask(1 - active, plugin, true);
    if ((mask & plugins::MenuEventFileFocused) == 0 || Host() == nullptr || mainClient_->IsTreePanel(active))
        return mask;
    const QtPanel* panel = mainClient_->ActivePanel() == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
    const auto* box = panel->ItemsBox();
    const int caret = box->Caret();
    if (caret >= 0 && caret < box->Model().RowCount() && Host()->HandlesPanelArchive(plugin, box->Model().Row(caret).name))
        mask |= plugins::MenuEventArchiveFocused;
    return mask;
}

std::vector<QtMenuPopupRow> QtMainFrame::PluginSubmenuRows(size_t plugin, std::uint32_t mask)
{
    const std::uint32_t skill = MainMenuSkillFromConfig(spec_.skillLevel);
    if (!Host()->PrepareMenu(plugin, skill)) return {};
    mask = PluginMaskFor(plugin, mask);
    const QtPluginRecord& record = Host()->Plugins()[plugin];
    std::vector<std::vector<QtMenuPopupRow>*> levels;
    std::vector<QtMenuPopupRow> root;
    levels.push_back(&root);
    for (size_t i = 0; i < record.menu.size(); i++)
    {
        const PluginMenuItem& item = record.menu[i];
        if (item.type == PluginMenuItemType::EndSubmenu)
        {
            if (levels.size() > 1)
                levels.pop_back();
            continue;
        }
        const bool shown = (item.skillLevel & skill) != 0;
        if (!shown)
        {
            if (item.type == PluginMenuItemType::StartSubmenu)
                for (int level = 1; level > 0 && ++i < record.menu.size();)
                    level += record.menu[i].type == PluginMenuItemType::StartSubmenu ? 1
                             : record.menu[i].type == PluginMenuItemType::EndSubmenu  ? -1
                                                                                         : 0;
            continue;
        }
        QtMenuPopupRow row;
        if (item.name.empty())
        {
            if (item.callGetState && (Host()->MenuItemState(plugin, i, mask) & plugins::MenuItemStateHidden) != 0)
                continue;
            row.separator = true;
            levels.back()->push_back(row);
            continue;
        }
        const std::uint32_t state = Host()->MenuItemState(plugin, i, mask);
        if (item.callGetState && (state & plugins::MenuItemStateHidden) != 0)
        {
            if (item.type == PluginMenuItemType::StartSubmenu)
                for (int level = 1; level > 0 && ++i < record.menu.size();)
                    level += record.menu[i].type == PluginMenuItemType::StartSubmenu ? 1
                             : record.menu[i].type == PluginMenuItemType::EndSubmenu  ? -1
                                                                                         : 0;
            continue;
        }
        row.text = item.name;
        const auto key = PluginKey(record.dll, item.id);
        if (key != 0)
        {
            if ((item.hotKey & plugins::HotKeyHint) != 0 && row.text.find(L'\t') != std::wstring::npos)
                row.text.resize(row.text.find(L'\t'));
            row.text += L'\t' + QtPluginHost::HotKeyText(key);
        }
        row.unavailable = (state & plugins::MenuItemStateEnabled) == 0;
        row.checked = (state & plugins::MenuItemStateChecked) != 0;
        row.radio = row.checked && (state & plugins::MenuItemStateRadio) != 0;
        if (item.type == PluginMenuItemType::StartSubmenu)
        {
            row.submenu = true;
            row.id = CML_PLUGINS_SUBMENU;
            levels.back()->push_back(row);
            levels.push_back(&levels.back()->back().children);
            continue;
        }
        row.id = CM_PLUGINCMD_MIN + static_cast<unsigned>(pluginCommands_.size());
        if (row.id <= CM_PLUGINCMD_MAX)
        {
            pluginCommands_.emplace_back(plugin, item.id);
            levels.back()->push_back(row);
        }
    }
    AssignHotKeys(root);
    return root;
}

void QtMainFrame::AddPluginRows(std::vector<QtMenuPopupRow>& rows)
{
    if (Host() != nullptr)
        for (QtMenuPopupRow& row : rows)
        {
            const bool config = row.id == CML_OPTIONS_PLUGINS;
            if (!config && row.id != CML_HELP_ABOUTPLUGINS)
                continue;
            row.children.clear();
            const std::vector<QtPluginRecord>& records = Host()->Plugins();
            for (size_t p = 0; p < records.size(); p++)
                if (!config || Host()->HasConfiguration(p))
                {
                    QtMenuPopupRow item;
                    item.text = plugins::EscapeMenuAmpersands(records[p].name);
                    item.id = static_cast<unsigned>((config ? CM_PLUGINCFG_MIN : CM_PLUGINABOUT_MIN) + p);
                    const int iconIndex = records[p].pluginIconIndex != -1 ? records[p].pluginIconIndex : records[p].submenuIconIndex;
                    std::vector<std::uint32_t> pixels;
                    if (iconIndex != -1 && Host()->PluginIcon(p, iconIndex, pixels))
                    {
                        item.icon.size = 16;
                        item.icon.argb = pixels;
                        item.icon.mask.assign(pixels.size(), 0);
                        for (size_t k = 0; k < pixels.size(); k++)
                            item.icon.mask[k] = (pixels[k] >> 24) == 0 ? 1 : 0;
                        item.iconViaList = true;
                    }
                    row.children.push_back(item);
                }
            if (row.children.empty())
            {
                QtMenuPopupRow empty;
                const CLanguageCatalog* catalog = spec_.client.catalog;
                const std::wstring* text =
                    catalog != nullptr ? catalog->FindStringPointer(config ? IDS_EMPTYPLUGINSMENU2 : IDS_EMPTYPLUGINSMENU1) : nullptr;
                empty.text = text != nullptr ? *text : std::wstring();
                empty.unavailable = true;
                row.children.push_back(empty);
            }
        }
    bool plugins = false;
    for (const QtMenuPopupRow& row : rows)
        plugins |= row.id == CM_LAST_PLUGIN_CMD;
    if (!plugins || Host() == nullptr || !QtPluginHost::Available())
        return;
    pluginCommands_.clear();
    const std::uint32_t mask = PluginEventMask();
    const std::uint32_t skill = MainMenuSkillFromConfig(spec_.skillLevel);
    const std::vector<QtPluginRecord>& records = Host()->Plugins();
    bool first = true;
    for (size_t p = 0; p < records.size(); p++)
    {
        const QtPluginRecord& record = records[p];
        if (!record.Dynamic() && !plugins::PluginHasVisibleMenuItem(record.menu, skill))
            continue;
        if (first && !rows.empty())
        {
            QtMenuPopupRow separator;
            separator.separator = true;
            rows.push_back(separator);
        }
        first = false;
        QtMenuPopupRow submenu;
        submenu.text = plugins::EscapeMenuAmpersands(record.name);
        submenu.submenu = true;
        submenu.id = CML_PLUGINS_SUBMENU;
        std::vector<std::uint32_t> pixels;
        if (record.submenuIconIndex != -1 && Host()->PluginIcon(p, record.submenuIconIndex, pixels))
        {
            submenu.icon.size = 16;
            submenu.icon.argb = pixels;
            submenu.icon.mask.assign(pixels.size(), 0);
            for (size_t k = 0; k < pixels.size(); k++)
                submenu.icon.mask[k] = (pixels[k] >> 24) == 0 ? 1 : 0;
            submenu.iconViaList = true;
        }
        submenu.children = PluginSubmenuRows(p, mask);
        rows.push_back(submenu);
    }
    const CLanguageCatalog* catalog = spec_.client.catalog;
    const std::wstring* lastDefault = catalog != nullptr ? catalog->FindStringPointer(IDS_MENU_PLG_LASTCMD) : nullptr;
    size_t plugin = 0, item = 0;
    for (QtMenuPopupRow& row : rows)
        if (row.id == CM_LAST_PLUGIN_CMD)
        {
            if (Host()->FindLastCommand(plugin, item) && !records[plugin].menu[item].name.empty())
            {
                row.text = plugins::PluginLastCommandText(records[plugin].name, records[plugin].menu[item],
                                                          lastDefault != nullptr ? *lastDefault : std::wstring());
                const auto state = Host()->MenuItemState(plugin, item, PluginMaskFor(plugin, mask));
                row.unavailable = !(state & plugins::MenuItemStateEnabled) || (state & plugins::MenuItemStateHidden);
            }
            else
            {
                if (lastDefault != nullptr)
                    row.text = *lastDefault;
                row.unavailable = true;
            }
        }
}

bool QtMainFrame::RunPluginCommand(size_t plugin, int id)
{
    if (Host() == nullptr || !mainClient_->TreeAllowsCommand(CM_LAST_PLUGIN_CMD))
        return false;
    bool unselect = false;
    const QPointer<QtMainFrame> self(this);
    const bool tree = mainClient_->IsTreePanel(mainClient_->ActivePanel());
    const std::uint32_t mask = PluginMaskFor(plugin, PluginEventMask());
    if (tree && plugin < Host()->Plugins().size())
        for (const auto& item : Host()->Plugins()[plugin].menu)
            if (item.id == id && item.type == plugins::PluginMenuItemType::ItemOrSeparator)
                mainClient_->SetPluginItemContext(item.callGetState || plugins::PluginMenuItemNeedsItems(item.stateOr, item.stateAnd));
    const bool ran = Host()->Execute(plugin, id, mask, unselect);
    if (self && mainClient_ != nullptr)
        mainClient_->SetPluginItemContext(true);
    if (!ran)
        return false;
    if (unselect && !tree && self && self->isVisible())
    {
        QtPanel* panel = mainClient_->ActivePanel() == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
        auto* box = panel->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Selected(i))
                box->SetRowSelected(i, false);
    }
    return true;
}

bool QtMainFrame::PluginCommand(unsigned id)
{
    if (id == CM_LAST_PLUGIN_CMD)
    {
        RunLastPluginCommand();
        return true;
    }
    if (Host() != nullptr && ((id >= CM_PLUGINCFG_MIN && id <= CM_PLUGINCFG_MAX) || (id >= CM_PLUGINABOUT_MIN && id <= CM_PLUGINABOUT_MAX)))
    {
        const bool config = id >= CM_PLUGINCFG_MIN && id <= CM_PLUGINCFG_MAX;
        const size_t plugin = id - (config ? CM_PLUGINCFG_MIN : CM_PLUGINABOUT_MIN);
        QTimer::singleShot(0, this, [this, config, plugin] {
            if (Host() != nullptr && plugin < Host()->Plugins().size())
                config ? Host()->Configure(plugin) : Host()->About(plugin);
            RefreshPluginBar();
        });
        return true;
    }
    if (id == CM_PLUGINS || id == CM_CUSTOMIZEPLUGINS)
    {
        if (id == CM_CUSTOMIZEPLUGINS && !pluginBar_)
            BarsCommand(CM_TOGGLEPLUGINSBAR);
        QTimer::singleShot(0, this, [this] { OpenPluginsManager(); });
        return true;
    }
    if (id < CM_PLUGINCMD_MIN || id > CM_PLUGINCMD_MAX)
        return false;
    const size_t index = id - CM_PLUGINCMD_MIN;
    if (index < pluginCommands_.size())
    {
        const auto command = pluginCommands_[index];
        QTimer::singleShot(0, this, [this, command] { RunPluginCommand(command.first, command.second); });
    }
    return true;
}

void QtMainFrame::OpenPluginsManager()
{
    const CLanguageCatalog* catalog = spec_.client.catalog;
    if (Host() == nullptr || Host()->InPlugin() || catalog == nullptr || QtPluginsManagerDialog::Template(*catalog) == nullptr)
        return;
    if (QApplication::activeModalWidget())
        return;
    if (!Host()->BeginManaging())
    {
        QTimer::singleShot(30, this, &QtMainFrame::OpenPluginsManager);
        return;
    }
    auto* dialog = new QtPluginsManagerDialog(*catalog, *Host(), QtControls(), envFont_, menuBar_, this);
    dialog->autoSave = mainClient_->ConfigGeneral().autoSave;
    const auto cleanup = connect(dialog, &QObject::destroyed, []
                                 {
        if (Host())
            Host()->EndManaging(); });
    dialog->namedKeyReserved=[this](uint16_t hotKey){return NamedActionOwnsKey(hotKey);};
    dialog->pluginKey = [this](const std::wstring& owner, int command)
    { return PluginKey(owner, command); };
    dialog->editPluginKeys = [this](const std::wstring& owner, const auto& changes, bool reset)
    {
        return EditPluginKeys(owner, changes, reset);
    };
    auto instances = CaptureViewerOwners(*Host());
    QPointer<QtMainFrame> self(this);
    dialog->Open([self, dialog, cleanup, instances = std::move(instances)](int)
                 {
        const bool changed = dialog->Changed();
        const auto focus = dialog->FocusModule();
        QObject::disconnect(cleanup);
        if (Host())
            Host()->EndManaging();
        dialog->deleteLater();
        if (!self || !Host())
            return;
        if (changed)
        {
            RemapPluginOwners(*Host(), instances);
            ++self->choiceRevision_;
            self->RefreshPluginBar();
        }
        if (self->mainClient_)
            for (QtPanel* panel : {self->mainClient_->LeftPanel(), self->mainClient_->RightPanel()})
                if (panel->ItemsBox()->ThumbnailsView())
                    panel->ItemsBox()->IconsChanged();
        if (self->mainClient_ && !focus.empty())
            if (const auto directory = PathParent(NativePathFlavor(), focus))
                self->mainClient_->FocusFile(*directory, PathLeaf(NativePathFlavor(), focus)); });
}

void QtMainFrame::RunLastPluginCommand()
{
    size_t plugin = 0, item = 0;
    if (Host() == nullptr || !mainClient_->TreeAllowsCommand(CM_LAST_PLUGIN_CMD) || !Host()->FindLastCommand(plugin, item))
        return;
    const std::uint32_t mask = PluginMaskFor(plugin, PluginEventMask());
    const auto state = Host()->MenuItemState(plugin, item, mask);
    if (!(state & plugins::MenuItemStateEnabled) || (state & plugins::MenuItemStateHidden))
        return;
    const int id = Host()->Plugins()[plugin].menu[item].id;
    QTimer::singleShot(0, this, [this, plugin, id] { RunPluginCommand(plugin, id); });
}
}

namespace sally::qt
{
    namespace
    {
        bool ReadPluginButtonIcon(size_t index, int image, SalIconPixels& pixels)
        {
            if (image < 0 || !Host()->PluginIcon(index, image, pixels.argb))
                return false;
            pixels.size = 16;
            pixels.mask.reserve(pixels.argb.size());
            for (const auto pixel : pixels.argb)
                pixels.mask.push_back((pixel >> 24) == 0);
            return true;
        }
    }

    bool QtMainFrame::HasNetworkPlugin() const
    {
        if (!Host())
            return false;
        const auto& records = Host()->Plugins();
        return std::any_of(records.begin(), records.end(), [](const auto& p)
                           { return p.isNethood && (p.functions & plugins::FunctionFileSystem) && !p.fsNames.empty(); });
    }

    void QtMainFrame::AppendPluginDriveItems(std::vector<QtDriveBarSpec::Item>& items) const
    {
        if (!Host())
            return;
        const auto& records = Host()->Plugins();
        for (size_t i = 0; i < records.size(); ++i)
        {
            const auto& provider = records[i];
            if (!(provider.functions & plugins::FunctionFileSystem) || !provider.showInDrive || provider.changeDriveTitle.empty())
                continue;
            QtDriveBarSpec::Item item;
            item.menuText = provider.changeDriveTitle;
            item.name = plugins::DriveCommandLabel(item.menuText);
            item.place = QtDriveBarSpec::Item::Place::PluginCommand;
            item.plugin = i;
            item.pluginOwner = provider.instance;
            ReadPluginButtonIcon(i, provider.changeDriveIcon, item.pixels);
            items.push_back(std::move(item));
        }
    }

bool QtMainFrame::LivePluginBarItems(std::vector<QtPluginBarSpec::Item>& items) const
{
    if (Host() == nullptr || !QtPluginHost::Available())
        return false;
    const std::uint32_t skill = MainMenuSkillFromConfig(spec_.skillLevel);
    for (const QtPluginRecord& record : Host()->Plugins())
    {
        if (!record.Dynamic() && !plugins::PluginHasVisibleMenuItem(record.menu, skill) || !record.showInBar)
            continue;
        QtPluginBarSpec::Item item;
        item.name = record.name;
        item.pluginOwner = record.instance;
        const size_t index = static_cast<size_t>(&record - Host()->Plugins().data());
        item.defaultIcon = !ReadPluginButtonIcon(index, record.submenuIconIndex, item.pixels);
        items.push_back(std::move(item));
    }
    return true;
}

bool QtMainFrame::PluginBarDropDown(const QtPluginBarSpec::Item& item, const QRect& button)
{
    if (Host() == nullptr || !QtPluginHost::Available())
        return false;
    const std::vector<QtPluginRecord>& records = Host()->Plugins();
    for (size_t p = 0; p < records.size(); p++)
        if (records[p].instance == item.pluginOwner && records[p].showInBar)
        {
            pluginCommands_.clear();
            const std::vector<QtMenuPopupRow> rows = PluginSubmenuRows(p, PluginEventMask());
            QPointer<QtPluginsBar> bar(pluginBar_);
            menuBar_->OpenDropDown(rows, button, std::wstring(), [bar] {
                if (bar)
                    bar->SetPressed(-1);
            });
            return true;
        }
    return false;
}
}
