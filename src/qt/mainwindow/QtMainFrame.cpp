// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../dialogs/QtDialogHost.h"
#include "common/diagnostics/DiagnosticReport.h"
#include "../dialogs/QtDialogControls.h"
#include "web_help_url.h"
#include <QPointer>
#include "QtMainFrame.h"
#include "../app/QtSettings.h"
#include "qt/app/CredentialSession.h"
#include <random>
#include "QtPanelTabStrip.h"
#include "../dialogs/QtMessageBox.h"
#include <QGuiApplication>

#include <QApplication>

#include <map>
#include <optional>
#include <QAbstractEventDispatcher>
#include <QCursor>
#include <QTimer>
#include <QFontDialog>
#include <QInputMethodEvent>

#include "QtMainClient.h"
#include "QtMenuPopup.h"
#include "QtDirectoryLine.h"
#include "QtPanel.h"
#include "../dialogs/QtCustomizeToolbarDialog.h"
#include "../dialogs/QtConfigurationDialog.h"
#include "../dialogs/QtSallyMessageBox.h"
#include "resource.rh2"
#include "common/ui/CommandRecord.h"
#include "common/commands/PluginMenuActions.h"
#include "../controls/QtControlPainter.h"
#include "../platform/QtIconOverlays.h"
#include "../platform/QtThemeParts.h"
#include "QtDriveBar.h"
#include "QtDriveBarVolumes.h"
#include "common/ui/DriveBarSpec.h"
#include "QtMainToolBar.h"
#include "QtMenuBar.h"
#include "QtPanelIcons.h"
#include "QtPluginsBar.h"
#include "QtIconTextBar.h"
#include "QtToolTip.h"
#include "QtTopRebar.h"
#include "QtRightClick.h"
#include "common/lang/LanguageCatalog.h"
#include "common/ui/HotPathMenu.h"
#include "common/UserMenuExpansion.h"
#include "common/ui/MainMenuTemplate.h"
#include "common/ui/ToolBarEnablers.h"
#include "common/ui/MainToolBarButtons.h"
#include "common/ui/ViewModeMenu.h"
#include "common/ui/TrayIcon.h"
#include "common/TitlePathPolicy.h"
#include "common/PathModel.h"
#include "../app/QtLifecycleTrace.h"
#include "../app/QtHotPathExpansion.h"
#include "../app/QtMainMenuPopups.h"
#include "../viewer/QtViewerWindow.h"
#include "../platform/QtChooseColor.h"
#include "../platform/QtPlatformBootstrap.h"
#include "../platform/QtPlatformServices.h"

#include <QCloseEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QShortcut>
#include <QSystemTrayIcon>
#include <QWindow>
#include <QString>
#include <QStringList>

#include <utility>

namespace sally::qt
{
namespace
{
std::vector<QtMenuPopupRow> ViewModeRows(const ViewTemplates& views, unsigned first, bool radio)
{
    std::vector<QtMenuPopupRow> rows;
    for (int i = 1; i < ViewTemplateCount; i++)
    {
        if (!views.IsValid(i))
            continue;
        QtMenuPopupRow row;
        row.text = ViewModeMenuLabel(views.items[static_cast<size_t>(i)].name, i);
        row.id = first + static_cast<unsigned>(i);
        row.radio = radio;
        rows.push_back(row);
    }
    return rows;
}

std::vector<QtMenuPopupRow> UserMenuRows(const std::vector<QtIconTextBarSpec::Item>& items, const std::wstring& empty)
{
    std::vector<QtMenuPopupRow> rows;
    int added = 0;
    for (const QtIconTextBarSpec::Item& child : items)
    {
        QtMenuPopupRow row;
        row.separator = child.separator;
        if (!child.separator)
        {
            row.text = child.text;
            row.submenu = child.submenu;
            row.id = child.submenu ? 0 : child.id;
            row.icon = QtIconTextBarItemIcon(child);
            if (child.submenu)
                row.children = UserMenuRows(child.children, empty);
            added++;
        }
        rows.push_back(row);
    }
    if (added == 0)
    {
        QtMenuPopupRow row;
        row.text = empty;
        row.unavailable = true;
        rows.push_back(row);
    }
    return rows;
}

void NumberUserMenu(std::vector<QtIconTextBarSpec::Item>& items, unsigned& next)
{
    for (QtIconTextBarSpec::Item& item : items)
    {
        item.id = CM_USERMENU_MIN + next++;
        if (item.submenu)
        {
            NumberUserMenu(item.children, next);
            next++;
        }
    }
}

QtIconTextBarSpec::Item UserMenuItemOf(const std::vector<UserMenuItemValue>& values, int index)
{
    const UserMenuItemValue& value = values[static_cast<size_t>(index)];
    QtIconTextBarSpec::Item item;
    item.id = CM_USERMENU_MIN + static_cast<unsigned>(index);
    item.submenu = value.type == UserMenuItemType::SubmenuBegin;
    item.text = value.name;
    item.name = UserMenuButtonText(value.name);
    if (item.submenu)
        item.stock = "folder";
    else
    {
        item.ownIcon = value.icon;
        sally::usermenu::Environment environment = QtPlatformUserMenuEnvironment();
        std::wstring command;
        sally::unicode::WideVarError error;
        if (sally::usermenu::ExpandCommandText(environment, value.command, command, true, {}, error))
        {
            while (command.length() > 2 && command.front() == L'"' && command.back() == L'"')
                command = command.substr(1, command.length() - 2);
            item.command = command;
        }
    }
    return item;
}

std::vector<QtIconTextBarSpec::Item> UserMenuTree(const std::vector<UserMenuItemValue>& values,
                                                  const std::vector<UserMenuNode>& nodes)
{
    std::vector<QtIconTextBarSpec::Item> items;
    for (const UserMenuNode& node : nodes)
    {
        if (node.kind == UserMenuNode::Kind::Empty)
            continue;
        QtIconTextBarSpec::Item item;
        if (node.kind == UserMenuNode::Kind::Separator)
            item.separator = true;
        else
            item = UserMenuItemOf(values, node.index);
        if (node.kind == UserMenuNode::Kind::Submenu)
            item.children = UserMenuTree(values, node.children);
        items.push_back(std::move(item));
    }
    return items;
}

std::vector<QtMenuPopupRow> HotPathRows(const QtDropDownSpec& spec, const SalIconPixels& favourite)
{
    std::vector<QtMenuPopupRow> rows;
    for (const QtDropDownSpec::HotPath& hotPath : spec.hotPaths)
        if (!hotPath.name.empty() && !hotPath.path.empty())
        {
            QtMenuPopupRow row;
            row.text = HotPathMenuLabel(hotPath.name, hotPath.index, false, spec.ctrl, spec.shift);
            row.icon = favourite;
            row.id = CM_ACTIVEHOTPATH_MIN + hotPath.index;
            rows.push_back(row);
        }
    if (rows.empty())
    {
        QtMenuPopupRow row;
        row.text = spec.emptyHotPaths;
        row.unavailable = true;
        rows.push_back(row);
    }
    QtMenuPopupRow separator;
    separator.separator = true;
    rows.push_back(separator);
    QtMenuPopupRow customize;
    customize.text = spec.customize;
    customize.id = CM_CUSTOMIZE_HOTPATHS;
    rows.push_back(customize);
    return rows;
}
}

namespace
{
void ApplyApplicationIcon(const QIcon& icon)
{
#if defined(Q_OS_MACOS)
    QApplication::setWindowIcon(icon);
#else
    (void)icon;
#endif
}

QIcon MainWindowIconForIndex(int index)
{
    switch (index)
    {
    case 1:
        return QIcon(QStringLiteral(":/sally/main-icon-red"));
    case 2:
        return QIcon(QStringLiteral(":/sally/main-icon-green"));
    case 3:
        return QIcon(QStringLiteral(":/sally/main-icon-blue"));
    case 4:
        return QIcon(QStringLiteral(":/sally/main-icon-app-blue"));
    case 5:
        return QIcon(QStringLiteral(":/sally/main-icon-gecko"));
    default:
#if defined(Q_OS_MACOS)
        return QIcon(QStringLiteral(":/sally/main-icon-gecko"));
#else
        return QIcon(QStringLiteral(":/sally/main-icon"));
#endif
    }
}
}

QtMainFrame::QtMainFrame(QtMainFrameSpec spec, QtLifecycleTrace& trace)
    : spec_(std::move(spec)),
      trace_(trace)
{
    setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                   Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint |
                   Qt::WindowCloseButtonHint);
    setWindowFlag(Qt::WindowStaysOnTopHint, spec_.alwaysOnTop);
    setWindowTitle(QString::fromStdWString(spec_.title));
    setObjectName("frame");
    setAttribute(Qt::WA_InputMethodEnabled);
    setWindowIcon(MainWindowIconForIndex(spec_.EffectiveMainWindowIconIndex()));
    ApplyApplicationIcon(windowIcon());
    if (spec_.mainWindow.statusArea)
        AddTrayIcon();
    setMinimumSize(spec_.minimumSize.width, spec_.minimumSize.height);
    resize(spec_.defaultSize.width, spec_.defaultSize.height);
}

void QtMainFrame::ForceMainWindowIconIndex(int index)
{
    spec_.mainWindowIconIndexForced = index;
    const QIcon icon = MainWindowIconForIndex(spec_.EffectiveMainWindowIconIndex());
    setWindowIcon(icon);
    ApplyApplicationIcon(icon);
    if (trayIcon_ != nullptr)
        trayIcon_->setIcon(icon);
    for (QWidget* top : QApplication::topLevelWidgets())
        if (top != nullptr && top->objectName() == QStringLiteral("updateWindow"))
            top->setWindowIcon(icon);
}

QtMainFrame::~QtMainFrame()
{
    trace_.Add("frame.destroy.begin");
    if (menuBar_ != nullptr)
    {
        menuBar_->SetMenuLoopListener({});
        menuBar_->SetPopupListener({});
        menuBar_->SetPreparePopups({});
        menuBar_->SetCommandEnabled({});
    }
    trace_.Add("frame.destroyed");
}

