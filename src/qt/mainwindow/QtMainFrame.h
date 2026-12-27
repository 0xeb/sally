// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#if !defined(_WIN32)
#include "common/TaskRegistryPosix.h"
#endif
#include "../dialogs/QtTaskListSource.h"
#include "common/supporter/SupporterState.h"
#include "QtMainFrameSpec.h"
#include "common/ui/PaneEnablers.h"
#include "QtMainToolBar.h"
#include "QtMenuPopup.h"
#include "../platform/QtPlatformBootstrap.h"
#include "common/HotPathState.h"
#include "common/commands/KeyBindings.h"
#include "common/ImportedPluginsCheck.h"
#include "common/ToolBarConfigValues.h"
#include "common/ui/MainWindowBars.h"

#include <QMainWindow>
#include <QPointer>

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

class QShortcut;

class QCloseEvent;
class QSystemTrayIcon;

namespace sally::commands { class ActionDispatcher; struct BindingSettings; }
namespace sally::qt
{
class QtLifecycleTrace;
struct QtConfigurationValues;
class QtMainClient;
class QtDialogHost;
class QtMenuBar;
class QtTopRebar;

class QtHelpModeFilter;
class QtMainFrame final : public QMainWindow
{
public:
    QtMainFrame(QtMainFrameSpec spec, QtLifecycleTrace& trace);
    ~QtMainFrame() override;

    void ShowError(const std::wstring& title, const std::wstring& text);
    void RunStartupActions(const std::vector<bool>& editActions);

    bool FinalizeBeforeShow(QtPlatformBootstrap& bootstrap);
    bool Show(QtPlatformBootstrap& bootstrap);