bool QtMainFrame::FinalizeBeforeShow(QtPlatformBootstrap& bootstrap)
{
    if (finalized_)
    {
        return true;
    }

    {
        const MenuBarPaletteColors menu = bootstrap.MenuBarPalette(QtMainFrameTheme::Light);
        const FileListColors list = bootstrap.FileListPalette(QtMainFrameTheme::Light);
        QtControlColors light;
        light.face = menu.Fill;
        light.text = menu.Text;
        light.window = list.NormalBk;
        light.windowText = list.NormalText;
        light.highlight = menu.HotFill;
        light.highlightText = menu.HotText;
        light.grayText = QtSystemGrayText();
        light.systemGrayText = light.grayText;
        light.systemHighlight = bootstrap.MainFramePalette(QtMainFrameTheme::Light).LineLight;
        light.windowFrame = bootstrap.ToolTipLook(QtMainFrameTheme::Light).border;
        QtSetControlPainter(std::make_unique<QtSallyControlPainter>(
            QtControlColors::For(light, spec_.theme == QtMainFrameTheme::Dark)));
    }
    QtPanelColors panelColors =
        QtPanelColors::For(bootstrap.MainFramePalette(QtMainFrameTheme::Light),
                           bootstrap.MainFramePalette(QtMainFrameTheme::Dark), spec_.theme == QtMainFrameTheme::Dark);
    panelColors.directoryLine = QtDirectoryLineColors::For(
        bootstrap.MainFramePalette(QtMainFrameTheme::Light), bootstrap.MainFramePalette(QtMainFrameTheme::Dark),
        bootstrap.CaptionPalette(spec_.theme), bootstrap.MenuBarPalette(QtMainFrameTheme::Light).Text,
        spec_.theme == QtMainFrameTheme::Dark);
    {
        const StatusLineCaptionColors caption = bootstrap.CaptionPalette(spec_.theme);
        auto ref = [](const SalRgb& c) { return static_cast<std::uint32_t>(c.R | (c.G << 8) | (c.B << 16)); };
        QtPluginCurrentColor(26) = ref(caption.ActiveText);
        QtPluginCurrentColor(27) = ref(caption.ActiveBk);
        QtPluginCurrentColor(28) = ref(caption.InactiveText);
        QtPluginCurrentColor(29) = ref(caption.InactiveBk);
    }
    panelColors.directoryLine.toolBar =
        QtToolBarColors::For(bootstrap.MainFramePalette(QtMainFrameTheme::Light),
                             bootstrap.MenuBarPalette(QtMainFrameTheme::Light).Text, spec_.theme == QtMainFrameTheme::Dark);
    panelColors.envFont = bootstrap.EnvFont();
    panelColors.panelFont = panelColors.envFont;
    if (const auto& chosen = spec_.appearance.panelFont; chosen.custom)
    {
        panelColors.panelFont.face = chosen.font.face;
        panelColors.panelFont.pixelSize = std::max(1, qRound(std::abs(chosen.font.height) / devicePixelRatioF()));
        panelColors.panelFont.weight = chosen.font.weight;
        panelColors.panelFont.italic = chosen.font.italic != 0;
    }
    panelColors.iconTincture = spec_.appearance.iconTincture;
    panelColors.directoryLine.zoomShown = spec_.appearance.panelZoom;
    panelColors.headerLine = QtHeaderLineColors::For(
        bootstrap.MainFramePalette(QtMainFrameTheme::Light), bootstrap.MainFramePalette(QtMainFrameTheme::Dark),
        bootstrap.MenuBarPalette(QtMainFrameTheme::Light).Text, spec_.theme == QtMainFrameTheme::Dark, bootstrap.HotLight());
    panelColors.vScrollWidth = bootstrap.VerticalScrollBarWidth();
    {
        const sally::colors::SchemeTable* predefined = sally::colors::PredefinedScheme(spec_.colors.scheme);
        const sally::colors::SchemeTable& scheme = predefined != nullptr ? *predefined : spec_.colors.user;
        std::uint32_t values[NUMBER_OF_COLORS];
        for (int i = 0; i < NUMBER_OF_COLORS; i++)
            values[i] = static_cast<std::uint32_t>(scheme[static_cast<size_t>(i)]);
        panelColors.fileList = FileListSchemeColors(values, predefined == nullptr, spec_.theme == QtMainFrameTheme::Dark,
                                                    bootstrap.FileListPalette(spec_.theme));
    }
    if (!spec_.appearance.panelCaption)
    {
        auto& line = panelColors.directoryLine;
        const SalRgb face = line.dark ? SalRgb{45, 45, 48} : bootstrap.MainFramePalette(QtMainFrameTheme::Light).Fill;
        const SalRgb ink = line.dark ? StatusLineDarkInfoText : bootstrap.MenuBarPalette(QtMainFrameTheme::Light).Text;
        line.captionShown = false;
        line.caption = {face, ink, face, ink};
        line.hotPanel = panelColors.fileList.HotPanel;
    }
    {
        const SalRgb face = bootstrap.MainFramePalette(spec_.theme).Fill;
        panelColors.bottomBarFace = QColor(face.R, face.G, face.B);
    }
    panelColors.hScrollHeight = bootstrap.HorizontalScrollBarHeight();
    panelColors.wheelScrollChars = bootstrap.WheelScrollChars();
    panelColors.bottomBar = QtBottomBarColors::For(bootstrap.MainFramePalette(QtMainFrameTheme::Light),
                                                   bootstrap.MenuBarPalette(QtMainFrameTheme::Light).Text,
                                                   spec_.theme == QtMainFrameTheme::Dark);
    panelColors.commandLine = QtCommandLineColors::For(bootstrap.MainFramePalette(QtMainFrameTheme::Light),
                                                       bootstrap.FileListPalette(QtMainFrameTheme::Light).NormalBk,
                                                       bootstrap.FileListPalette(QtMainFrameTheme::Light).NormalText,
                                                       spec_.theme == QtMainFrameTheme::Dark);
    LoadQtPanelIcons(spec_.client.folderIconFile, panelColors);
    spec_.client.bottomBar.visible = spec_.bars.bottomToolBar;
    spec_.client.commandLine.visible = spec_.bars.commandLine;
    auto* client = new QtMainClient(spec_.client, bootstrap.MainFramePalette(spec_.theme),
                                    spec_.theme == QtMainFrameTheme::Dark, panelColors, this);
    mainClient_ = client;
    client->ApplySingleClick(spec_.appearance.singleClick);
    client->ApplyInfoLineContent(spec_.appearance.infoLineContent);
    QtInitIconOverlays(spec_.appearance.customOverlays, spec_.appearance.disabledOverlays);
    const bool darkRules = spec_.theme == QtMainFrameTheme::Dark;
    client->LeftPanel()->ItemsBox()->SetHighlightRules(spec_.colors.rules, darkRules);
    client->RightPanel()->ItemsBox()->SetHighlightRules(spec_.colors.rules, darkRules);
    PrepareUserMenu();
    client->SetPanelActivated([this](bool left) { PluginEvent(3, left ? 3u : 4u); });
    for (const auto& entry : spec_.dropDowns.hotPaths)
        hotPaths_.Set(entry.index, {entry.name, entry.path, entry.visible});
    StartTaskRegistry();
    QtDialogHost::SetHelpRequest([self = QPointer<QtMainFrame>(this)](std::uint32_t helpId) {
        if (self != nullptr)
            self->OpenManual(static_cast<int>(WebHelpRequest::Topic), helpId, false);
    });
    dispatchMenu_ = [this, client](unsigned id) {
        sally::diagnostics::RecordActivity(sally::diagnostics::Activity::Command, static_cast<std::uint16_t>(id));
        if (!client->TreeAllowsCommand(id))
            return;
        if (client->SwitchingTabs() && id != CM_EXIT && id != CM_SAVECONFIG)
            return;
        if (HelpModeCommand(id))
            return;
        if (id == CM_COMMAND_PALETTE)
        {
            OpenCommandPalette();
            return;
        }
        if (BarsCommand(id) || client->PanelLinesCommand(id))
            return;
        if (id == CM_AUTOCONFIG)
        {
            QTimer::singleShot(0, this, &QtMainFrame::OpenArchiverScan);
            return;
        }
        if (spec_.client.liveListing && PluginCommand(id))
            return;
        if (id >= CM_USERMENU_MIN && id <= CM_USERMENU_MAX)
        {
            client->RunUserMenuItem(static_cast<int>(id - CM_USERMENU_MIN));
            return;
        }
        if (id == CM_USERMENU)
        {
            OpenUserMenu();
            return;
        }
        if (id == CM_MENU)
        {
            if (menuBar_ != nullptr)
                menuBar_->EnterMenu();
            return;
        }
        if (id == CM_CUSTOMIZETOP || id == CM_CUSTOMIZEMIDDLE || id == CM_CUSTOMIZELEFT || id == CM_CUSTOMIZERIGHT)
        {
            CustomizeToolBar(id == CM_CUSTOMIZETOP      ? MainToolBarKind::Top
                             : id == CM_CUSTOMIZEMIDDLE ? MainToolBarKind::Middle
                             : id == CM_CUSTOMIZELEFT   ? MainToolBarKind::Left
                                                        : MainToolBarKind::Right);
            return;
        }
        if (PanelKeyCommand(id))
            return;
        if (id >= CM_HOTPATH_GO_FIRST && id <= CM_HOTPATH_GO_LAST)
            GoToHotPath(static_cast<int>(id - CM_HOTPATH_GO_FIRST), client->ActivePanel());
        else if (id >= CM_HOTPATH_OTHER_FIRST && id <= CM_HOTPATH_OTHER_LAST)
            GoToHotPath(static_cast<int>(id - CM_HOTPATH_OTHER_FIRST), 1 - client->ActivePanel());
        else if (id >= CM_HOTPATH_SET_FIRST && id <= CM_HOTPATH_SET_LAST)
            DefineHotPath(static_cast<int>(id - CM_HOTPATH_SET_FIRST));
        else if (id == CM_HOTPATH_SET_FREE)
            DefineHotPath(hotPaths_.FirstUnassigned());
        else if (id >= CM_ACTIVEHOTPATH_MIN && id < CM_ACTIVEHOTPATH_MIN + HotPathsCount)
            GoToHotPath(static_cast<int>(id - CM_ACTIVEHOTPATH_MIN), client->ActivePanel());
        else if (id >= CM_LEFTHOTPATH_MIN && id < CM_LEFTHOTPATH_MIN + HotPathsCount)
            GoToHotPath(static_cast<int>(id - CM_LEFTHOTPATH_MIN), 0);
        else if (id >= CM_RIGHTHOTPATH_MIN && id < CM_RIGHTHOTPATH_MIN + HotPathsCount)
            GoToHotPath(static_cast<int>(id - CM_RIGHTHOTPATH_MIN), 1);
        else if (id == CM_OPENHOTPATHS || id == CM_OPENHOTPATHSDROP)
            OpenHotPaths();
        else if (id >= CM_LEFTMODE_1 && id <= CM_LEFTMODE_10)
            client->LeftPanel()->ItemsBox()->SetViewTemplate(static_cast<int>(id - CM_LEFTMODE_1));
        else if (id >= CM_RIGHTMODE_1 && id <= CM_RIGHTMODE_10)
            client->RightPanel()->ItemsBox()->SetViewTemplate(static_cast<int>(id - CM_RIGHTMODE_1));
        else if (id == CM_LCHANGEDRIVE || id == CM_RCHANGEDRIVE)
            QTimer::singleShot(0, this, [this, id] { OpenDriveMenu(id == CM_LCHANGEDRIVE); });
        else if (id == CM_EXIT)
            QTimer::singleShot(0, this, [this] { close(); });
        else if (id == CM_ALWAYSONTOP)
            ToggleAlwaysOnTop();
        else if (id == CM_CONFIGURATION || id == CM_SORTOPTIONS)
            OpenConfiguration(id == CM_SORTOPTIONS ? 5 : 0);
        else if (id == CM_LCUSTOMIZEVIEW || id == CM_RCUSTOMIZEVIEW)
            OpenConfiguration(4, (id == CM_LCUSTOMIZEVIEW ? client->LeftPanel() : client->RightPanel())->ItemsBox()->ViewTemplate());
        else if (id == CM_CUSTOMIZE_HOTPATHS || id == CM_CUSTOMIZEHP)
        {
            if (id == CM_CUSTOMIZEHP && hotPathsBar_ == nullptr)
                BarsCommand(CM_TOGGLEHOTPATHSBAR);
            OpenConfiguration(1);
        }
        else if (id == CM_CUSTOMIZE_USERMENU || id == CM_CUSTOMIZEUM)
        {
            if (id == CM_CUSTOMIZEUM && userMenuBar_ == nullptr)
                BarsCommand(CM_TOGGLEUSERMENUTOOLBAR);
            OpenConfiguration(2);
        }
        else if (id == CM_SAVECONFIG)
            SaveConfigurationCommand();
        else if (id == CM_EXPORTCONFIG)
            ExportConfigurationCommand();
        else if (id == CM_IMPORTCONFIG)
            ImportConfigurationCommand();
        else if (id == CM_SKILLLEVEL)
            SkillLevelCommand();
        else if (HelpCommand(id))
            return;
        else if (id == CM_SWAPPANELS && spec_.client.liveListing)
        {
            if (client->SwapPanels())
            {
                PluginEvent(2, 0);
                std::swap(spec_.leftToolBar, spec_.rightToolBar);
                SetupPanelToolBars();
            }
        }
        else if (spec_.client.liveListing && client->NavigationCommand(id))
            return;
        else if (id == CM_DIRHISTORY)
            OpenWorkingDirectories(client->ActivePanel());
        else if (id == CM_FILEHISTORY)
            OpenFileHistory();
        else if (id == CM_ACTIVESELECT || id == CM_ACTIVEUNSELECT)
            client->SelectUnselect(id == CM_ACTIVESELECT);
        else if (id == CM_STORESEL)
            client->StoreSelection();
        else if (id == CM_RESTORESEL)
            client->RestoreSelection();
        else if (id == CM_RENAMEFILE)
            client->QuickRename();
        else if (id == CM_DOSSHELL || id == CM_DEFAULT_SHELL || id == CM_DEFAULT_SHELL_ADMIN || id == CM_WT_DEFAULT_PROFILE ||
                 id == CM_WT_REFRESH_PROFILES || (id >= CM_SHELL_SHORTCUT1 && id <= CM_SHELL_SHORTCUT3) ||
                 (id >= CM_WT_PROFILE_MIN && id <= CM_WT_PROFILE_MAX))
            client->CommandShell(id);
    };
    QtSetMenuCommandHandler(dispatchMenu_);
    auto* paletteKey = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this);
    connect(paletteKey, &QShortcut::activated, this, [this] {
        if (!PluginHotKey(0x0350))
            OpenCommandPalette();
    });
    client->setObjectName("client");
    client->SetHotPathAssign(
        [this](unsigned firstId) {
            std::vector<QtMenuPopupRow> rows;
            QtIconTextBarSpec::Item favourite;
            favourite.stock = "favorites";
            const SalIconPixels icon = QtIconTextBarItemIcon(favourite);
            for (int index = 0; index < HotPathsCount; index++)
            {
                const HotPathState::Entry& entry = *hotPaths_.Get(index);
                if (index >= HotPathsWithKeys && !entry.Assigned())
                    continue;
                QtMenuPopupRow row;
                row.text = HotPathMenuLabel(entry.name, index, index < HotPathsWithKeys, spec_.dropDowns.ctrl,
                                            spec_.dropDowns.shift);
                row.id = firstId + static_cast<unsigned>(index);
                if (entry.Assigned())
                    row.icon = icon;
                rows.push_back(row);
            }
            const int unassigned = hotPaths_.FirstUnassigned();
            if (unassigned >= 0 && spec_.client.catalog != nullptr)
                if (const std::wstring* text = spec_.client.catalog->FindStringPointer(IDS_NEWHOTPATH))
                {
                    QtMenuPopupRow row;
                    row.text = *text;
                    row.id = firstId + static_cast<unsigned>(unassigned);
                    rows.push_back(row);
                }
            return rows;
        },
        [this](int index, const std::wstring& path) { return AssignHotPath(index, path); });
    client->SetDirectoryMenuHotPaths(
        [this](unsigned firstId) {
            std::vector<QtMenuPopupRow> rows;
            QtIconTextBarSpec::Item favourite;
            favourite.stock = "favorites";
            const SalIconPixels icon = QtIconTextBarItemIcon(favourite);
            for (int index = 0; index < HotPathsCount; index++)
            {
                const HotPathState::Entry& entry = *hotPaths_.Get(index);
                if (!entry.Assigned())
                    continue;
                QtMenuPopupRow row;
                row.text = HotPathMenuLabel(entry.name, index, false, spec_.dropDowns.ctrl, spec_.dropDowns.shift);
                row.id = firstId + static_cast<unsigned>(index);
                row.icon = icon;
                rows.push_back(row);
            }
            return rows;
        },
        [this](int index) {
            const HotPathState::Entry* entry = hotPaths_.Get(index);
            return entry != nullptr && entry->Assigned() ? entry->path : std::wstring();
        });
    setCentralWidget(client);
    const bool dark = spec_.theme == QtMainFrameTheme::Dark;
    topRebar_ = new QtTopRebar(bootstrap.MainFramePalette(spec_.theme), dark, client);
    topRebar_->setObjectName("rebar");
    client->SetTopRebar(topRebar_, spec_.topRebar.height);
    trace_.Add("frame.toprebar.created");
    const bool cues = spec_.keyboardCues >= 0 ? spec_.keyboardCues == 1 : bootstrap.KeyboardCuesAlwaysVisible();
    menuBar_ = new QtMenuBar(spec_.menuBar.labels, bootstrap.MenuFont(), cues,
                             bootstrap.MenuBarPalette(spec_.theme), topRebar_);
    menuBar_->setObjectName("menuBar");
    menuBar_->SetAltCharactersSkipped(spec_.client.panels.quickSearchEnterAlt);
    menuBar_->SetAccessibleNames(spec_.client.accessible.menuBar, spec_.client.accessible.open);
    trace_.Add("frame.menubar.created");
    toolTip_ = new QtToolTip(bootstrap.ToolTipLook(spec_.theme), this);
    StockIcon defaultDriveIcon = StockIcon::DriveSystem;
    for (const QtDriveBarSpec::Item& item : spec_.driveMenu)
        if (item.holdsWindows || item.text == L"/")
        {
            defaultDriveIcon = DriveBarDriveIcon(static_cast<DriveKind>(item.driveType), true, item.holdsWindows);
            break;
        }
    client->SetDefaultDriveIconId(defaultDriveIcon);
    client->SetShowHint([this](QWidget* owner, const QPoint& at, const std::wstring& text) {
        toolTip_->ShowHint(owner, text, at.x(), at.y());
    });
    splitToolTip_ = new QtToolTip(bootstrap.ToolTipLook(spec_.theme), this);
    splitToolTip_->setObjectName("splitToolTip");
    client->SetSplitTip([this](const std::wstring& text, const QPoint& global) {
        if (text.empty())
            splitToolTip_->Untrack();
        else
            splitToolTip_->Track(this, text, global.x(), global.y());
    });
    client->SetOpenConfiguration([this](int mode) { OpenConfiguration(mode, -1, std::wstring()); });
    client->SetShellShortcutConflicts([this](size_t slot)
                                      { return ShellShortcutConflicts(slot); });
    client->SetChoiceShortcut([this](const std::wstring& id)
                              { return EnsureActions() ? ShortcutText(id, ActionContext()) : std::wstring(); });
    QtDialogLink::copyMenu = [self = QPointer<QtMainFrame>(this)](const QPoint& at, std::function<void()> copy) {
        if (!self || self->menuBar_ == nullptr || self->spec_.client.catalog == nullptr)
            return;
        QtMenuPopupRow row;
        row.id = 1;
        if (const std::wstring* text = self->spec_.client.catalog->FindStringPointer(IDS_COPYTOCLIPBOARD))
            row.text = *text;
        self->menuBar_->OpenDropDown({row}, QRect(at, QSize(0, 0)), std::wstring(), {}, false, -1, [copy = std::move(copy)](unsigned id) {
            if (id == 1)
                copy();
        });
    };
    client->SetOpenMenu([this](const std::vector<QtMenuPopupRow>& rows, const QPoint& global,
                               std::function<void(unsigned)> chosen) {
        menuBar_->OpenDropDown(rows, QRect(global, QSize(0, 0)), std::wstring(), nullptr, false, -1, std::move(chosen));
    });
    client->SetOpenDropMenu([this](const std::vector<QtMenuPopupRow>& rows, const QRect& button, bool selectFirst,
                                   std::function<void(unsigned)> chosen) {
        auto delivered = std::make_shared<bool>(false);
        auto deliver = [delivered, chosen](unsigned id) {
            if (*delivered)
                return;
            *delivered = true;
            chosen(id);
        };
        menuBar_->OpenDropDown(
            rows, button, std::wstring(), [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); }, false,
            selectFirst ? 0 : -1, deliver);
    });
    if (client->BottomToolBar() != nullptr)
        client->BottomToolBar()->SetToolTip(toolTip_);
    for (QtPanel* panel : {client->LeftPanel(), client->RightPanel()})
    {
        panel->DirectoryLine()->DriveButton()->SetToolTip(toolTip_, spec_.client.accessible.driveTooltip);
        panel->DirectoryLine()->SetToolTip(toolTip_);
    }
    if (!spec_.driveMenu.empty())
    {
        if (spec_.client.liveListing)
        {
            std::vector<std::wstring> roots;
            for (const QtDriveBarSpec::Item& item : spec_.driveVolumes.empty() ? spec_.driveMenu : spec_.driveVolumes)
                if (!item.root.empty())
                    roots.push_back(item.root);
            client->SetVolumeRoots(std::move(roots));
        }
        std::vector<QtMenuPopupRow> rows;
        int current = -1;
        for (const QtDriveBarSpec::Item& item : spec_.driveMenu)
        {
            QtMenuPopupRow row;
            row.separator = item.separator;
            row.text = item.menuText;
            row.checked = item.checked;
            row.unavailable = item.unavailable;
            if (!item.separator)
                row.icon = QtDriveBarItemIcon(item);
            if (item.checked)
                current = static_cast<int>(rows.size());
            rows.push_back(std::move(row));
        }
        for (int side = 0; side < 2; side++)
        {
            QtPanel* panel = side == 0 ? client->LeftPanel() : client->RightPanel();
            QtDriveButton* button = panel->DirectoryLine()->DriveButton();
            button->SetDropDown([this, rows, current, button, client, side](const QRect& global) {
                if (spec_.client.liveListing)
                {
                    const std::vector<QtDriveBarSpec::Item> items = LiveDriveMenuItems(side);
                    std::vector<QtMenuPopupRow> live;
                    int holder = DriveBarHolderIndex(items, client->PanelFolder(side), NativePathFlavor());
                    if (client->IsPluginFsPanel(side))
                    {
                        holder = -1;
                        for (size_t i = 0; i < items.size(); i++)
                            if (items[i].place == QtDriveBarSpec::Item::Place::PluginFs && items[i].checked)
                            {
                                holder = static_cast<int>(i);
                                break;
                            }
                    }
                    for (size_t i = 0; i < items.size(); i++)
                    {
                        QtMenuPopupRow row;
                        row.separator = items[i].separator;
                        row.text = items[i].menuText;
                        row.id = static_cast<unsigned>(i + 1);
                        row.checked = static_cast<int>(i) == holder;
                        row.unavailable = items[i].unavailable;
                        if (!row.separator)
                            row.icon = QtDriveBarItemIcon(items[i]);
                        live.push_back(std::move(row));
                    }
                    menuBar_->OpenDropDown(live, global, std::wstring(), [button] { button->SetPressed(false); }, true,
                                           holder, [this, items, side](unsigned id) {
                                               if (id >= 1 && id <= items.size())
                                                   QTimer::singleShot(0, this, [this, item = items[id - 1], side]
                                                                      { ChooseDriveItem(side, item, false); });
                                           });
                    menuBar_->SetDropDownContext([this, items, side](unsigned id, const QPoint& at) {
                        return id >= 1 && id <= items.size() ? DriveItemMenu(side, items[id - 1], false, at) : std::function<void()>();
                    });
                    return;
                }
                std::vector<QtMenuPopupRow> shown = rows;
                int checked = current;
                const std::wstring folder = client->PanelFolder(side);
                if (!folder.empty())
                {
                    checked = DriveBarHolderIndex(spec_.driveMenu, folder, NativePathFlavor());
                    for (size_t i = 0; i < shown.size(); i++)
                        shown[i].checked = static_cast<int>(i) == checked;
                }
                menuBar_->OpenDropDown(shown, global, std::wstring(), [button] { button->SetPressed(false); }, true,
                                       checked);
            });
        }
    }
    const QtToolBarColors barColors = QtToolBarColors::For(bootstrap.MainFramePalette(QtMainFrameTheme::Light),
                                                           bootstrap.MenuBarPalette(QtMainFrameTheme::Light).Text, dark);
    const std::shared_ptr<const QtToolBarImages> images =
        std::make_shared<const QtToolBarImages>(QtToolBarImages::Build(barColors.face));
    {
        const MainFramePaletteColors system = bootstrap.MainFramePalette(QtMainFrameTheme::Light);
        const MenuBarPaletteColors systemMenu = bootstrap.MenuBarPalette(QtMainFrameTheme::Light);
        QtMenuPopupColors popupColors;
        popupColors.system = MenuPopupLightPalette(system.LineDark, system.Fill, systemMenu.HotFill, systemMenu.Text,
                                                   systemMenu.HotText, system.LineLight);
        popupColors.theme = dark ? MenuPopupDarkPalette : popupColors.system;
        popupColors_ = popupColors;
        popupImages_ = images;
        popupArrow_ = QtMenuPopup::ArrowGlyph(bootstrap.MenuFont(), spec_.menuBar.arrowFile);
        if (spec_.menuBar.popupsForSkill && MainMenuSkillFromConfig(spec_.skillLevel) != MainMenuAdvanced)
            spec_.menuBar.popups = spec_.menuBar.popupsForSkill(MainMenuSkillFromConfig(spec_.skillLevel));
        ApplyMenuPopups();
        if (mainClient_ != nullptr)
        {
            const QtMenuFontSpec menuFont = bootstrap.MenuFont();
            const bool cues = bootstrap.KeyboardCuesAlwaysVisible();
            const MenuBarPaletteColors barPalette = bootstrap.MenuBarPalette(spec_.theme);
            const QImage arrow = QtMenuPopup::ArrowGlyph(menuFont, spec_.menuBar.arrowFile);
            const std::wstring action = spec_.menuBar.executeAction;
            const auto names = spec_.client.accessible;
            mainClient_->SetMenuBarMaker([=](const std::vector<std::wstring>& labels,
                                             const std::vector<std::vector<QtMenuPopupRow>>& rows, QWidget* parent) {
                auto* bar = new QtMenuBar(labels, menuFont, cues, barPalette, parent);
                bar->SetAccessibleNames(names.menuBar, names.open);
                bar->SetPopups(rows, popupColors, images, arrow, action);
                return bar;
            });
        }
        connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::aboutToBlock, this,
                [this] { RefreshBarChecks(); });
        if (spec_.client.liveListing)
        {
            menuBar_->SetCommandEnabled([client](unsigned id, bool original) { return client->MenuCommandEnabled(id, original); });
            if (!enablersAtIdle_)
            {
                enablersAtIdle_ = true;
                connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::aboutToBlock, this,
                        [this] { RefreshBarEnablers(); });
            }
        }
        menuBar_->SetPreparePopups([this, client](std::vector<QtMenuPopupRow>& rows)
                                   {
                if (!menuBar_->InMenuLoop() && !menuBar_->OpenedPopup())
                    client->CaptureMenuUndoTarget();
                if (spec_.client.liveListing && std::any_of(rows.begin(), rows.end(), [](const auto& row)
                                                            { return row.id == CML_FILES_VIEWWITH || row.id == CML_FILES_EDITWITH; }))
                {
                    std::vector<commands::FileChoice> viewers, editors;
                    for (auto& row : rows)
                    {
                        if (row.id == CML_FILES_VIEWWITH)
                            row.children = client->WithRows(false, viewers);
                        else if (row.id == CML_FILES_EDITWITH)
                            row.children = client->WithRows(true, editors);
                    }
                    const int panel = client->ActivePanel();
                    menuBar_->SetChosen([self = QPointer<QtMainFrame>(this), panel, current = client->CaptureWithTarget(panel),
                                         viewers = std::move(viewers), editors = std::move(editors)](unsigned id)
                                        {
                        if (!self)
                            return;
                        const bool edit = id >= CM_EDITWITH_MIN && id <= CM_EDITWITH_MAX;
                        if (!edit && (id < CM_VIEWWITH_MIN || id > CM_VIEWWITH_MAX))
                        {
                            QtPostMenuCommand(id);
                            return;
                        }
                        const auto& choices = edit ? editors : viewers;
                        const size_t index = id - (edit ? CM_EDITWITH_MIN : CM_VIEWWITH_MIN);
                        if (index < choices.size() && current())
                            self->mainClient_->ViewOrEdit(panel, edit, 0, static_cast<int>(choices[index].Handler)); });
                }
                else if (std::any_of(rows.begin(), rows.end(), [](const auto& row)
                                     { return row.id == CM_UNDO; }))
                {
                    menuBar_->SetChosen([self = QPointer<QtMainFrame>(this), undo = client->MenuUndoAction()](unsigned id) {
                        if (!self)
                            return;
                        if (id != CM_UNDO)
                            QtPostMenuCommand(id);
                        else if (!self->HelpModeCommand(id))
                            undo();
                    });
                }
                else
                    menuBar_->SetChosen({});
                CheckShowRows(rows);
                if (spec_.client.liveListing)
                    AddPluginRows(rows);
                for (size_t i = 0; i < rows.size(); i++)
                    if (rows[i].id == CM_DEFAULT_SHELL && spec_.client.liveListing)
                    {
                        if (i > 0 && rows[i - 1].id == CM_WT_MENU_ROOT)
                            rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(--i));
                        const std::vector<QtMenuPopupRow> terminal = client->WindowsTerminalRows();
                        rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(i), terminal.begin(), terminal.end());
                        break;
                    }
                for (auto& row : rows)
                    if (row.id == CML_COMMANDS_USERMENU && userMenuFromItems_)
                    {
                        RefreshUserMenu();
                        row.children = UserMenuPopupRows();
                    }
                for (auto& row : rows)
                    if (row.id == CML_FILES_NEW && spec_.client.liveListing)
                        row.children = client->NewMenuRows();
                for (auto& row : rows)
                    if (row.id == CM_ALWAYSONTOP)
                        row.checked = spec_.alwaysOnTop;
                for (size_t i = 0; spec_.client.liveListing && i < rows.size(); i++)
                    if (rows[i].id == CML_LEFT_VIEWS1 || rows[i].id == CML_RIGHT_VIEWS1)
                    {
                        const unsigned first = rows[i].id == CML_LEFT_VIEWS1 ? CM_LEFTMODE_1 : CM_RIGHTMODE_1;
                        size_t end = i + 1;
                        while (end < rows.size() && rows[end].id >= first && rows[end].id < first + ViewTemplateCount)
                            end++;
                        const std::vector<QtMenuPopupRow> views = ViewModeRows(client->Views(), first, true);
                        rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(i) + 1, rows.begin() + static_cast<std::ptrdiff_t>(end));
                        rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(i) + 1, views.begin(), views.end());
                        break;
                    }
                for (auto& row : rows)
                    if (row.id >= CM_LEFTMODE_1 && row.id <= CM_RIGHTMODE_10 &&
                        (row.id <= CM_LEFTMODE_10 || row.id >= CM_RIGHTMODE_1))
                    {
                        const bool left = row.id <= CM_LEFTMODE_10;
                        const QtPanel* panel = left ? client->LeftPanel() : client->RightPanel();
                        row.checked = static_cast<int>(row.id - (left ? CM_LEFTMODE_1 : CM_RIGHTMODE_1)) ==
                                      panel->ItemsBox()->ViewTemplate();
                    }
                    else if (row.id == CM_LCUSTOMIZEVIEW || row.id == CM_RCUSTOMIZEVIEW)
                        row.unavailable = !client->NavigationCommandEnabled(row.id, !row.unavailable);
                    else if (!spec_.client.liveListing)
                        continue;
                    else if (row.id == CM_CLIPPASTE)
                        row.text = client->PasteMenuLabel(row.text);
                    else if (row.id == CM_LCHANGEFILTER || row.id == CM_RCHANGEFILTER)
                        row.checked = client->PanelFilter(row.id == CM_LCHANGEFILTER ? 0 : 1).enabled;
                    else if (row.id == CML_COMMANDS_TABS)
                    {
                        const auto& tabs = (client->LeftPanelActive() ? client->LeftPanel() : client->RightPanel())->TabStrip()->tabs;
                        for (auto& command : row.children)
                            if (command.id == CM_TAB_LOCK)
                                command.checked = tabs.ActiveTab().Locked;
                            else if (command.id == CM_TAB_TOGGLEBAR)
                                command.checked = client->ShowTabs();
                    }
                    else if (row.id == CML_LEFT_SORTBY || row.id == CML_RIGHT_SORTBY)
                    {
                        const QtPanel* panel = row.id == CML_LEFT_SORTBY ? client->LeftPanel() : client->RightPanel();
                        for (size_t i = 0; i < row.children.size() && i < std::size(SortByMenuRows); i++)
                            row.children[i].checked = static_cast<int>(i) == static_cast<int>(panel->ItemsBox()->Sort().type);
                    }
                    else if (row.id == CML_LEFT_GO || row.id == CML_RIGHT_GO)
                    {
                        const auto extra = WorkingDirectoryRows(row.id == CML_LEFT_GO ? CM_LEFTHISTORYPATH_MIN : CM_RIGHTHISTORYPATH_MIN, 10);
                        if (!extra.empty())
                        {
                            QtMenuPopupRow separator;
                            separator.separator = true;
                            row.children.push_back(separator);
                            row.children.insert(row.children.end(), extra.begin(), extra.end());
                            AssignHotKeys(row.children);
                        }
                    }
                if (EnsureActions())
                    ApplyMenuShortcuts(rows); });
        menuBar_->SetMenuLoopListener([client](bool open) {
            if (open)
            {
                client->CaptureMenuUndoTarget();
                client->CancelPanelsUI();
            }
            if (client->BottomToolBar() != nullptr)
                client->BottomToolBar()->SetMenuLoop(open);
        });
        menuBar_->SetPopupListener([client](bool open) {
            if (open)
                client->CancelPanelsUI();
            if (client->BottomToolBar() != nullptr)
                client->BottomToolBar()->SetModalMenu(open);
        });
    }
    barColors_ = barColors;
    images_ = images;
    SetupPanelToolBars();
    envFont_ = bootstrap.EnvFont();
    menuFont_ = bootstrap.MenuFont();
    dark_ = dark;
    setProperty("themeDark", dark);
    bars_ = spec_.bars;
    MainBarsStart(bars_, spec_.barsStored);
    new QtRightClick(topRebar_, [this](const QPoint&, const QPoint& global) { return BarsMenu(MainBarsMenuOwner::Rebar, global); });
    new QtRightClick(menuBar_, [this](const QPoint&, const QPoint& global) { return BarsMenu(MainBarsMenuOwner::Rebar, global); });
    client->SetBarsMenu([this](MainBarsMenuOwner owner, const QPoint& global) { return BarsMenu(owner, global); });
    client->SetAcceleratorKey([this](QKeyEvent* event) { return AcceleratorKey(event); });
    ApplyBars();
    if (dark && bars_.driveBar2)
        topRebar_->ApplyDarkBandStyle();
    PublishBars();
    if (spec_.client.liveListing)
    {
        auto shortcut = [this](const QKeySequence& sequence, std::function<void()> action) {
            auto* key = new QShortcut(sequence, this);
            key->setContext(Qt::WindowShortcut);
            QObject::connect(key, &QShortcut::activated, this, [this, action = std::move(action)] {
                menuBar_->CommandShortcutUsed();
                action();
            });
            return key;
        };
        shortcut(QKeySequence(Qt::ALT | Qt::Key_F12), [this] { OpenWorkingDirectories(mainClient_->ActivePanel()); });
        for (int panel = 0; panel < 2; ++panel)
            (panel == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel())->DirectoryLine()->SetHistoryClicked(
                [this, panel] { OpenWorkingDirectories(panel); });
        for (int digit = 0; digit <= 9; digit++)
        {
            const int index = HotPathState::DigitIndex(digit);
            const Qt::Key key = static_cast<Qt::Key>(Qt::Key_0 + digit);
            shortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | key), [this, index] { DefineHotPath(index); });
            for (Qt::KeyboardModifiers modifiers : {Qt::KeyboardModifiers(Qt::ControlModifier),
                                                    Qt::KeyboardModifiers(Qt::ShiftModifier)})
            {
                QShortcut* active = shortcut(QKeySequence(QKeyCombination(modifiers, key)), [this, index] {
                    GoToHotPath(index, mainClient_->ActivePanel());
                });
                QShortcut* other = shortcut(QKeySequence(QKeyCombination(modifiers | Qt::AltModifier, key)), [this, index] {
                    GoToHotPath(index, 1 - mainClient_->ActivePanel());
                });
                if (modifiers == Qt::ShiftModifier)
                {
                    shiftHotPathKeys_.push_back(active);
                    shiftHotPathKeys_.push_back(other);
                }
            }
        }
        ApplyShiftForHotPaths(spec_.client.panels.shiftForHotPaths);
        shortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Equal), [this] { DefineHotPath(hotPaths_.FirstUnassigned()); });
        shortcut(QKeySequence(Qt::SHIFT | Qt::Key_F9), [this] { OpenHotPaths(); });
        shortcut(QKeySequence(Qt::ALT | Qt::Key_F11), [this] { OpenFileHistory(); });
        shortcut(QKeySequence(Qt::CTRL | Qt::Key_I), [this] { RunLastPluginCommand(); });
        StartPlugins();
    }
    {
        auto* key = new QShortcut(QKeySequence(Qt::Key_F9), this);
        key->setContext(Qt::WindowShortcut);
        QObject::connect(key, &QShortcut::activated, this, [this] {
            menuBar_->CommandShortcutUsed();
            OpenUserMenu();
        });
    }
    if (mainClient_ != nullptr)
    {
        mainClient_->SetPanelsChanged([this] {
            UpdateDriveBars();
            UpdateTitle();
        });
        UpdateTitle();
        UpdateDriveBars();
    }
    client->SetTopRebarHeight(topRebar_->NeededHeight());

    if (!bootstrap.FinalizeMainFrame(static_cast<std::uintptr_t>(winId()), spec_))
    {
        return false;
    }

    finalized_ = true;
    trace_.Add("frame.theme.finalized");
    return true;
}

void QtMainFrame::RunStartupActions(const std::vector<bool>& editActions)
{
    if (editActions.empty())
        return;
    auto* wait = new QTimer(this);
    wait->setInterval(50);
    auto deadline = std::make_shared<int>(200);
    QObject::connect(wait, &QTimer::timeout, this, [this, wait, deadline, editActions] {
        if (!mainClient_->Listed(mainClient_->ActivePanel()) && --*deadline > 0)
            return;
        wait->stop();
        wait->deleteLater();
        for (const bool edit : editActions)
            mainClient_->ViewOrEdit(mainClient_->ActivePanel(), edit);
    });
    wait->start();
}

void QtMainFrame::ShowError(const std::wstring& title, const std::wstring& text)
{
    QtMessageBox::Show(title, text, QtSystemIcon::Exclamation, QtControls(), nullptr);
}

bool QtMainFrame::Show(QtPlatformBootstrap& bootstrap)
{
    trace_.Add("frame.show.begin");
    if (spec_.usePhysicalNormalRect && spec_.showState != QtMainFrameShowState::Normal)
    {
        show();
        if (!bootstrap.ApplyMainFramePlacement(static_cast<std::uintptr_t>(winId()), spec_))
            return false;
        if (spec_.showState == QtMainFrameShowState::Maximized)
            showMaximized();
        else
            showMinimized();
        trace_.Add("frame.shown");
        return true;
    }
    switch (spec_.showState)
    {
    case QtMainFrameShowState::Minimized:
        showMinimized();
        break;
    case QtMainFrameShowState::Maximized:
        showMaximized();
        break;
    case QtMainFrameShowState::Normal:
        show();
        break;
    }
    if (!bootstrap.ApplyMainFramePlacement(static_cast<std::uintptr_t>(winId()), spec_))
    {
        return false;
    }
    trace_.Add("frame.shown");
    return true;
}