    QWidget* Client() const;
    QtTopRebar* TopRebar() const;
    QtMenuBar* MenuBar() const;
    QtMainClient* MainClient() const;
    const HotPathState& HotPaths() const { return hotPaths_; }
    const MainBars& Bars() const { return bars_; }
    SalToolBarConfigValues ToolBars() const;
    void SetSaveConfiguration(std::function<RegistryResult()> save) { saveConfiguration_ = std::move(save); }
    void SetExportConfiguration(std::function<bool(const std::wstring& file, bool clearKey, bool& readFailed)> exported)
    {
        exportConfiguration_ = std::move(exported);
    }
    void SetAfterPluginsStarted(std::function<void(const sally::plugins::MissingPlugins& missing)> after)
    {
        afterPluginsStarted_ = std::move(after);
    }
    std::function<void(const sally::plugins::MissingPlugins& missing)> afterPluginsStarted_;
    void SetSupporterState(std::function<Sally::Supporter::Preferences()> state) { supporterState_ = std::move(state); }
    void SetUpdateFeedUrl(std::function<std::wstring()> url) { updateFeedUrl_ = std::move(url); }
    void ReportUpdateResult();
    void StartScheduledUpdateCheck(unsigned mode, std::function<std::uint64_t(const wchar_t*)> read,
                                   std::function<void(const wchar_t*, std::uint64_t)> write);
    void SetSupporterWrite(std::function<bool(const Sally::Supporter::Preferences&, unsigned)> write)
    {
        supporterWrite_ = std::move(write);
        UpdateTitle();
    }
    void ForceTitlePrefix(const std::wstring& prefix)
    {
        spec_.useTitlePrefixForced = true;
        spec_.titlePrefixForced = prefix;
        UpdateTitle();
    }
    void ForceMainWindowIconIndex(int index);
    int SkillLevel() const { return spec_.skillLevel; }
    const std::wstring& Language() const { return spec_.language; }
    const std::wstring& LanguageLoaded() const { return spec_.languageLoaded; }
    const std::vector<UserMenuItemValue>& UserMenuItems() const { return spec_.userMenuBar.userMenuItems; }
    bool UserMenuEdited() const { return userMenuEdited_; }
    bool AlwaysOnTop() const { return spec_.alwaysOnTop; }
    QtMainFrameRect NormalWindowRect() const;
    const QtConfigurationMemory& Configuration() const { return spec_.configuration; }
    const ConfigMainWindowValues& MainWindowSettings() const { return spec_.mainWindow; }
    const ConfigAppearanceValues& AppearanceSettings() const { return spec_.appearance; }
    const configuration::FontSetting& ConfigurationFont() const {return spec_.dialogFont;}
    int MainWindowIconIndex() const { return spec_.mainWindowIconIndex; }
    const sally::colors::ColorsValues& ColorsSettings() const { return spec_.colors; }
    bool ColorsChangedPending() const { return colorsChangedPending_; }
    struct PanelsState
    {
        std::wstring caret[2];
        std::vector<std::wstring> selected[2];
    };
    PanelsState PanelsNow() const;
    void RestorePanels(const PanelsState& state);
    void SetThemeModeChanged(std::function<void(int mode)> changed) { themeModeChanged_ = std::move(changed); }
    const ConfigChangeDriveValues& ChangeDriveSettings() const { return spec_.changeDrive; }
    bool HotPathAutoConfig() const { return spec_.hotPathAutoConfig; }
    void OpenConfiguration(int mode, int hotPath = -1, const std::wstring& assigned = std::wstring());
    void OpenCommandPalette();
    bool PanelKeyCommand(unsigned id);
    bool UnlistedCommandEnabled(unsigned id, bool& known) const;
    std::wstring MainActionLabel(const commands::Action& action, std::wstring label) const;
    bool replayingKey_ = false;
    bool HelpCommand(unsigned id);
    void AttachDialogActions(QtDialogHost& dialog, QtMenuBar* menu, const std::wstring& context, std::function<bool()> current);
    void OpenWindowPalette(QWidget* owner, const std::wstring& context, std::function<bool()> current,
                           std::function<bool(unsigned)> enabled, std::function<void(unsigned)> execute,
                           std::function<bool(const std::wstring&, bool)> saved = {});
    std::optional<unsigned> WindowShortcut(const std::wstring& context, const QKeyEvent& key, bool editing = false,
                                           std::wstring* saved = nullptr);
    void WindowShortcutHints(const std::wstring& context, std::vector<QtMenuPopupRow>& rows);
    std::wstring SavedFindHint(const std::wstring& id, const std::wstring& context);
    struct ConfiguredChoice
    {
        unsigned command;
        int index;
    };
    std::optional<ConfiguredChoice> FindChoice(const std::wstring& id);
    std::vector<QtMenuPopupRow> FindChoiceRows(unsigned command, std::vector<std::wstring>& ids);
    void SetBindingProfile(const commands::BindingSettings& settings, bool readable,
                           std::function<bool(const commands::BindingSettings&)> writer);
    const commands::BindingSettings& AppliedBindings() const;
    bool ConfirmAlwaysOnTop() const { return spec_.confirmAlwaysOnTop; }

protected:
    void closeEvent(QCloseEvent* event) override;
    bool OpenDriveMenu(bool left);
    std::function<void()> DriveItemMenu(int panel, const QtDriveBarSpec::Item& item, bool fromBar, const QPoint& global);
    void keyPressEvent(QKeyEvent* event) override;
    bool AcceleratorKey(QKeyEvent* event);
    void inputMethodEvent(QInputMethodEvent* event) override;
    bool event(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
#if defined(Q_OS_MACOS)
    std::optional<quint64> macTabPress_;
#endif
    std::shared_ptr<commands::ActionDispatcher> actions_;
    struct PluginCatalog;
    std::shared_ptr<PluginCatalog> pluginCatalog_;
    std::uint64_t presetRevision_ = 0;
    std::uint64_t choiceRevision_ = 0;
    bool EnsureActions();
    bool HasPluginMenuAction(const std::wstring& id) const;
    bool CommitBindings(const commands::BindingSettings& changes, bool save);
    void DispatchMainAction(const std::wstring& shortcutAction);
    bool ChoiceEnabled(unsigned command, const PaneEnablerFacts* facts = nullptr) const;
    uint16_t PluginKey(const std::wstring& owner, int command);
    bool EditPluginKeys(const std::wstring& owner, const std::vector<std::pair<int, uint16_t>>& changes, bool reset);
    void OpenKeyboardEditor(QWidget* owner, const std::wstring& action, std::vector<commands::Chord> reserved = {},
                            std::function<void()> closed = {});
    std::wstring ActionContext() const;
    std::wstring ShortcutText(const std::wstring& id, const std::wstring& context) const;
    void ApplyMenuShortcuts(std::vector<QtMenuPopupRow>& rows) const;
    std::optional<std::wstring> ChangedShortcut(unsigned command);
    void RefreshBindingHints();
    bool NamedActionOwnsKey(uint16_t hotKey) const;
    QPointer<QWidget> hintBar_, composingWidget_;
    uint64_t hintGeneration_ = 0;
    std::wstring hintContext_;
    std::shared_ptr<commands::BindingSettings> bindingSettings_;
    std::function<bool(const commands::BindingSettings&)> bindingWriter_;
    bool bindingsReadable_ = true;
    std::function<void(unsigned)> dispatchMenu_;
    std::vector<std::wstring> paletteRecents_;
    QtMainFrameSpec spec_;
    class QtToolTip* toolTip_ = nullptr;
    class QtToolTip* splitToolTip_ = nullptr;
    QtLifecycleTrace& trace_;
    QtTopRebar* topRebar_ = nullptr;
    QtMenuBar* menuBar_ = nullptr;
    QtMainClient* mainClient_ = nullptr;
    class QtDriveBar* driveBar_ = nullptr;
    class QtDriveBar* driveBar2_ = nullptr;
    MainBars bars_;
    class QtMainToolBar* topBar_ = nullptr;
    class QtPluginsBar* pluginBar_ = nullptr;
    class QtIconTextBar* userMenuBar_ = nullptr;
    bool userMenuBarLabels_ = true;
    class QtMainToolBar* middleBar_ = nullptr;
    QtToolBarColors barColors_;
    std::shared_ptr<const QtToolBarImages> images_;
    QtMenuFontSpec envFont_;
    QtMenuFontSpec menuFont_;
    bool dark_ = false;
    bool hotPathsDefined_ = false;
    void CreateTopToolBar();
    void CreatePluginsBar();
    void CreateUserMenuBar();
    void CreateHotPathsBar();
    void CreateDriveBar();
    void CreateDriveBar2();
    void CreateMiddleToolBar();
    void DestroyBar(QWidget*& bar);
    QWidget* BandWidget(MainBand band) const;
    int BandHeight(MainBand band) const;
    void ApplyBars(bool staleDriveHeader = false);
    bool BarsCommand(unsigned id);
    bool focusCommandLine_ = false;
    bool BarsMenu(MainBarsMenuOwner owner, const QPoint& global);
    void CheckShowRows(std::vector<QtMenuPopupRow>& rows) const;
    void RefreshBarEnablers();
    void RefreshBarChecks();
    void PublishBars();
    void UpdateDriveBars();
    std::vector<QtDriveBarSpec::Item> LiveDriveMenuItems(int panel) const;
    std::vector<QShortcut*> shiftHotPathKeys_;
    void ApplyShiftForHotPaths(bool on);
    void ApplyChangeDrive(const ConfigChangeDriveValues& values);
    void RefreshDriveBars();
    void AppendPluginDriveItems(std::vector<QtDriveBarSpec::Item>& items) const;
    bool HasNetworkPlugin() const;
    void ChooseDriveItem(int panel, const QtDriveBarSpec::Item& item, bool fromBar);
    HotPathState hotPaths_;
    class QtIconTextBar* hotPathsBar_ = nullptr;
    void DefineHotPath(int index);
    bool AssignHotPath(int index, const std::wstring& folder);
    void GoToHotPath(int index, int panel);
    void UpdateHotPaths();
    void OpenHotPaths();
    void OpenWorkingDirectories(int panel);
    void OpenFileHistory();
    void PrepareUserMenu();
    void RefreshUserMenu();
    void BuildUserMenuBarItems();
    int ShownUserMenuItem(const std::wstring& id) const;
    bool userMenuFromItems_ = false;
    Sally::UserMenuConditions::Context userMenuContext_;
    std::vector<bool> userMenuShown_;
    std::vector<size_t> userMenuOnBar_;
    void OpenUserMenu();
    std::vector<QtMenuPopupRow> UserMenuPopupRows(bool customize = true) const;
    void ApplyMenuPopups();
    QtMenuPopupColors popupColors_;
    std::shared_ptr<const QtToolBarImages> popupImages_;
    QImage popupArrow_;
    void SaveConfigurationCommand();
    bool SaveConfigurationOrReportError();
    void ExportConfigurationCommand();
    void ImportConfigurationCommand();
    void SkillLevelCommand();
    bool OpenManual(int request, unsigned long helpId, bool quiet, const std::wstring& helpFile = std::wstring());
    void OpenAbout();
    void OpenAbout(const Sally::Artwork::IdentityStyle& style, QWidget* owner);
    void ReportBug();
    void StartTaskRegistry();
    void OpenTaskList();
    void OpenSupportHub(QWidget* owner = nullptr, std::function<void()> done = {});
    void OpenSupporterWindow(bool enterKey, std::function<void()> done = {}, QWidget* owner = nullptr);
    std::wstring SupporterTitleSuffix() const;
    void OpenUpdateWindow(bool whatsNew = false, std::function<void(int)> silentDone = {});
    void EnterHelpMode();
    void LeaveHelpMode();
    bool HelpModeCommand(unsigned id);
    unsigned long HelpIdAt(QWidget* under, const QPoint& global) const;
    std::function<bool(const std::wstring& file, bool clearKey, bool& readFailed)> exportConfiguration_;
    std::function<Sally::Supporter::Preferences()> supporterState_;
    std::function<std::wstring()> updateFeedUrl_;
    std::function<bool(const Sally::Supporter::Preferences&, unsigned)> supporterWrite_;
    QObject* helpMode_ = nullptr;
#if !defined(_WIN32)
    std::unique_ptr<sally::tasks::TaskRegistry> tasks_;
#endif
    std::unique_ptr<QtTaskListSource> taskSource_;
    friend class QtHelpModeFilter;
    std::vector<QtMenuPopupRow> WorkingDirectoryRows(unsigned firstId, int limit) const;
    void CustomizeToolBar(MainToolBarKind kind, bool show = true);
    void ToggleAlwaysOnTop();
    void SetAlwaysOnTop(bool on);
    void UpdateTitle();
    void AddTrayIcon();
    void changeEvent(QEvent* event) override;
    void ReclaimStaleActivation();
    QSystemTrayIcon* trayIcon_ = nullptr;
    bool trayRestorePending_ = false;
    std::function<RegistryResult()> saveConfiguration_;
    std::optional<QtMainFrameRect> closedAt_;
    std::function<void(int mode)> themeModeChanged_;
    bool colorsChangedPending_ = false;
    bool enablersAtIdle_ = false;
    bool closeAsking_ = false;
    bool inPluginCall_ = false;
    int closeTries_ = 0;
    bool closeAfterCall_ = false;
    bool closeConfirmed_ = false;
    bool configurationOpen_ = false;
    bool userMenuEdited_ = false;
    void ToolBarEdited(MainToolBarKind kind, const std::wstring& buttons);
    void SetToolBarCustomizing(MainToolBarKind kind, bool customizing);
    void SetupPanelToolBars();
    class QtCustomizeToolbarDialog* customizeDialog_ = nullptr;
    void StartPlugins();
    void AddPluginRows(std::vector<QtMenuPopupRow>& rows);
    std::vector<QtMenuPopupRow> PluginSubmenuRows(size_t plugin, std::uint32_t mask);
    bool PluginCommand(unsigned id);
    void OpenArchiverScan();
    void RunLastPluginCommand();
    void OpenPluginsManager();
    std::uint32_t PluginEventMask() const;
    std::uint32_t PluginMaskFor(size_t plugin, std::uint32_t mask) const;
    bool RunPluginCommand(size_t plugin, int id);
    void RefreshPluginBar();
public:
    sally::plugins::PluginsConfigValues PluginsNow() const;
    void PluginEvent(int event, std::uint32_t param);
    void ArchiveAssociationsToConfiguration(QtConfigurationValues& values) const;
    void ArchiveAssociationsFromConfiguration(const QtConfigurationValues& values);
    bool UnloadPluginsForClose();
private:
    bool PluginHotKey(std::uint32_t hotKey);
    bool ShellShortcutConflicts(size_t slot);
    bool LivePluginBarItems(std::vector<QtPluginBarSpec::Item>& items) const;
    bool PluginBarDropDown(const QtPluginBarSpec::Item& item, const QRect& button);
    std::vector<std::pair<size_t, int>> pluginCommands_;
    bool finalized_ = false;
    bool closeTraced_ = false;
};
}