bool QtMainFrame::OpenDriveMenu(bool left)
{
    if (mainClient_ == nullptr)
        return false;
    if (left != mainClient_->LeftPanelActive())
        mainClient_->ChangePanel();
    QtPanel* panel = left ? mainClient_->LeftPanel() : mainClient_->RightPanel();
    return panel != nullptr && panel->DirectoryLine()->DriveButton()->Drop(QRect(panel->ItemsBox()->mapToGlobal(QPoint(0, 0)), QSize(1, 0)));
}

void QtMainFrame::UpdateDriveBars()
{
    if (mainClient_ == nullptr)
        return;
    if (spec_.client.liveListing)
        for (int panel = 0; panel < 2; ++panel)
            if (!mainClient_->PanelFolder(panel).empty())
                mainClient_->SetDriveIconId(panel, DriveBarIconIdForPath(spec_.driveMenu, mainClient_->PanelFolder(panel),
                                                                         NativePathFlavor()));
    if (driveBar_ == nullptr)
        return;
    const bool leftActive = mainClient_->LeftPanelActive();
    const std::wstring first = mainClient_->PanelFolder(driveBar2_ == nullptr ? (leftActive ? 0 : 1) : 0);
    if (!first.empty())
        driveBar_->SetCurrentPath(first, NativePathFlavor());
    if (driveBar2_ != nullptr && !mainClient_->PanelFolder(1).empty())
        driveBar2_->SetCurrentPath(mainClient_->PanelFolder(1), NativePathFlavor());
}

std::vector<QtDriveBarSpec::Item> QtMainFrame::LiveDriveMenuItems(int panel) const
{
    using Place = QtDriveBarSpec::Item::Place;
    std::vector<QtDriveBarSpec::Item> items;
    for (const QtDriveBarSpec::Item& volume : spec_.driveMenu)
    {
        QtDriveBarSpec::Item item = volume;
        item.checked = false;
        if (!item.root.empty())
            item.menuText = DriveMenuRowText(item, mainClient_->FreeSpaceText(item.root));
        items.push_back(std::move(item));
    }
    auto separator = [&items] {
        if (!items.empty() && !items.back().separator)
        {
            QtDriveBarSpec::Item s;
            s.separator = true;
            items.push_back(s);
        }
    };
    auto place = [&items](wchar_t key, const std::wstring& text, Place kind, const char* stock) {
        QtDriveBarSpec::Item item;
        item.menuText = std::wstring(1, key) + L"\t" + text;
        item.name = text;
        item.stock = stock;
        item.place = kind;
        items.push_back(std::move(item));
    };
    const LiveDriveMenuTexts& texts = spec_.liveDriveMenu;
    const ConfigChangeDriveValues& shown = spec_.changeDrive;
    for (const QtMainClient::PluginFsDriveRow& open : mainClient_->PluginFsDriveRows(panel))
    {
        QtDriveBarSpec::Item item;
        item.menuText = open.title;
        item.name = open.title;
        item.place = open.otherPanel ? Place::PluginFsOther : Place::PluginFs;
        item.unavailable = open.otherPanel;
        item.checked = open.own;
        item.pluginFs = open.fs;
        items.push_back(std::move(item));
    }
    separator();
    if (!texts.documents.empty() && shown.showMyDoc)
        place(L';', texts.documents, Place::Documents, "documents");
    if (!texts.network.empty() && shown.showNet && !HasNetworkPlugin())
        place(L',', texts.network, Place::Network, "network");
    AppendPluginDriveItems(items);
    if (!texts.otherPanel.empty() && shown.showAnother)
    {
        QtDriveBarSpec::Item other;
        const int holder = DriveBarHolderIndex(spec_.driveMenu, mainClient_->PanelFolder(1 - panel), NativePathFlavor());
        if (holder >= 0)
        {
            const QtDriveBarSpec::Item& v = spec_.driveMenu[static_cast<size_t>(holder)];
            other.driveType = v.driveType;
            other.holdsWindows = v.holdsWindows;
            other.text = v.text;
        }
        else
            other.stock = "documents";
        other.menuText = L".\t" + texts.otherPanel;
        other.name = texts.otherPanel;
        other.place = Place::OtherPanel;
        items.push_back(std::move(other));
    }
    bool first = true;
    for (const QtDropDownSpec::HotPath& hotPath : spec_.dropDowns.hotPaths)
    {
        if (!hotPath.visible || hotPath.name.empty() || hotPath.path.empty())
            continue;
        if (first)
            separator();
        first = false;
        QtDriveBarSpec::Item item;
        std::wstring name;
        for (wchar_t c : hotPath.name)
        {
            name.push_back(c);
            if (c == L'&')
                name.push_back(c);
        }
        item.menuText = (hotPath.index < 10 ? std::to_wstring(hotPath.index == 9 ? 0 : hotPath.index + 1) : std::wstring()) +
                        L"\t" + name;
        item.name = hotPath.name;
        item.stock = "favorites";
        item.place = Place::HotPath;
        item.hotPath = hotPath.index;
        items.push_back(std::move(item));
    }
    if (!items.empty() && items.back().separator)
        items.pop_back();
    return items;
}

void QtMainFrame::ApplyChangeDrive(const ConfigChangeDriveValues& values)
{
    if (values == spec_.changeDrive)
        return;
    spec_.changeDrive = values;
    RefreshDriveBars();
}

void QtMainFrame::RefreshDriveBars()
{
    if (!spec_.client.liveListing || spec_.driveVolumes.empty())
        return;
    spec_.driveMenu = DriveItemsShown(spec_.driveVolumes, spec_.changeDrive, NativePathFlavor());
    spec_.driveBar.items = DriveBarItemsShown(spec_.driveMenu, spec_.changeDrive, spec_.driveBarDocuments);
    AppendPluginDriveItems(spec_.driveBar.items);
    spec_.driveBar2.items = spec_.driveBar.items;
    for (QtDriveBar** bar : {&driveBar_, &driveBar2_})
        if (*bar != nullptr)
        {
            QWidget* widget = *bar;
            DestroyBar(widget);
            *bar = nullptr;
        }
    ApplyBars();
}

std::function<void()> QtMainFrame::DriveItemMenu(int panel, const QtDriveBarSpec::Item& item, bool fromBar, const QPoint& global)
{
    using Place = QtDriveBarSpec::Item::Place;
    const QPointer<QtMainClient> client(mainClient_);
    if (client == nullptr || item.separator || panel < 0 || panel > 1)
        return {};
    if (!item.root.empty())
    {
        if (NativePathFlavor() != PathFlavor::Windows)
            return {};
        return [client, root = item.root, global] {
            if (client != nullptr)
                client->DriveShellMenu(root, global);
        };
    }
    if (item.place != Place::PluginFs && item.place != Place::PluginCommand)
        return {};
    return [client, panel, open = item.pluginFs, plugin = item.plugin, owner = item.pluginOwner, fromBar, global] {
        if (client != nullptr)
            client->PluginDriveItemMenu(panel, open, plugin, owner, fromBar, global);
    };
}

void QtMainFrame::ChooseDriveItem(int panel, const QtDriveBarSpec::Item& item, bool fromBar)
{
    using Place = QtDriveBarSpec::Item::Place;
    if (mainClient_ == nullptr || panel < 0 || panel > 1)
        return;
    if (!item.root.empty())
        mainClient_->ChooseVolume(panel, item.root);
    else if (item.place == Place::Documents)
        mainClient_->GoToDocuments(panel);
    else if (item.place == Place::Network)
        mainClient_->GoToNetwork(panel);
    else if (item.place == Place::OtherPanel)
        mainClient_->GoToOtherPanelPath(panel);
    else if (item.place == Place::HotPath)
        GoToHotPath(item.hotPath, panel);
    else if (item.place == Place::PluginFs)
        mainClient_->ChoosePluginFsRow(panel, item.pluginFs);
    else if (item.place == Place::PluginCommand)
        mainClient_->RunPluginDriveItem(panel, item.plugin, item.pluginOwner, fromBar);
}

QWidget* QtMainFrame::Client() const
{
    return centralWidget();
}

QtTopRebar* QtMainFrame::TopRebar() const
{
    return topRebar_;
}

QtMainClient* QtMainFrame::MainClient() const
{
    return mainClient_;
}

QtMenuBar* QtMainFrame::MenuBar() const
{
    return menuBar_;
}

bool QtMainFrame::event(QEvent* event)
{
    if (event->type() == QEvent::KeyPress && mainClient_ != nullptr)
    {
        auto* key = static_cast<QKeyEvent*>(event);
        const Qt::KeyboardModifiers held = key->modifiers() & (Qt::ControlModifier | Qt::AltModifier);
        if ((key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) && held == Qt::NoModifier)
        {
            mainClient_->ChangePanel();
            return true;
        }
    }
    return QMainWindow::event(event);
}

void QtMainFrame::inputMethodEvent(QInputMethodEvent* event)
{
    if (mainClient_ != nullptr && !event->commitString().isEmpty())
        mainClient_->PanelText(event->commitString().toStdWString());
    event->accept();
}

void QtMainFrame::DefineHotPath(int index)
{
    if (!spec_.client.liveListing || index < 0)
        return;
    std::wstring folder = mainClient_->TreeActionFolder();
    mainClient_->CancelPanelsUI();
    if (folder.empty())
        folder = mainClient_->PanelFolder(mainClient_->ActivePanel());
    if (!AssignHotPath(index, folder))
        return;
    QtPanel* owner = mainClient_->ActivePanel() == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
    owner->DirectoryLine()->FlashText();
}

bool QtMainFrame::AssignHotPath(int index, const std::wstring& folder)
{
    if (index < 0 || index >= HotPathsCount || folder.empty())
        return false;
    if (spec_.hotPathAutoConfig)
    {
        const std::wstring assigned = folder;
        QTimer::singleShot(0, this, [this, index, assigned] { OpenConfiguration(1, index, assigned); });
        return false;
    }
    if (!hotPaths_.Define(index, folder))
        return false;
    hotPathsDefined_ = true;
    UpdateHotPaths();
    return true;
}

void QtMainFrame::GoToHotPath(int index, int panel)
{
    const HotPathState::Entry* entry = hotPaths_.Get(index);
    if (entry != nullptr && entry->Assigned())
        mainClient_->ChangeDir(panel, entry->path);
}

void QtMainFrame::UpdateHotPaths()
{
    spec_.dropDowns.hotPaths.clear();
    std::vector<QtIconTextBarSpec::Item> buttons;
    for (int index = 0; index < HotPathsCount; index++)
    {
        const auto& entry = *hotPaths_.Get(index);
        if (entry.Assigned())
            spec_.dropDowns.hotPaths.push_back({index, entry.name, entry.path});
        if (!entry.name.empty())
        {
            QtIconTextBarSpec::Item item;
            item.id = CM_ACTIVEHOTPATH_MIN + index;
            item.name = entry.name;
            item.command = HotPathState::LiteralExpression(entry.path);
            item.stock = "favorites";
            buttons.push_back(std::move(item));
        }
    }
    if (hotPathsBar_ != nullptr)
        hotPathsBar_->SetItems(buttons);
}

std::vector<QtMenuPopupRow> QtMainFrame::WorkingDirectoryRows(unsigned firstId, int limit) const
{
    std::vector<QtMenuPopupRow> rows;
    for (const auto& path : mainClient_->WorkingDirectories(limit))
    {
        QtMenuPopupRow row;
        for (wchar_t c : path)
        {
            row.text.push_back(c);
            if (c == L'&')
                row.text.push_back(c);
        }
        row.id = firstId++;
        rows.push_back(std::move(row));
    }
    return rows;
}

void QtMainFrame::OpenWorkingDirectories(int panel)
{
    mainClient_->CancelPanelsUI();
    auto rows = WorkingDirectoryRows(1, -1);
    if (rows.empty())
    {
        QtMenuPopupRow empty;
        empty.text = spec_.userMenuBar.emptyText;
        empty.unavailable = true;
        rows.push_back(empty);
    }
    else
        AssignHotKeys(rows);
    auto* owner = panel == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
    const QRect anchor = owner->DirectoryLine()->HistoryAnchor();
    menuBar_->OpenDropDown(rows, anchor, std::wstring(), {}, false, -1,
                           [this, panel](unsigned id) { mainClient_->GoToWorkingDirectory(panel, static_cast<int>(id) - 1); },
                           anchor.width());
}

void QtMainFrame::OpenHotPaths()
{
    mainClient_->CancelPanelsUI();
    QtIconTextBarSpec::Item favourite;
    favourite.stock = "favorites";
    const auto rows = HotPathRows(spec_.dropDowns, QtIconTextBarItemIcon(favourite));
    QtPanel* owner = mainClient_->ActivePanel() == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
    const QRect anchor(owner->mapToGlobal(QPoint(0, 0)), QSize(1, owner->DirectoryLine()->height()));
    menuBar_->OpenDropDown(rows, anchor, spec_.topToolBar.tooltips[static_cast<size_t>(TBBE_HOTPATHS)]);
}

void QtMainFrame::PrepareUserMenu()
{
    ++choiceRevision_;
    QtIconTextBarSpec& spec = spec_.userMenuBar;
    if (spec.userMenu.empty() && !spec.userMenuItems.empty())
    {
        userMenuContext_ = mainClient_ != nullptr ? mainClient_->UserMenuContext() : Sally::UserMenuConditions::Context{};
        userMenuShown_ = UserMenuItemsShown(spec.userMenuItems, userMenuContext_);
        userMenuOnBar_ = UserMenuBarItems(spec.userMenuItems, userMenuContext_);
        spec.userMenu = UserMenuTree(spec.userMenuItems, UserMenuRows(spec.userMenuItems, &userMenuShown_));
        userMenuFromItems_ = spec.items.empty();
        if (userMenuFromItems_)
            BuildUserMenuBarItems();
    }
    else
    {
        unsigned next = 0;
        NumberUserMenu(spec.userMenu, next);
        size_t top = 0;
        for (QtIconTextBarSpec::Item& button : spec.items)
        {
            if (button.separator)
                continue;
            while (top < spec.userMenu.size() &&
                   (spec.userMenu[top].separator || UserMenuButtonText(spec.userMenu[top].text) != button.name))
                top++;
            if (top < spec.userMenu.size())
                button.id = spec.userMenu[top++].id;
        }
    }
    if (mainClient_ != nullptr)
        mainClient_->SetUserMenu(spec.userMenuItems);
}

void QtMainFrame::BuildUserMenuBarItems()
{
    QtIconTextBarSpec& spec = spec_.userMenuBar;
    spec.items.clear();
    for (const UserMenuBarButton& button : UserMenuBarButtons(spec.userMenuItems, userMenuOnBar_))
    {
        QtIconTextBarSpec::Item item;
        if (button.separator)
            item.separator = true;
        else
            item = UserMenuItemOf(spec.userMenuItems, button.index);
        if (button.dropDown)
            item.children = UserMenuTree(spec.userMenuItems, button.rows);
        spec.items.push_back(std::move(item));
    }
}

namespace
{
bool UserMenuOffDisk(const Sally::UserMenuConditions::Context& context)
{
    return context.Panel == Sally::UserMenuConditions::PanelKind::Archive ||
           context.Panel == Sally::UserMenuConditions::PanelKind::PluginFS;
}
}

void QtMainFrame::RefreshUserMenu()
{
    if (!userMenuFromItems_ || mainClient_ == nullptr)
        return;
    const Sally::UserMenuConditions::Context context = mainClient_->UserMenuContext();
    if (userMenuBar_ != nullptr)
        userMenuBar_->SetUnavailable(UserMenuOffDisk(context));
    if (context == userMenuContext_)
        return;
    userMenuContext_ = context;
    QtIconTextBarSpec& spec = spec_.userMenuBar;
    std::vector<bool> shown = UserMenuItemsShown(spec.userMenuItems, context);
    if (shown != userMenuShown_)
    {
        userMenuShown_ = std::move(shown);
        spec.userMenu = UserMenuTree(spec.userMenuItems, UserMenuRows(spec.userMenuItems, &userMenuShown_));
    }
    std::vector<size_t> onBar = UserMenuBarItems(spec.userMenuItems, context);
    if (onBar != userMenuOnBar_)
    {
        userMenuOnBar_ = std::move(onBar);
        BuildUserMenuBarItems();
        if (userMenuBar_ != nullptr)
            userMenuBar_->SetItems(spec.items);
    }
}

void QtMainFrame::ApplyMenuPopups()
{
    std::vector<std::vector<QtMenuPopupRow>> popups = spec_.menuBar.popups;
    for (std::vector<QtMenuPopupRow>& popup : popups)
        for (QtMenuPopupRow& row : popup)
            if (row.id == CML_COMMANDS_USERMENU)
                row.children = UserMenuPopupRows();
    menuBar_->SetPopups(popups, popupColors_, popupImages_, popupArrow_, spec_.menuBar.executeAction);
}

std::vector<QtMenuPopupRow> QtMainFrame::UserMenuPopupRows(bool customize) const
{
    if (!customize)
    {
        const std::vector<UserMenuItemValue>& items = spec_.userMenuBar.userMenuItems;
        return UserMenuRows(userMenuFromItems_ ? UserMenuTree(items, UserMenuRows(items)) : spec_.userMenuBar.userMenu,
                            spec_.userMenuBar.emptyText);
    }
    std::vector<QtMenuPopupRow> rows = UserMenuRows(spec_.userMenuBar.userMenu, spec_.userMenuBar.emptyText);
    ApplyMenuShortcuts(rows);
    QtMenuPopupRow separator;
    separator.separator = true;
    rows.push_back(separator);
    auto& item = rows.emplace_back();
    item.text = spec_.dropDowns.customize;
    item.id = CM_CUSTOMIZE_USERMENU;
    return rows;
}

void QtMainFrame::OpenUserMenu()
{
    if (mainClient_ == nullptr || menuBar_ == nullptr)
        return;
    if (const PaneEnablerFacts facts = mainClient_->EnablerFacts(); facts.archive || facts.pluginFs)
        return;
    mainClient_->CancelPanelsUI();
    QtPanel* panel = mainClient_->ActivePanel() == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
    if (panel == nullptr || panel->ItemsBox() == nullptr)
        return;
    const QPoint at = panel->ItemsBox()->ContextMenuPoint();
    RefreshUserMenu();
    menuBar_->OpenDropDown(UserMenuPopupRows(), QRect(at, QSize(0, 0)), std::wstring());
}

void QtMainFrame::OpenFileHistory()
{
    if (mainClient_ == nullptr || !mainClient_->FileHistoryHasItem())
        return;
    mainClient_->CancelPanelsUI();
    std::vector<QtMenuPopupRow> rows = mainClient_->FileHistoryRows();
    if (rows.empty())
        return;
    AssignHotKeys(rows);
    const QRect r = frameGeometry();
    const QPoint center(r.left() + r.width() / 2, r.top() + r.height() / 2);
    menuBar_->OpenCentered(rows, center, true, [this](unsigned id) { mainClient_->FileHistoryExecute(static_cast<int>(id)); });
}

void QtMainFrame::keyPressEvent(QKeyEvent* event)
{
    if (AcceleratorKey(event))
    {
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

bool QtMainFrame::AcceleratorKey(QKeyEvent* event)
{
    std::uint32_t virtualKey = 0;
#ifdef Q_OS_WIN
    virtualKey = event->nativeVirtualKey() & 0xFFu;
#endif
    if (virtualKey == 0)
    {
        const int key = event->key();
        if (key >= Qt::Key_A && key <= Qt::Key_Z)
            virtualKey = static_cast<std::uint32_t>('A' + (key - Qt::Key_A));
        else if (key >= Qt::Key_0 && key <= Qt::Key_9)
            virtualKey = static_cast<std::uint32_t>('0' + (key - Qt::Key_0));
        else if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
            virtualKey = static_cast<std::uint32_t>(0x70 + (key - Qt::Key_F1));
    }
    if (spec_.client.liveListing && virtualKey != 0 && (!mainClient_ ||
        (!mainClient_->TreeActive() && !mainClient_->LinkedListingUnavailable(mainClient_->LeftPanelActive() ? 0 : 1))))
    {
        const Qt::KeyboardModifiers m = event->modifiers();
        const std::uint32_t mods = (m & Qt::ShiftModifier ? 1u : 0u) | (m & Qt::ControlModifier ? 2u : 0u) |
                                   (m & Qt::AltModifier ? 4u : 0u);
        if (PluginHotKey(virtualKey | (mods << 8)))
            return true;
    }
    if (event->modifiers() == Qt::AltModifier && (event->key() == Qt::Key_F1 || event->key() == Qt::Key_F2) &&
        mainClient_ != nullptr)
    {
        if (OpenDriveMenu(event->key() == Qt::Key_F1))
            return true;
    }
    if (event->key() == Qt::Key_F1 && event->modifiers() == Qt::ShiftModifier)
        return HelpCommand(CM_HELP_CONTEXT);
    if (event->key() == Qt::Key_F1 && event->modifiers() == Qt::NoModifier)
        return HelpCommand(CM_HELP_CONTENTS);
    return mainClient_ != nullptr && mainClient_->PanelKey(event);
}

QtMainFrameRect QtMainFrame::NormalWindowRect() const
{
    if (closedAt_ && !isVisible())
        return *closedAt_;
    const QRect frameRect = frameGeometry(), clientRect = geometry();
    QRect normal = isMaximized() || isMinimized() ? normalGeometry() : clientRect;
    normal.adjust(frameRect.left() - clientRect.left(), frameRect.top() - clientRect.top(), frameRect.right() - clientRect.right(),
                  frameRect.bottom() - clientRect.bottom());
    int left = normal.left(), top = normal.top(), right = normal.left() + normal.width(), bottom = normal.top() + normal.height();
    if (internalWinId() != 0)
        QtPlatformNormalWindowRect(static_cast<std::uintptr_t>(internalWinId()), left, top, right, bottom);
    return {left, top, right, bottom};
}

void QtMainFrame::closeEvent(QCloseEvent* event)
{
    if (!closeTraced_)
    {
        trace_.Add("frame.close.requested");
        closeTraced_ = true;
    }
    if (mainClient_ != nullptr && mainClient_->ConfirmOnClose() && !closeConfirmed_ && spec_.client.catalog != nullptr)
    {
        event->ignore();
        if (closeAsking_)
            return;
        closeAsking_ = true;
        const CLanguageCatalog& catalog = *spec_.client.catalog;
        auto text = [&catalog](std::uint32_t id) {
            const std::wstring* s = catalog.FindStringPointer(id);
            return s != nullptr ? *s : std::wstring();
        };
        QtSallyMessageBoxSpec box;
        box.title = text(IDS_QUESTION);
        box.text = text(IDS_CANCLOSESALAMANDER);
        box.type = SallyBoxYesNo;
        box.icon = QtSystemIcon::Question;
        box.escapeEnabled = true;
        box.checkText = text(IDS_DONTSHOWAGAINCS);
        box.hint = true;
        box.checked = false;
        QtSallyMessageBox::Start(catalog, box, QtControls(), this,
                                 [this](int answer, bool checked) {
                                     closeAsking_ = false;
                                     if (mainClient_ != nullptr)
                                         mainClient_->SetConfirmOnClose(!checked);
                                     if (answer != SallyBoxIdYes)
                                         return;
                                     closeConfirmed_ = true;
                                     QTimer::singleShot(0, this, [this] { close(); });
                                 },
                                 [this](const QPoint& at, const std::wstring& hint) { toolTip_->ShowHint(this, hint, at.x(), at.y()); });
        return;
    }
    if (mainClient_ != nullptr && !mainClient_->ConfirmClose([this] { close(); }))
    {
        event->ignore();
        return;
    }
    if (mainClient_ && spec_.client.liveListing)
        mainClient_->FreezeClosingTabs(true);
    if (spec_.client.liveListing && !UnloadPluginsForClose())
    {
        if (mainClient_)
            mainClient_->FreezeClosingTabs(false);
        event->ignore();
        return;
    }
    closedAt_.reset();
    closedAt_ = NormalWindowRect();
    event->accept();
    trace_.Add("frame.close.accepted");
    for (QWidget* top : QApplication::topLevelWidgets())
        if ((top->objectName() == QStringLiteral("findWindow") || top->objectName() == QStringLiteral("updateWindow")) &&
            top->isVisible())
            top->close();
    if (!isVisible())
        QTimer::singleShot(0, qApp, [] { QCoreApplication::quit(); });
}

void QtMainFrame::CreateTopToolBar()
{
    auto* topBar = topBar_ = new QtMainToolBar(spec_.topToolBar, barColors_, images_, topRebar_);
    topBar->SetToolTip(toolTip_);
    topBar->SetShortcutHint([this](unsigned command){return ChangedShortcut(command);});
    topBar->setObjectName("topToolBar");
    topBar->SetDropDown([this, topBar](int tbbe, const QRect& button) {
        std::vector<QtMenuPopupRow> rows;
        if (tbbe == TBBE_HOTPATHSDROP)
        {
            QtIconTextBarSpec::Item favourite;
            favourite.stock = "favorites";
            rows = HotPathRows(spec_.dropDowns, QtIconTextBarItemIcon(favourite));
        }
        else if (tbbe == TBBE_USER_MENU_DROP)
        {
            RefreshUserMenu();
            rows = UserMenuPopupRows();
        }
        else if (tbbe == TBBE_NEW && spec_.client.liveListing)
            rows = mainClient_->NewMenuRows();
        else if (tbbe == TBBE_OPEN_FOLDER)
        {
            rows = menuBar_->SubmenuRows(CML_COMMANDS_FOLDERS);
        }
        else if (tbbe == TBBE_VIEW_MODE && spec_.client.liveListing)
        {
            const int panel = mainClient_->ActivePanel();
            const QtPanelItemsBox* box = (panel == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel())->ItemsBox();
            const unsigned first = panel == 0 ? CM_LEFTMODE_1 : CM_RIGHTMODE_1;
            for (QtMenuPopupRow row : ViewModeRows(mainClient_->Views(), first, false))
            {
                row.checked = static_cast<int>(row.id - first) == box->ViewTemplate();
                rows.push_back(row);
            }
        }
        else if ((tbbe == TBBE_BACK || tbbe == TBBE_FORWARD) && spec_.client.liveListing)
        {
            const bool forward = tbbe == TBBE_FORWARD;
            const int panel = mainClient_->ActivePanel();
            unsigned id = forward ? 1 : 2;
            for (const std::wstring& path : mainClient_->HistoryList(panel, forward))
            {
                QtMenuPopupRow row;
                row.text = path;
                row.id = id++;
                rows.push_back(row);
            }
            const std::wstring& tooltip = spec_.topToolBar.tooltips[static_cast<size_t>(tbbe)];
            menuBar_->OpenDropDown(rows, button, tooltip, [topBar] { topBar->SetPressed(-1); }, false, -1,
                                   [this, panel, forward](unsigned chosen) {
                                       mainClient_->HistoryGo(panel, forward, static_cast<int>(chosen));
                                   });
            return;
        }
        else
        {
            topBar->SetPressed(-1);
            return;
        }
        const std::wstring& tooltip = spec_.topToolBar.tooltips[static_cast<size_t>(tbbe)];
        menuBar_->OpenDropDown(rows, button, tooltip, [topBar] { topBar->SetPressed(-1); });
    });
    if (spec_.client.liveListing)
    {
        topBar->SetCommand([this](int tbbe) {
            if (tbbe == TBBE_BACK || tbbe == TBBE_FORWARD)
                mainClient_->HistoryGo(mainClient_->ActivePanel(), tbbe == TBBE_FORWARD, tbbe == TBBE_FORWARD ? 1 : 2);
            else if (tbbe == TBBE_QUICK_RENAME)
                mainClient_->QuickRename();
            else if (tbbe == TBBE_CMD)
                mainClient_->CommandShell(CM_DOSSHELL);
            else if (tbbe == TBBE_FILTER)
                mainClient_->ChangeFilter(mainClient_->ActivePanel());
            else
            {
                static const std::pair<int, unsigned> commands[] = {
                    {TBBE_OPEN_ACTIVE, CM_OPENACTUALFOLDER},     {TBBE_CHANGEDIR, CM_ACTIVE_CHANGEDIR},
                    {TBBE_FILEHISTORY, CM_FILEHISTORY},          {TBBE_FOCUSSHORTCUT, CM_AFOCUSSHORTCUT},
                    {TBBE_OPEN_IN_OTHER, CM_OPEN_IN_OTHER_PANEL}, {TBBE_OPEN_IN_OTHER_ACT, CM_OPEN_IN_OTHER_PANEL_ACT},
                    {TBBE_REFRESH, CM_ACTIVEREFRESH},            {TBBE_DIRHISTORY, CM_DIRHISTORY},
                    {TBBE_USER_MENU, CM_USERMENU}};
                bool posted = false;
                for (const auto& [button, command] : commands)
                    if (button == tbbe)
                    {
                        QtPostMenuCommand(command);
                        posted = true;
                    }
                if (!posted && ToolBarButtonRecordOf(tbbe).active.Exists())
                    QtPostMenuCommand(ToolBarButtonRecordOf(tbbe).active.id);
            }
        });
        mainClient_->SetHistoryChanged([this] {
            if (topBar_ == nullptr)
                return;
            const int panel = mainClient_->ActivePanel();
            topBar_->SetItemEnabled(TBBE_BACK, mainClient_->HasBackward(panel));
            topBar_->SetItemEnabled(TBBE_FORWARD, mainClient_->HasForward(panel));
        });
        if (finalized_)
            mainClient_->HistoryChanged();
    }
    new QtRightClick(topBar, [this](const QPoint&, const QPoint& global) { return BarsMenu(MainBarsMenuOwner::TopToolBar, global); });
    topBar->SetCustomize([this] { CustomizeToolBar(MainToolBarKind::Top, false); });
}

void QtMainFrame::CreatePluginsBar()
{
    auto* pluginBar = pluginBar_ = new QtPluginsBar(spec_.pluginBar, barColors_, topRebar_);
    pluginBar->SetToolTip(toolTip_);
    pluginBar->setObjectName("pluginBar");
    pluginBar->SetDropDown([this, pluginBar](const QtPluginBarSpec::Item& item, const QRect& button) {
        if (spec_.client.liveListing && PluginBarDropDown(item, button))
            return;
        for (const std::vector<QtMenuPopupRow>& popup : spec_.menuBar.popups)
            for (const QtMenuPopupRow& row : popup)
                if (row.submenu && !row.children.empty() && AccessibleLabelText(row.text) == item.name)
                {
                    menuBar_->OpenDropDown(row.children, button, std::wstring(),
                                           [pluginBar] { pluginBar->SetPressed(-1); });
                    return;
                }
        pluginBar->SetPressed(-1);
    });
    new QtRightClick(pluginBar, [this](const QPoint&, const QPoint& global) { return BarsMenu(MainBarsMenuOwner::PluginsBar, global); });
}

void QtMainFrame::CreateUserMenuBar()
{
    QtIconTextBarSpec spec = spec_.userMenuBar;
    spec.labels = bars_.userMenuLabels;
    auto* userMenuBar = userMenuBar_ = new QtIconTextBar(spec, barColors_, envFont_, topRebar_);
    userMenuBar->SetToolTip(toolTip_);
    userMenuBar->setObjectName("userMenuBar");
    if (userMenuFromItems_ && mainClient_ != nullptr)
        userMenuBar->SetUnavailable(UserMenuOffDisk(mainClient_->UserMenuContext()));
    userMenuBar->SetCommand([](unsigned id) {
        if (id >= CM_USERMENU_MIN && id <= CM_USERMENU_MAX)
            QtPostMenuCommand(id);
    });
    const std::wstring empty = spec_.userMenuBar.emptyText;
    userMenuBar->SetDropDown([this, empty, userMenuBar](const QtIconTextBarSpec::Item& item, const QRect& button) {
        menuBar_->OpenDropDown(UserMenuRows(item.children, empty), button, item.text.empty() ? item.name : item.text,
                               [userMenuBar] { userMenuBar->SetPressed(-1); });
    });
    new QtRightClick(userMenuBar, [this](const QPoint&, const QPoint& global) { return BarsMenu(MainBarsMenuOwner::UserMenuBar, global); });
}

void QtMainFrame::CreateHotPathsBar()
{
    for (auto& item : spec_.hotPathsBar.items)
        for (const auto& entry : spec_.dropDowns.hotPaths)
            if (item.name == entry.name && item.command == entry.path)
                item.id = CM_ACTIVEHOTPATH_MIN + entry.index;
    auto* hotPathsBar = hotPathsBar_ = new QtIconTextBar(spec_.hotPathsBar, barColors_, envFont_, topRebar_);
    hotPathsBar->SetCommand([this](unsigned id) {
        if (id >= CM_ACTIVEHOTPATH_MIN && id < CM_ACTIVEHOTPATH_MIN + HotPathsCount)
            GoToHotPath(static_cast<int>(id - CM_ACTIVEHOTPATH_MIN), mainClient_->ActivePanel());
    });
    hotPathsBar->SetToolTip(toolTip_);
    hotPathsBar->setObjectName("hotPathsBar");
    if (spec_.hotPathsStored || hotPathsDefined_)
        UpdateHotPaths();
    new QtRightClick(hotPathsBar, [this](const QPoint&, const QPoint& global) { return BarsMenu(MainBarsMenuOwner::HotPathsBar, global); });
}

void QtMainFrame::CreateDriveBar()
{
    auto* driveBar = driveBar_ = new QtDriveBar(spec_.driveBar, barColors_, envFont_, topRebar_);
    driveBar->SetToolTip(toolTip_);
    driveBar->setObjectName("driveBar");
    if (spec_.client.liveListing)
        driveBar->SetChosen([this](int index) {
            if (mainClient_ == nullptr || index < 0 || index >= static_cast<int>(spec_.driveBar.items.size()))
                return;
            ChooseDriveItem(driveBar2_ != nullptr ? 0 : mainClient_->ActivePanel(),
                            spec_.driveBar.items[static_cast<size_t>(index)], true);
        });
    new QtRightClick(driveBar, [this, driveBar](const QPoint& local, const QPoint& global) {
        const int index = driveBar->ItemAt(local);
        if (index < 0)
            return BarsMenu(MainBarsMenuOwner::Rebar, global);
        if (!spec_.client.liveListing || mainClient_ == nullptr || index >= static_cast<int>(spec_.driveBar.items.size()))
            return false;
        if (auto open = DriveItemMenu(driveBar2_ != nullptr ? 0 : mainClient_->ActivePanel(), spec_.driveBar.items[static_cast<size_t>(index)], true, global))
            QTimer::singleShot(0, this, std::move(open));
        return true;
    });
}

void QtMainFrame::CreateDriveBar2()
{
    auto* driveBar2 = driveBar2_ = new QtDriveBar(spec_.driveBar2, barColors_, envFont_, topRebar_);
    driveBar2->SetToolTip(toolTip_);
    driveBar2->setObjectName("driveBar2");
    if (spec_.client.liveListing)
        driveBar2->SetChosen([this](int index) {
            if (mainClient_ != nullptr && index >= 0 && index < static_cast<int>(spec_.driveBar2.items.size()))
                ChooseDriveItem(1, spec_.driveBar2.items[static_cast<size_t>(index)], true);
        });
    new QtRightClick(driveBar2, [this, driveBar2](const QPoint& local, const QPoint& global) {
        const int index = driveBar2->ItemAt(local);
        if (index < 0)
            return BarsMenu(MainBarsMenuOwner::Rebar, global);
        if (!spec_.client.liveListing || index >= static_cast<int>(spec_.driveBar2.items.size()))
            return false;
        if (auto open = DriveItemMenu(1, spec_.driveBar2.items[static_cast<size_t>(index)], true, global))
            QTimer::singleShot(0, this, std::move(open));
        return true;
    });
}

void QtMainFrame::CreateMiddleToolBar()
{
    QtMainClient* client = mainClient_;
    auto* middleBar = middleBar_ = new QtMainToolBar(spec_.middleToolBar, barColors_, images_, client);
    middleBar->setObjectName("middleToolBar");
    middleBar->SetToolTip(toolTip_);
    middleBar->SetShortcutHint([this](unsigned command){return ChangedShortcut(command);});
    middleBar->SetCommand([client](int tbbe) {
        if (tbbe == TBBE_QUICK_RENAME)
            client->QuickRename();
        else if (tbbe == TBBE_FILTER)
            client->ChangeFilter(client->ActivePanel());
        else if (ToolBarButtonRecordOf(tbbe).active.Exists())
            QtPostMenuCommand(ToolBarButtonRecordOf(tbbe).active.id);
    });
    middleBar->SetCustomize([this] { CustomizeToolBar(MainToolBarKind::Middle, false); });
    new QtRightClick(middleBar, [this](const QPoint&, const QPoint& global) { return BarsMenu(MainBarsMenuOwner::MiddleToolBar, global); });
    client->SetMiddleToolBar(middleBar, middleBar->NeededWidth());
}

QWidget* QtMainFrame::BandWidget(MainBand band) const
{
    switch (band)
    {
    case MainBand::Menu:
        return menuBar_;
    case MainBand::TopToolBar:
        return topBar_;
    case MainBand::PluginsBar:
        return pluginBar_;
    case MainBand::UserMenuBar:
        return userMenuBar_;
    case MainBand::HotPathsBar:
        return hotPathsBar_;
    case MainBand::DriveBar:
        return driveBar_;
    case MainBand::DriveBar2:
        return driveBar2_;
    }
    return nullptr;
}

int QtMainFrame::BandHeight(MainBand band) const
{
    switch (band)
    {
    case MainBand::Menu:
        return menuBar_->NeededHeight();
    case MainBand::TopToolBar:
        return topBar_->NeededHeight();
    case MainBand::PluginsBar:
        return pluginBar_->NeededHeight();
    case MainBand::UserMenuBar:
        return userMenuBar_->NeededHeight();
    case MainBand::HotPathsBar:
        return hotPathsBar_->NeededHeight();
    case MainBand::DriveBar:
        return driveBar_->NeededHeight();
    case MainBand::DriveBar2:
        return driveBar2_->NeededHeight();
    }
    return 0;
}

void QtMainFrame::DestroyBar(QWidget*& bar)
{
    if (bar == nullptr)
        return;
    if (toolTip_ != nullptr)
        toolTip_->SetCurrent(nullptr, 0, {});
    bar->hide();
    bar->setObjectName(QString());
    bar->deleteLater();
    bar = nullptr;
}

void QtMainFrame::ApplyBars(bool staleDriveHeader)
{
    std::vector<QWidget*> made;
    auto keep = [this, &made](MainBand band, auto*& bar, void (QtMainFrame::*make)()) {
        const bool shown = MainBandInserted(bars_, band);
        if (shown && bar == nullptr)
        {
            (this->*make)();
            made.push_back(bar);
        }
        else if (!shown && bar != nullptr)
        {
            QWidget* widget = bar;
            DestroyBar(widget);
            bar = nullptr;
        }
    };
    if (userMenuBar_ != nullptr && userMenuBarLabels_ != bars_.userMenuLabels)
    {
        QWidget* widget = userMenuBar_;
        DestroyBar(widget);
        userMenuBar_ = nullptr;
    }
    keep(MainBand::TopToolBar, topBar_, &QtMainFrame::CreateTopToolBar);
    keep(MainBand::PluginsBar, pluginBar_, &QtMainFrame::CreatePluginsBar);
    keep(MainBand::UserMenuBar, userMenuBar_, &QtMainFrame::CreateUserMenuBar);
    userMenuBarLabels_ = bars_.userMenuLabels;
    keep(MainBand::HotPathsBar, hotPathsBar_, &QtMainFrame::CreateHotPathsBar);
    keep(MainBand::DriveBar, driveBar_, &QtMainFrame::CreateDriveBar);
    keep(MainBand::DriveBar2, driveBar2_, &QtMainFrame::CreateDriveBar2);
    std::vector<QtTopRebar::BandSpec> bands;
    for (MainBand band : bars_.bands)
    {
        QtTopRebar::BandSpec spec;
        spec.child = BandWidget(band);
        if (spec.child == nullptr)
            continue;
        spec.height = BandHeight(band);
        spec.lineBreak = MainBandBreaks(bars_, band);
        const MainBandPlace* place = MainBandPlaceOf(bars_, band);
        spec.cx = place != nullptr ? place->width : 0;
        spec.gripper = MainBandHasGripper(bars_, band);
        spec.header = band == MainBand::DriveBar2 ? 0 : 2;
        if (band == MainBand::DriveBar && bars_.driveBar2 && spec.gripper && QtPlatformWindowsRebar())
        {
            spec.gripper = false;
            spec.header = 0;
        }
        if (band == MainBand::DriveBar && staleDriveHeader)
            spec.insertedHeader = 0;
        bands.push_back(spec);
    }
    topRebar_->SetBands(bands);
    for (QWidget* bar : made)
        bar->show();
    if (bars_.middleToolBar && middleBar_ == nullptr)
    {
        CreateMiddleToolBar();
        middleBar_->show();
    }
    else if (!bars_.middleToolBar && middleBar_ != nullptr)
    {
        mainClient_->SetMiddleToolBar(nullptr, 0);
        QWidget* widget = middleBar_;
        DestroyBar(widget);
        middleBar_ = nullptr;
    }
    const bool hadBottomBar = mainClient_->BottomToolBar() != nullptr;
    mainClient_->SetBottomToolBarVisible(bars_.bottomToolBar);
    if (!hadBottomBar && mainClient_->BottomToolBar() != nullptr)
        mainClient_->BottomToolBar()->SetToolTip(toolTip_);
    mainClient_->SetCommandLinePermanent(bars_.commandLine, focusCommandLine_);
    mainClient_->SetTopRebarHeight(topRebar_->NeededHeight());
    if (!made.empty() && finalized_)
        UpdateDriveBars();
}

bool QtMainFrame::BarsCommand(unsigned id)
{
    if (!MainBarsToggle(bars_, id))
        return false;
    mainClient_->CancelPanelsUI();
    bool inserted = false;
    switch (id)
    {
    case CM_TOGGLETOPTOOLBAR:
        inserted = bars_.topToolBar;
        break;
    case CM_TOGGLEPLUGINSBAR:
        inserted = bars_.pluginsBar;
        break;
    case CM_TOGGLEUSERMENUTOOLBAR:
        inserted = bars_.userMenuBar;
        break;
    case CM_TOGGLEHOTPATHSBAR:
        inserted = bars_.hotPathsBar;
        break;
    case CM_TOGGLEDRIVEBAR:
    case CM_TOGGLEDRIVEBAR2:
        inserted = bars_.driveBar;
        break;
    case CM_TOGGLE_GRIPS:
        inserted = true;
        break;
    default:
        break;
    }
    const bool staleDriveHeader = !bars_.gripsVisible && bars_.driveBar && !bars_.driveBar2 &&
                                  (id == CM_TOGGLE_GRIPS || ((id == CM_TOGGLEDRIVEBAR || id == CM_TOGGLEDRIVEBAR2) && inserted));
    focusCommandLine_ = id == CM_TOGGLEEDITLINE;
    ApplyBars(staleDriveHeader);
    focusCommandLine_ = false;
    if (inserted && dark_)
    {
        topRebar_->ApplyDarkBandStyle();
        mainClient_->SetTopRebarHeight(topRebar_->NeededHeight());
    }
    PublishBars();
    return true;
}

bool QtMainFrame::BarsMenu(MainBarsMenuOwner owner, const QPoint& global)
{
    if (menuBar_ == nullptr || mainClient_ == nullptr)
        return false;
    mainClient_->CancelPanelsUI();
    std::vector<QtMenuPopupRow> rows;
    for (const MainBarsMenuRow& r : MainBarsContextMenuRows(bars_, owner))
    {
        QtMenuPopupRow row;
        row.separator = r.separator;
        if (!r.separator)
        {
            const std::wstring* text = spec_.client.catalog != nullptr ? spec_.client.catalog->FindStringPointer(r.textId) : nullptr;
            row.text = text != nullptr ? *text : std::wstring();
            row.id = r.command;
            row.checked = r.checked;
        }
        rows.push_back(row);
    }
    menuBar_->OpenDropDown(rows, QRect(global, QSize(0, 0)), std::wstring(), nullptr, false, -1, [](unsigned id) {
        QtPostMenuCommand(id);
    });
    return true;
}

void QtMainFrame::RefreshBarEnablers()
{
    if (mainClient_ == nullptr)
        return;
    RefreshBindingHints();
    if (menuBar_ == nullptr || (!menuBar_->InMenuLoop() && !menuBar_->OpenedPopup()))
        RefreshUserMenu();
    const PaneEnablerFacts facts = mainClient_->EnablerFacts();
    auto state = [facts](int tbbe) -> std::optional<bool> {
        const MainMenuEnabler e = ToolBarButtonRecordOf(tbbe).active.enabler;
        return e == MainMenuEnabler::None ? std::optional<bool>() : PaneEnablerState(e, facts);
    };
    for (QtMainToolBar* bar : {topBar_, middleBar_})
        if (bar != nullptr)
        {
            for (int tbbe = 0; tbbe < TBBE_TERMINATOR; tbbe++)
                if (const std::optional<bool> on = state(tbbe))
                    bar->SetItemEnabled(tbbe, *on);
        }
    for (int side = 0; side < 2; side++)
    {
        QtPanel* panel = side == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
        if (panel == nullptr)
            continue;
        QtDriveButton* bar = panel->DirectoryLine()->DriveButton();
        const struct
        {
            int tbbe;
            unsigned left, right;
        } own[] = {{TBBE_PARENT_DIR, CM_LPARENTDIR, CM_RPARENTDIR}, {TBBE_ROOT_DIR, CM_LROOTDIR, CM_RROOTDIR},
                   {TBBE_BACK, CM_LBACK, CM_RBACK}, {TBBE_FORWARD, CM_LFORWARD, CM_RFORWARD}};
        for (const auto& e : own)
            bar->SetItemEnabled(e.tbbe, mainClient_->NavigationCommandEnabled(side == 0 ? e.left : e.right, true));
    }
    if (QtBottomToolBar* bottom = mainClient_->BottomToolBar())
    {
        bottom->SetEnabled(state);
        bottom->RefreshEnabled();
    }
}

void QtMainFrame::RefreshBarChecks()
{
    if (mainClient_ == nullptr || mainClient_->LeftPanel() == nullptr || mainClient_->RightPanel() == nullptr)
        return;
    auto checks = [this](int panel, auto&& check) {
        const QtPanelItemsBox* box = (panel == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel())->ItemsBox();
        const CSortType sort = box->Sort().type;
        check(TBBE_SORT_NAME, sort == stName);
        check(TBBE_SORT_EXT, sort == stExtension);
        check(TBBE_SORT_DATE, sort == stTime);
        check(TBBE_SORT_SIZE, sort == stSize);
        check(TBBE_SMART_COLUMN_MODE, box->SmartModeChecked());
    };
    for (QtMainToolBar* bar : {topBar_, middleBar_})
        if (bar != nullptr)
            checks(mainClient_->ActivePanel(), [bar](int tbbe, bool on) { bar->SetItemChecked(tbbe, on); });
    for (int side = 0; side < 2; side++)
    {
        QtDriveButton* bar = (side == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel())->DirectoryLine()->DriveButton();
        checks(side, [bar](int tbbe, bool on) { bar->SetItemChecked(tbbe, on); });
    }
}

void QtMainFrame::ApplyShiftForHotPaths(bool on)
{
    for (QShortcut* key : shiftHotPathKeys_)
        key->setEnabled(on);
}

void QtMainFrame::CheckShowRows(std::vector<QtMenuPopupRow>& rows) const
{
    for (QtMenuPopupRow& row : rows)
        for (QtMenuPopupRow& child : row.children)
            if (row.id == CML_OPTIONS_VISIBLE)
            {
                if (const std::optional<bool> checked = MainBarsChecked(bars_, child.id))
                    child.checked = *checked;
            }
            else if ((row.id == CML_LEFT_VISIBLE || row.id == CML_RIGHT_VISIBLE) && mainClient_ != nullptr)
            {
                const int panel = row.id == CML_LEFT_VISIBLE ? 0 : 1;
                if (const std::optional<PanelLineRowState> state =
                        PanelLinesRowState(mainClient_->PanelLinesOf(panel), mainClient_->PanelDetailed(panel), child.id))
                {
                    child.checked = state->checked;
                    child.unavailable = !state->enabled;
                }
            }
}

void QtMainFrame::PublishBars()
{
    QStringList bands;
    for (MainBand band : bars_.bands)
    {
        const QWidget* widget = BandWidget(band);
        bands << (widget != nullptr ? widget->objectName() : QString());
    }
    setProperty("bands", bands.join(','));
    setProperty("gripsVisible", bars_.gripsVisible);
    setProperty("userMenuLabels", bars_.userMenuLabels);
}

void QtMainFrame::SetupPanelToolBars()
{
    if (mainClient_ == nullptr)
        return;
    for (int side = 0; side < 2; side++)
    {
        QtPanel* panel = side == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel();
        if (panel == nullptr)
            continue;
        const MainToolBarKind kind = side == 0 ? MainToolBarKind::Left : MainToolBarKind::Right;
        QtDriveButton* bar = panel->DirectoryLine()->DriveButton();
        bar->SetToolBar(kind, images_, spec_.topToolBar.tooltips);
        bar->SetButtons(side == 0 ? spec_.leftToolBar : spec_.rightToolBar);
        panel->DirectoryLine()->ToolBarChanged();
        bar->SetCommand([](int, unsigned id) { QtPostMenuCommand(id); });
        bar->SetCustomize([this, kind] { CustomizeToolBar(kind, false); });
        bar->SetItemDropDown([this, bar, side](int tbbe, const QRect& button) {
            if ((tbbe != TBBE_BACK && tbbe != TBBE_FORWARD) || !spec_.client.liveListing || menuBar_ == nullptr)
            {
                bar->SetItemPressed(-1);
                return;
            }
            const bool forward = tbbe == TBBE_FORWARD;
            std::vector<QtMenuPopupRow> rows;
            unsigned id = forward ? 1 : 2;
            for (const std::wstring& path : mainClient_->HistoryList(side, forward))
            {
                QtMenuPopupRow row;
                row.text = path;
                row.id = id++;
                rows.push_back(row);
            }
            const std::wstring& tooltip = spec_.topToolBar.tooltips[static_cast<size_t>(tbbe)];
            menuBar_->OpenDropDown(rows, button, tooltip, [bar] { bar->SetItemPressed(-1); }, false, -1,
                                   [this, side, forward](unsigned chosen) {
                                       mainClient_->HistoryGo(side, forward, static_cast<int>(chosen));
                                   });
        });
    }
}

void QtMainFrame::ToggleAlwaysOnTop()
{
    if (spec_.alwaysOnTop || !spec_.confirmAlwaysOnTop || spec_.client.catalog == nullptr)
    {
        SetAlwaysOnTop(!spec_.alwaysOnTop);
        return;
    }
    const CLanguageCatalog& catalog = *spec_.client.catalog;
    auto text = [&catalog](std::uint32_t id) {
        const std::wstring* s = catalog.FindStringPointer(id);
        return s != nullptr ? *s : std::wstring();
    };
    QtSallyMessageBoxSpec box;
    box.title = text(IDS_INFOTITLE);
    box.text = text(IDS_WANTALWAYSONTOP);
    box.type = SallyBoxOkCancel;
    box.icon = QtSystemIcon::Question;
    box.checkText = text(IDS_DONTSHOWAGAINAT);
    box.hint = true;
    box.checked = false;
    QtSallyMessageBox::Start(catalog, box, QtControls(), this,
                             [this](int answer, bool checked) {
                                 spec_.confirmAlwaysOnTop = !checked;
                                 if (answer == SallyBoxIdOk)
                                     SetAlwaysOnTop(true);
                             },
                             [this](const QPoint& at, const std::wstring& hint) { toolTip_->ShowHint(this, hint, at.x(), at.y()); });
}

void QtMainFrame::OpenConfiguration(int mode, int hotPath, const std::wstring& assigned)
{
    if (mainClient_ == nullptr || spec_.client.catalog == nullptr || configurationOpen_)
        return;
    configurationOpen_ = true;
    QtConfigurationValues values;
    values.general = mainClient_->ConfigGeneral();
    values.panels = mainClient_->ConfigPanels();
    values.tabs = mainClient_->TabPreferences();
    values.showTabs = mainClient_->ShowTabs();
    values.shellDefault = mainClient_->CommandShellDefault();
    values.shellShortcuts = mainClient_->ShellShortcuts();
    values.canPersist = static_cast<bool>(saveConfiguration_);
    values.profiles = spec_.profiles;
    values.history = mainClient_->ConfigHistory();
    values.mainWindow = spec_.mainWindow;
    values.changeDrive = spec_.changeDrive;
    values.networkPlugin = HasNetworkPlugin();
    if (!spec_.client.liveListing)
    {
        if (const std::wstring* network = spec_.client.catalog->FindStringPointer(IDS_NETWORKDRIVE))
            for (const QtDriveBarSpec::Item& item : spec_.driveBar.items)
                values.networkPlugin |= !item.png.empty() && item.name == *network;
    }
    values.recycle = mainClient_->ConfigRecycle();
    values.drives = mainClient_->ConfigDrives();
    values.language = spec_.language;
    if (!QtPlatformDocuments(values.documents))
        values.documents.clear();
    values.confirmations = mainClient_->ConfigConfirmations();
    values.confirmations.alwaysOnTop = spec_.confirmAlwaysOnTop;
    values.appearance = spec_.appearance;
    values.dialogFont=spec_.dialogFont;
    values.mainWindowIconIndex = spec_.mainWindowIconIndex;
    values.systemPanelFont.face = envFont_.face;
    values.systemPanelFont.height = -qRound(envFont_.pixelSize * devicePixelRatioF());
    values.systemPanelFont.weight = envFont_.weight;
    values.systemPanelFont.italic = envFont_.italic ? 1 : 0;
    values.appearance.thumbnailSize = mainClient_->LeftPanel()->ItemsBox()->ThumbnailSize();
    values.colors = spec_.colors;
    for (int i = 0; i < HotPathsCount; i++)
    {
        const HotPathState::Entry& entry = *hotPaths_.Get(i);
        ConfigHotPathSlot& slot = values.hotPaths.items[static_cast<size_t>(i)];
        slot.name = entry.name;
        slot.path = !entry.expression.empty() ? entry.expression
                    : entry.path.empty()      ? std::wstring()
                                              : HotPathState::LiteralExpression(entry.path);
        slot.visible = entry.visible;
    }
    values.hotPaths.autoConfig = spec_.hotPathAutoConfig;
    values.userMenu = spec_.userMenuBar.userMenuItems;
    if (mode == 1 && hotPath >= 0)
    {
        values.hotPathEdit = hotPath;
        values.hotPathAssigned.name = assigned;
        values.hotPathAssigned.path = HotPathState::LiteralExpression(assigned);
    }
    const ConfigHotPathsValues before = values.hotPaths;
    values.views = mainClient_->Views();
    values.viewSelected = mode == 4 ? hotPath
                                    : (mainClient_->ActivePanel() == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel())
                                          ->ItemsBox()
                                          ->ViewTemplate();
    values.viewer = QtViewerConfiguration();
    values.associations = QtViewerAssociations();
    values.anotherPanelForPack = mainClient_->Archivers().anotherPanelForPack;
    values.anotherPanelForUnpack = mainClient_->Archivers().anotherPanelForUnpack;
    values.subdirByArchive = mainClient_->Archivers().subdirByArchive;
    values.executables = mainClient_->Archivers().executables;
    ArchiveAssociationsToConfiguration(values);
    values.lastPage = spec_.configuration.lastPage;
    values.height = spec_.configuration.height;
    values.viewersExpanded = spec_.configuration.viewersExpanded;
    values.packersExpanded = spec_.configuration.packersExpanded;
    mainClient_->CancelPanelsUI();
    auto* dialog = new QtConfigurationDialog(*spec_.client.catalog, values, mode, QtControls(), this);
    dialog->editShortcuts = [this, dialog]
    {
        std::vector<commands::Chord> reserved;
        const auto& draft = dialog->ShellDraft();
        for (size_t slot = 1; slot < draft.size(); ++slot)
            if (draft[slot].kind != ShellTargetKind::Unassigned)
                for (const bool extended : {false, true})
                    reserved.push_back(commands::DecodeLegacyPluginHotKey(Sally::ShellProfiles::ShortcutHotKey(slot - 1, extended)));
        OpenKeyboardEditor(dialog, {}, std::move(reserved));
    };
    dialog->previewIdentity = [this](const Sally::Artwork::IdentityStyle& style, QWidget* owner) { OpenAbout(style, owner); };
    dialog->changeMasterPassword = [this](const std::string& password) {
        auto* host = mainClient_->PluginHost();
        const auto notify = [host](int event) { return host == nullptr || host->PasswordManagerEvent(event); };
        auto* session = QtCredentials();
        if (session != nullptr && saveConfiguration_)
            return session->SetMaster(password, {notify, saveConfiguration_});
        auto& state = QtPasswordManager();
        const bool used = state.IsUsingMasterPassword();
        if (!state.SetMaster(password, [] {
                static std::random_device device;
                return static_cast<std::uint8_t>(device() & 0xFF);
            }))
            return RegistryResult::Error(ERROR_INVALID_DATA);
        using security::CredentialSession;
        return notify(password.empty() ? CredentialSession::Removed : used ? CredentialSession::Changed : CredentialSession::Created)
                   ? RegistryResult::Ok()
                   : RegistryResult::Error(ERROR_WRITE_FAULT);
    };
    dialog->shellConflicts = [this](size_t slot)
    { return ShellShortcutConflicts(slot); };
    dialog->SetShowHint([this](const QPoint& at, const std::wstring& text) { toolTip_->ShowHint(this, text, at.x(), at.y()); });
    dialog->SetOpenMenu([this](const std::vector<std::pair<unsigned, std::wstring>>& rows, const QRect& button,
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
            menu, QRect(button.right() + 1, button.top(), 0, 0), std::wstring(),
            [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); }, false, -1, deliver);
    });
    dialog->SetOpenRows([this](const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen) {
        auto delivered = std::make_shared<bool>(false);
        auto deliver = [delivered, chosen](unsigned id) {
            if (*delivered)
                return;
            *delivered = true;
            chosen(id);
        };
        menuBar_->OpenDropDown(
            rows, QRect(button.right() + 1, button.top(), 0, 0), std::wstring(),
            [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); }, false, -1, deliver);
    });
    dialog->SetOpenCheckMenu([this](const std::vector<QtConfigurationDialog::CheckRow>& rows, const QRect& button,
                                    std::function<void(unsigned)> chosen) {
        std::vector<QtMenuPopupRow> menu;
        for (const QtConfigurationDialog::CheckRow& r : rows)
        {
            QtMenuPopupRow row;
            row.separator = r.id == 0;
            row.id = r.id;
            row.text = r.text;
            row.checked = r.checked;
            row.unavailable = !r.enabled;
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
            menu, QRect(button.right() + 1, button.top(), 0, 0), std::wstring(),
            [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); }, false, -1, deliver);
    });
    dialog->SetChooseFont([dialog](const sally::viewer::ViewerFont& current,bool fixedPitch, std::function<void(const sally::viewer::ViewerFont&)> chosen) {
        QFont initial(QString::fromStdWString(current.face));
        const int dpi=fixedPitch?96:qRound(96*dialog->devicePixelRatioF());
        initial.setPointSize(configuration::FontPoints(current.height,dpi));
        initial.setWeight(static_cast<QFont::Weight>(std::clamp(current.weight,1,1000)));
        initial.setItalic(current.italic!=0);
        bool ok = false;
        const QFont picked = QFontDialog::getFont(&ok, initial, dialog, QString(), fixedPitch?QFontDialog::MonospacedFonts:QFontDialog::FontDialogOptions{});
        if (!ok)
            return;
        sally::viewer::ViewerFont font = current;
        font.face = picked.family().left(31).toStdWString();
        font.height = picked.pixelSize() > 0 ? -qRound(picked.pixelSize()*dpi/96.0) : -qRound(picked.pointSizeF()*dpi/72.0);
        font.weight = static_cast<int>(picked.weight());
        font.italic = picked.italic() ? 1 : 0;
        chosen(font);
    });
    dialog->SetChooseColor([dialog](SalRgb current, DWORD* custom, std::function<void(SalRgb)> chosen) {
        if (QtChooseColor(dialog, current, custom))
            chosen(current);
    });
    dialog->SetBrowseFolder([this, dialog](const std::wstring& start, std::uint32_t titleId, std::uint32_t textId,
                                           std::function<void(const std::wstring&)> chosen) {
        if (mainClient_ != nullptr)
            mainClient_->PickFolder(dialog, start, std::move(chosen), titleId, textId);
    });
    dialog->SetBrowseFile([this, dialog](const std::wstring& start, std::function<void(const std::wstring&)> chosen) {
        if (mainClient_ != nullptr)
            mainClient_->PickFile(dialog, start, std::move(chosen));
    });
    dialog->SetBrowseIcon([this](QWidget* owner, const std::wstring& start, std::function<void(const std::wstring&)> chosen) {
        if (mainClient_ != nullptr)
            mainClient_->PickFile(owner, start, std::move(chosen));
    });
    dialog->SetClearHistory([this](std::function<void()> done) {
        if (mainClient_ != nullptr)
            mainClient_->ClearHistory(std::move(done));
        else if (done)
            done();
    });
    const int initialTheme=spec_.appearance.themeMode;
    const auto initialColors=spec_.colors;
    const auto initialLook=spec_.appearance;
    dialog->saveDraft=saveConfiguration_;
    dialog->applyDraft=[this, appliedHotPaths=before](const QtConfigurationValues& out) mutable {
        spec_.configuration = {out.lastPage, out.height, out.viewersExpanded, out.packersExpanded};
        if (!mainClient_) return false;
        PluginEvent(1, 0);
        mainClient_->ApplyConfigGeneral(out.general);
        QtViewerConfiguration() = out.viewer;
        QtViewerAssociations() = out.associations;
        ++choiceRevision_;
        ArchiveAssociationsFromConfiguration(out);
        {
            QtMainClientSpec::Archivers arch = mainClient_->Archivers();
            arch.anotherPanelForPack = out.anotherPanelForPack;
            arch.anotherPanelForUnpack = out.anotherPanelForUnpack;
            arch.subdirByArchive = out.subdirByArchive;
            arch.executables = out.executables;
            mainClient_->ApplyArchivers(arch);
        }
        ApplyChangeDrive(out.changeDrive);
        mainClient_->ApplyViews(out.views, out.viewsDirty, out.viewOrder);
        spec_.hotPathAutoConfig = out.hotPaths.autoConfig;
        bool hotPathsChanged = false;
        for (int i = 0; i < HotPathsCount; i++)
        {
            const ConfigHotPathSlot& slot = out.hotPaths.items[static_cast<size_t>(i)];
            if (slot == appliedHotPaths.items[static_cast<size_t>(i)])
                continue;
            HotPathState::Entry entry;
            entry.name = slot.name;
            entry.visible = slot.visible;
            std::wstring folder;
            if (!slot.path.empty() && ExpandHotPathExpression(slot.path, folder))
                entry.path = folder;
            if (slot.path != HotPathState::LiteralExpression(entry.path))
                entry.expression = slot.path;
            hotPaths_.Set(i, entry);
            hotPathsChanged = true;
        }
        if (hotPathsChanged)
        {
            hotPathsDefined_ = true;
            UpdateHotPaths();
        }
        appliedHotPaths=out.hotPaths;
        mainClient_->ApplyConfigHistory(out.history);
        if (out.userMenuChanged)
        {
            spec_.userMenuBar.userMenuItems = out.userMenu;
            spec_.userMenuBar.userMenu.clear();
            spec_.userMenuBar.items.clear();
            userMenuEdited_ = true;
            PrepareUserMenu();
            ApplyMenuPopups();
            if (userMenuBar_ != nullptr)
            {
                QWidget* widget = userMenuBar_;
                DestroyBar(widget);
                userMenuBar_ = nullptr;
                ApplyBars();
            }
        }
        const bool hadIcon = spec_.mainWindow.statusArea;
        spec_.mainWindow = out.mainWindow;
        if (out.mainWindow.statusArea && !hadIcon)
            AddTrayIcon();
        else if (!out.mainWindow.statusArea && hadIcon && trayIcon_ != nullptr)
        {
            delete trayIcon_;
            trayIcon_ = nullptr;
            setProperty("trayIcon", false);
        }
        UpdateTitle();
        mainClient_->ApplyConfigRecycle(out.recycle);
        mainClient_->ApplyConfigDrives(out.drives);
        spec_.language = out.language;
        mainClient_->ApplyConfigConfirmations(out.confirmations);
        spec_.confirmAlwaysOnTop = out.confirmations.alwaysOnTop;
        mainClient_->ApplyConfigPanels(out.panels);
        mainClient_->ApplyTabPreferences(out.tabs);
        mainClient_->SetShowTabs(out.showTabs);
        mainClient_->ApplyCommandShells(out.shellDefault, out.shellShortcuts);
        if (menuBar_ != nullptr)
            menuBar_->SetAltCharactersSkipped(out.panels.quickSearchEnterAlt);
        ApplyShiftForHotPaths(out.panels.shiftForHotPaths);
        if ((out.appearance.customOverlays != spec_.appearance.customOverlays || out.appearance.disabledOverlays != spec_.appearance.disabledOverlays) &&
            spec_.client.catalog != nullptr)
        {
            const std::wstring* title = spec_.client.catalog->FindStringPointer(IDS_INFOTITLE);
            const std::wstring* text = spec_.client.catalog->FindStringPointer(IDS_ICONOVRLS_CHANGE);
            if (title != nullptr && text != nullptr)
                QtMessageBox::Start(*title, *text, QtSystemIcon::Asterisk, QtControls(), this);
        }
        spec_.appearance = out.appearance;
        spec_.dialogFont=out.dialogFont;
        if (out.mainWindowIconIndex != spec_.mainWindowIconIndex)
        {
            spec_.mainWindowIconIndex = out.mainWindowIconIndex;
            ForceMainWindowIconIndex(-1);
        }
        spec_.colors = out.colors;
        for (QtPanel* panel : {mainClient_->LeftPanel(), mainClient_->RightPanel()})
            panel->ItemsBox()->SetHighlightRules(spec_.colors.rules, spec_.theme == QtMainFrameTheme::Dark);
        mainClient_->ApplySingleClick(out.appearance.singleClick);
        mainClient_->ApplyInfoLineContent(out.appearance.infoLineContent);
        for(auto* panel:{mainClient_->LeftPanel(),mainClient_->RightPanel()})
            panel->ItemsBox()->SetThumbnailSize(out.appearance.thumbnailSize);
        return true;
    };
    dialog->Open([this,dialog,initialTheme,initialColors,initialLook](int) {
        const auto& out=dialog->Values();
        spec_.configuration = {out.lastPage, out.height, out.viewersExpanded, out.packersExpanded};
        dialog->deleteLater();
        configurationOpen_=false;
        colorsChangedPending_=spec_.colors.scheme!=initialColors.scheme || spec_.colors.user!=initialColors.user ||
                              !sally::colors::SameRules(spec_.colors.rules,initialColors.rules) ||
                              !(spec_.appearance.panelFont == initialLook.panelFont) ||
                              spec_.appearance.iconTincture != initialLook.iconTincture ||
                              spec_.appearance.panelCaption != initialLook.panelCaption || spec_.appearance.panelZoom != initialLook.panelZoom;
        if ((spec_.appearance.themeMode != initialTheme || colorsChangedPending_) && themeModeChanged_)
        {
            const int mode = spec_.appearance.themeMode;
            QTimer::singleShot(0, this, [this, mode] {
                if (themeModeChanged_)
                    themeModeChanged_(mode);
            });
        }
    });
}

void QtMainFrame::UpdateTitle()
{
    const ConfigMainWindowValues& w = spec_.mainWindow;
    std::wstring path;
    if (mainClient_ != nullptr && w.titleBarShowPath)
    {
        if (!mainClient_->PluginTitlePath(w.titleBarMode, path))
        {
            path = mainClient_->ActivePanelPath();
            constexpr PathFlavor flavor = NativePathFlavor();
            const size_t root = PathRootLength(flavor, path);
            const wchar_t separator = PathSeparator(flavor);
            if (w.titleBarMode == 0)
                path = sally::unicode::MakeDirectoryPathTitle(path, root, separator);
            else if (w.titleBarMode == 1)
                path = sally::unicode::MakeCompositePathTitle(path, root, separator);
        }
    }
    const std::wstring prefix = sally::unicode::MainWindowTitlePrefix(spec_.useTitlePrefixForced, spec_.titlePrefixForced,
                                                                      w.useTitleBarPrefix, w.titleBarPrefix);
    const std::wstring title = sally::unicode::MakeMainWindowTitle(true, prefix,
                                                                  w.titleBarShowPath, path, spec_.title) +
                               SupporterTitleSuffix();
    if (windowTitle().toStdWString() != title)
        setWindowTitle(QString::fromStdWString(title));
    if (trayIcon_ != nullptr)
        trayIcon_->setToolTip(QString::fromStdWString(title));
}

void QtMainFrame::AddTrayIcon()
{
    trayIcon_ = new QSystemTrayIcon(windowIcon(), this);
    trayIcon_->setObjectName(QStringLiteral("trayIcon"));
    trayIcon_->setToolTip(QStringLiteral("Sally"));
    QObject::connect(trayIcon_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Context && menuBar_ != nullptr && spec_.client.catalog != nullptr)
        {
            QtMenuPopupRow exit;
            exit.id = CM_EXIT;
            if (const std::wstring* text = spec_.client.catalog->FindStringPointer(IDS_CONTEXTMENU_EXIT))
                exit.text = *text;
            if (isVisible())
                activateWindow();
            menuBar_->OpenDropDown({exit}, QRect(QCursor::pos(), QSize(0, 0)), std::wstring(), nullptr, false, -1,
                                   [this](unsigned id) {
                                       if (id == CM_EXIT)
                                           QTimer::singleShot(0, this, [this] { close(); });
                                   }, 0, true);
            return;
        }
        if (reason != QSystemTrayIcon::Trigger && reason != QSystemTrayIcon::DoubleClick)
            return;
        const TrayIconClick click = reason == QSystemTrayIcon::Trigger ? TrayIconClick::LeftDown : TrayIconClick::LeftDouble;
        switch (TrayIconClicked(click, isVisible(), isActiveWindow()))
        {
        case TrayIconAction::Show:
            trayRestorePending_ = true;
            setWindowState(windowState() & ~Qt::WindowMinimized);
            show();
            QTimer::singleShot(0, this, [this] {
                raise();
                activateWindow();
                ReclaimStaleActivation();
                if (mainClient_ != nullptr)
                    mainClient_->FocusPanel(mainClient_->LeftPanelActive());
            });
            break;
        case TrayIconAction::Foreground:
            raise();
            activateWindow();
            break;
        case TrayIconAction::Hide:
            showMinimized();
            hide();
            break;
        case TrayIconAction::None: break;
        }
    });
    trayIcon_->show();
    setProperty("trayIcon", true);
}

void QtMainFrame::ReclaimStaleActivation()
{
    if (isVisible() && !isActiveWindow() && windowHandle() != nullptr &&
        QGuiApplication::focusWindow() == windowHandle())
    {
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        QApplication::setActiveWindow(this);
        QT_WARNING_POP
        if (isActiveWindow() && !isMinimized())
            trayRestorePending_ = false;
    }
}

void QtMainFrame::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && event->spontaneous() && isMinimized() && trayRestorePending_)
        QTimer::singleShot(0, this, [this] {
            if (trayRestorePending_ && isMinimized())
            {
                setWindowState(windowState() & ~Qt::WindowMinimized);
                show();
                raise();
                activateWindow();
                if (mainClient_ != nullptr)
                    mainClient_->FocusPanel(mainClient_->LeftPanelActive());
            }
        });
    if (event->spontaneous() && !isMinimized() &&
        (event->type() == QEvent::WindowStateChange ||
         (event->type() == QEvent::ActivationChange && isActiveWindow())))
        trayRestorePending_ = false;
    if (event->type() == QEvent::WindowStateChange && !event->spontaneous() && isMinimized())
        trayRestorePending_ = false;
    if (event->type() == QEvent::WindowStateChange && isMinimized() && !trayRestorePending_ && trayIcon_ != nullptr &&
        TrayMinimizeHides(spec_.mainWindow.statusArea, QSystemTrayIcon::isSystemTrayAvailable()))
        QTimer::singleShot(0, this, [this] {
            if (isMinimized() && !trayRestorePending_)
                hide();
        });
}

void QtMainFrame::SetAlwaysOnTop(bool on)
{
    spec_.alwaysOnTop = on;
    if (QWindow* handle = windowHandle())
        handle->setFlag(Qt::WindowStaysOnTopHint, on);
    else
        setWindowFlag(Qt::WindowStaysOnTopHint, on);
    setProperty("alwaysOnTop", on);
}

SalToolBarConfigValues QtMainFrame::ToolBars() const
{
    SalToolBarConfigValues values;
    values.top = spec_.topToolBar.buttons;
    values.middle = spec_.middleToolBar.buttons;
    values.left = spec_.leftToolBar;
    values.right = spec_.rightToolBar;
    return values;
}

void QtMainFrame::SetToolBarCustomizing(MainToolBarKind kind, bool customizing)
{
    switch (kind)
    {
    case MainToolBarKind::Top:
        if (topBar_ != nullptr)
            topBar_->SetCustomizing(customizing);
        break;
    case MainToolBarKind::Middle:
        if (middleBar_ != nullptr)
            middleBar_->SetCustomizing(customizing);
        break;
    case MainToolBarKind::Left:
    case MainToolBarKind::Right:
        if (mainClient_ != nullptr)
        {
            QtPanel* panel = kind == MainToolBarKind::Left ? mainClient_->LeftPanel() : mainClient_->RightPanel();
            panel->DirectoryLine()->DriveButton()->SetCustomizing(customizing);
        }
        break;
    }
}

void QtMainFrame::ToolBarEdited(MainToolBarKind kind, const std::wstring& buttons)
{
    switch (kind)
    {
    case MainToolBarKind::Top:
        spec_.topToolBar.buttons = buttons;
        if (topBar_ != nullptr)
            topBar_->SetButtons(buttons);
        break;
    case MainToolBarKind::Middle:
        spec_.middleToolBar.buttons = buttons;
        if (middleBar_ != nullptr)
            middleBar_->SetButtons(buttons);
        break;
    case MainToolBarKind::Left:
    case MainToolBarKind::Right:
    {
        (kind == MainToolBarKind::Left ? spec_.leftToolBar : spec_.rightToolBar) = buttons;
        QtPanel* panel = kind == MainToolBarKind::Left ? mainClient_->LeftPanel() : mainClient_->RightPanel();
        panel->DirectoryLine()->DriveButton()->SetButtons(buttons);
        panel->DirectoryLine()->ToolBarChanged();
        break;
    }
    }
    SetToolBarCustomizing(kind, true);
}

void QtMainFrame::CustomizeToolBar(MainToolBarKind kind, bool show)
{
    if (customizeDialog_ != nullptr || mainClient_ == nullptr || spec_.client.catalog == nullptr ||
        QtCustomizeToolbarDialog::Template(*spec_.client.catalog) == nullptr)
        return;
    mainClient_->CancelPanelsUI();
    if (show)
    {
        if (kind == MainToolBarKind::Top && !bars_.topToolBar)
            BarsCommand(CM_TOGGLETOPTOOLBAR);
        if (kind == MainToolBarKind::Middle && !bars_.middleToolBar)
            BarsCommand(CM_TOGGLEMIDDLETOOLBAR);
        if (kind == MainToolBarKind::Left && !mainClient_->PanelLinesOf(0).directoryLine)
            mainClient_->PanelLinesCommand(CM_LEFTDIRLINE);
        if (kind == MainToolBarKind::Right && !mainClient_->PanelLinesOf(1).directoryLine)
            mainClient_->PanelLinesCommand(CM_RIGHTDIRLINE);
    }
    QtCustomizeToolbarContext context;
    context.kind = kind;
    context.toolBar = MainToolBarLoad(kind, ToolBars().Of(kind));
    context.images = images_;
    context.tooltips = spec_.topToolBar.tooltips;
    if (kind == MainToolBarKind::Left || kind == MainToolBarKind::Right)
    {
        const int panel = kind == MainToolBarKind::Left ? 0 : 1;
        context.driveIcon = [this, panel](const QColor& background) { return mainClient_->DriveIconOn(panel, background); };
    }
    context.changed = [this, kind](const std::vector<MainToolBarItem>& items) { ToolBarEdited(kind, MainToolBarSave(items)); };
    SetToolBarCustomizing(kind, true);
    auto* dialog = new QtCustomizeToolbarDialog(*spec_.client.catalog, std::move(context), QtControls(), this);
    dialog->setObjectName(QStringLiteral("customizeToolbar"));
    customizeDialog_ = dialog;
    dialog->Open([this, dialog, kind](int) {
        dialog->deleteLater();
        customizeDialog_ = nullptr;
        SetToolBarCustomizing(kind, false);
        if (mainClient_ != nullptr && spec_.client.liveListing)
            mainClient_->HistoryChanged();
    });
}

QtMainFrame::PanelsState QtMainFrame::PanelsNow() const
{
    PanelsState state;
    if (mainClient_ == nullptr)
        return state;
    for (int panel = 0; panel < 2; panel++)
    {
        const QtPanelItemsBox* box = (panel == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel())->ItemsBox();
        const QtPaneModel& model = box->Model();
        if (box->Caret() >= 0 && box->Caret() < model.RowCount())
            state.caret[panel] = model.Row(box->Caret()).name;
        for (int i = 0; i < model.RowCount(); i++)
            if (box->Selected(i))
                state.selected[panel].push_back(model.Row(i).name);
    }
    return state;
}

void QtMainFrame::RestorePanels(const PanelsState& state)
{
    if (mainClient_ == nullptr)
        return;
    for (int panel = 0; panel < 2; panel++)
    {
        if (state.caret[panel].empty() && state.selected[panel].empty())
            continue;
        auto tries = std::make_shared<int>(0);
        auto* timer = new QTimer(this);
        timer->setInterval(30);
        connect(timer, &QTimer::timeout, this, [this, timer, tries, panel, caret = state.caret[panel], selected = state.selected[panel]] {
            QtPanelItemsBox* box = (panel == 0 ? mainClient_->LeftPanel() : mainClient_->RightPanel())->ItemsBox();
            const QtPaneModel& model = box->Model();
            int at = -1;
            for (int i = 0; i < model.RowCount(); i++)
                if (model.Row(i).name == caret)
                    at = i;
            if (at < 0 && (caret.empty() ? model.RowCount() == 0 : true) && ++*tries < 150)
                return;
            timer->stop();
            timer->deleteLater();
            if (at >= 0)
                box->FocusName(caret);
            box->ApplySelection([&selected](bool, const std::wstring& name, bool) {
                return std::find(selected.begin(), selected.end(), name) != selected.end();
            });
        });
        timer->start();
    }
}
}
