// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ArchiveEditStamps.h"

class QDropEvent;
class QMimeData;
class QTimer;

#include "common/IChangeNotifier.h"
#include "common/PaneCountSize.h"
#include "common/PaneCopy.h"
#include "common/PaneDiskSize.h"
#include "common/text/PluralExpander.h"
#include "common/PaneFileCopy.h"
#include "common/OperationsQueue.h"
#include "common/InactiveRefreshThrottle.h"
#include "common/StoredSelection.h"
#include "common/ArchiveTree.h"
#include "common/ChangeDirectoryPath.h"
#include "common/FileHistory.h"
#include "common/UserMenuExpansion.h"
#include "common/commands/FileChoiceActions.h"
#include "QtMainFrameSpec.h"
#include "QtPanel.h"
#include "QtTopRebar.h"
#include "common/PaneArrangement.h"
#include "common/PaneHistory.h"
#include "common/PanelTabs.h"
#include "common/PanelSynchronization.h"
#include "common/FolderTree.h"
#include "common/TreeSelectionValidation.h"
#include "common/WorkingDirectoryState.h"
#include "common/VolumeFolderMemory.h"
#include "common/ui/PaneEnablers.h"
#include "common/ui/StockIconNames.h"
#include "common/PaneNavigation.h"
#include "common/ShellTarget.h"
#include "qt/pane/QtPaneLister.h"
#include "common/ui/MainFramePalette.h"
#include "common/ui/SplitLayout.h"

#include <QPointer>
#include <QWidget>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

class QKeyEvent;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;

namespace sally::qt
{
class QtDialogHost;
struct QtShareLogon;
class QtMenuBar;
class QtPluginHost;
class QtShellMenu;
class QtPluginPanelView;
struct QtPluginPanelState;
class QtMainClient final : public QWidget, public SalAccessibleProvider
{
public:
    bool ConfirmsOverwrite(bool hidden) const { return hidden ? confirmSHFileOver_ : confirmFileOver_; }
    bool MoveUnpacked(const std::wstring& source, const std::wstring& target, const std::wstring& shown, const std::wstring& shownAs);
    std::wstring FileOverwriteInfo(const std::wstring& path) const
    {
        std::wstring info;
        return OverwriteInfo(path, info) ? info : Text(IDS_ERR_FILEOPEN);
    }
    QtMainClient(const QtMainClientSpec& spec, const MainFramePaletteColors& palette, bool dark,
                 const QtPanelColors& panelColors, QWidget* parent);

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;

    void SetTopRebar(QtTopRebar* rebar, int height);
    void SetTopRebarHeight(int height);
    void SetMiddleToolBar(QWidget* toolBar, int width);
    QWidget* MiddleToolBar() const { return middleToolBar_; }
    void SetBottomToolBarVisible(bool visible);
    void SetCommandLinePermanent(bool permanent, bool focus = false);
    void EditLine();
    bool EditMode() const { return editMode_; }
    void SetAcceleratorKey(std::function<bool(QKeyEvent*)> key) { acceleratorKey_ = std::move(key); }
    PanelLines PanelLinesOf(int panel) const;
    bool PanelDetailed(int panel) const;
    bool PanelLinesCommand(unsigned id);
    void SetBarsMenu(std::function<bool(MainBarsMenuOwner, const QPoint& global)> menu) { barsMenu_ = std::move(menu); }
    void SetHotPathAssign(std::function<std::vector<QtMenuPopupRow>(unsigned firstId)> rows,
                          std::function<bool(int index, const std::wstring& path)> assign)
    {
        hotPathRows_ = std::move(rows);
        assignHotPath_ = std::move(assign);
    }
    void SetPanelSort(int panel, const PaneSortOptions& sort);
    void ToggleHiddenFiles();
    void RefreshPanel(int panel);
    void ExplicitRefresh(int panel);
    void SortPanel(int panel, CSortType type);
    void SetPanelsChanged(std::function<void()> changed) { panelsChanged_ = std::move(changed); }
    void SetArchivers(std::function<QtPluginHost*()> host) { archiverHost_ = std::move(host); }
    QtPluginHost* PluginHost() const { return archiverHost_ ? archiverHost_() : nullptr; }
    const QtFindKept& FindSettings() const { return *findKept_; }
    void OpenPluginViewerFile(const std::wstring& file, const std::wstring& caption)
    {
        OpenInternalViewer(file, -1, caption, file);
    }

    bool ChangePathToPluginFS(int panel, const std::wstring& fsName, const std::wstring& userPart, int mode,
                              bool isRefresh = false, const std::wstring& focusName = std::wstring());
    int PanelFromCode(int code) const;
    int pluginSource_ = -1;
    bool pluginItems_ = true;
    std::uintptr_t PanelPluginFs(int panel) const;
    void* PanelPluginData(int panel) const;
    bool PluginPanelState(int panel, QtPluginPanelState& state) const;
    int PluginChangePath(int panel, const std::wstring& path, const std::wstring& focusName, int topIndex, bool diskOnly);
    void PluginLeaveFs(int panel);
    void PluginFocusName(int panel, const std::wstring& folder, const std::wstring& name);
    void PluginRefresh(int panel, bool force);
    void PluginSelectItem(int panel, int item, bool select);
    void PluginFocusItem(int panel, int item);
    int PluginTopItem(int panel) const;
    void PluginWorkedOn(int panel) { workDirectories_.Worked(panel); }
    void PluginStoreSelection(int panel) { StoreOldSelection(panel); }
#ifdef _WIN32
    wchar_t NetworkContextMenu(int panel, bool items, const QPoint& global, const std::wstring& path);
#endif
    void PluginForgetPath(int panel);
    void SkipOneActivateRefresh();
    bool skipActivateRefresh_ = false;
    bool skipPluginActivateRefresh_ = false;
    void PluginSecurityIcon(int panel, bool show, bool locked, const std::wstring& tooltip);
    int PluginStartBusy(int panel, const std::wstring& tooltip, int delay);
    std::wstring PluginCacheFolder() { return ArchiveCacheFolder(); }
    bool PluginViewCopy(const std::wstring& file, bool alternate, int with);
    bool PluginRenames(int panel, int row, std::function<void()> standard);
    bool renameAsked_ = false;
    bool PluginStopBusy(int number);
    void PluginPathChanged(const std::wstring& path, bool subfolders);
    std::vector<std::wstring>* PluginHistory(int id);
    int ViewerSource(int panel) const { return static_cast<int>(((listingSource_[panel] & 0x3FFFFFFu) << 1 | static_cast<unsigned>(panel)) + 1u); }
    int ViewerSourcePanel(int source) const { return source == ViewerSource(0) ? 0 : source == ViewerSource(1) ? 1 : -1; }
    int ViewerIndex(int panel, const std::wstring& file) const;
    int ViewerStep(int panel, bool previous, bool preferSelected, const std::wstring& masks, const std::wstring& current, int& index,
                   std::wstring& file) const;
    std::optional<bool> ViewerSelected(int panel, const std::wstring& file, std::optional<bool> select);
    bool IsPluginFsPanel(int panel) const { return pluginFs_[panel].has_value(); }
    bool IsTreePanel(int panel) const;
    void TreeFolderChanged(int panel, const std::wstring& folder);
    void SetPluginItemContext(bool items) { pluginItems_ = items; }
    std::uint64_t PanelFingerprint(int panel) const;
    bool WithPluginSource(int panel, const std::function<void()>& run);
    std::optional<tabs::PanelLocation> SuggestedDestination(int source, const std::wstring& family, unsigned supported,
                                                            const std::function<bool(const tabs::PanelLocation&)>& eligible);
    void RecordDestination(const tabs::PanelTabSet::DestinationIdentity& owner, const std::wstring& family, const tabs::PanelLocation& location);
    tabs::PanelTabSet::DestinationIdentity DestinationOwner(int source) const;
    bool IsArchivePanel(int panel) const { return archive_[panel].has_value(); }
    std::uint32_t PluginProviderMask(int panel, size_t plugin, bool target) const;
    struct PluginFsDriveRow
    {
        std::wstring title;
        bool otherPanel = false;
        bool own = false;
        std::uintptr_t fs = 0;
    };
    std::vector<PluginFsDriveRow> PluginFsDriveRows(int panel) const;
    void ChoosePluginFsRow(int panel, std::uintptr_t fs);
    int AttachPluginFs(int panel, std::uintptr_t fs, const std::wstring& focusName);
    bool CloseDetachedFs(std::uintptr_t fs, int reason, bool ask);
    void RunPluginDriveItem(int panel, size_t plugin, const std::shared_ptr<const int>& owner, bool fromBar);
    void PluginDriveItemMenu(int panel, std::uintptr_t fs, size_t plugin, const std::shared_ptr<const int>& owner, bool fromBar, const QPoint& global);
    void DriveShellMenu(const std::wstring& root, const QPoint& global);
    bool ClosePluginFileSystems();
    void GoToRescuePath(int panel) { ChangeToRescuePath(panel); }
    void SetSplitTip(std::function<void(const std::wstring& text, const QPoint& global)> tip) { splitTip_ = std::move(tip); }
    void SetShowHint(std::function<void(QWidget* owner, const QPoint& at, const std::wstring& text)> show)
    {
        showHint_ = std::move(show);
    }
    using OpenMenu = std::function<void(const std::vector<QtMenuPopupRow>& rows, const QPoint& global,
                                        std::function<void(unsigned id)> chosen)>;
    void SetOpenMenu(OpenMenu open) { openMenu_ = std::move(open); }
    void SetOpenConfiguration(std::function<void(int mode)> open) { openConfiguration_ = std::move(open); }
    using OpenDropMenu = std::function<void(const std::vector<QtMenuPopupRow>& rows, const QRect& button, bool selectFirst,
                                            std::function<void(unsigned id)> chosen)>;
    void SetOpenDropMenu(OpenDropMenu open) { openDropMenu_ = std::move(open); }
    void PickFolder(QWidget* owner, const std::wstring& start, std::function<void(const std::wstring&)> chosen,
                    std::uint32_t titleId = IDS_BROWSEDIRECTORY_TITLE, std::uint32_t textId = IDS_BROWSEDIRECTORY_TEXT);
    void PickFile(QWidget* owner, const std::wstring& start, std::function<void(const std::wstring&)> chosen);
    bool ConfirmClose(std::function<void()> closeAgain);
    std::wstring PanelFolder(int panel) const { return livePaths_[panel]; }
    void SetDriveIconId(int panel, StockIcon icon);
    void SetDefaultDriveIconId(StockIcon icon) { defaultDriveIconId_ = icon; }
    bool NavigationCommand(unsigned id);
    std::vector<std::wstring> WorkingDirectories(int limit = -1) const { return workDirectories_.Newest(limit); }
    std::vector<std::wstring> WorkingDirectoriesOldestFirst() const { return workDirectories_.Oldest(); }
    bool PluginTitlePath(int mode, std::wstring& path);
    std::wstring ActivePanelPath() const { return livePaths_[LeftActive() ? 0 : 1]; }
    void GoToWorkingDirectory(int panel, int index);
    bool NavigationCommandEnabled(unsigned id, bool original) const;
    bool MenuCommandEnabled(unsigned id, bool original, const PaneEnablerFacts* batch = nullptr) const;
    std::wstring PasteMenuLabel(const std::wstring& label) const;
    unsigned TreeToggleLabel(int panel, size_t index) const;
    QtTabSession TabSession(int panel);
    void FreezeClosingTabs(bool freeze);
    int SavedActivePanel() const { return closingActivePanel_.value_or(ActivePanel()); }
    void RestoreStartupTabs();
    bool SwitchingTabs() const { return TabBusy(0) || TabBusy(1); }
    bool ShowTabs() const { return alwaysShowTabs_; }
    void SetShowTabs(bool show);
    const tabs::Preferences& TabPreferences() const { return spec_.tabPreferences; }
    void ApplyTabPreferences(const tabs::Preferences& prefs);
    bool TreeActive() const;
    bool LinkedListingUnavailable(int side) const;
    bool TreeAllowsCommand(unsigned command) const;
    static bool TreePathCommand(unsigned command);
    struct TreeSubject : tree::FolderSubject
    {
        tabs::PanelEndpoint endpoint;
        std::pair<uint64_t, uint64_t> cursor;
        FileInfo info;
        std::shared_ptr<void> directoryHandle;
        HandleInformation identity;
    };
    std::optional<TreeSubject> TreeActionSubject(int side, unsigned command);
    bool TreeSubjectCurrent(int side, const TreeSubject& subject) const;
    struct OperationItems
    {
        std::optional<TreeSubject> tree;
        std::wstring parent;
        std::vector<std::wstring> names;
        std::vector<bool> isFolder;
        int temporary = -1, files = 0, dirs = 0;
        DWORD attributes = 0, differing = 0;
        uint64_t lastWrite = 0;
    };
    std::optional<OperationItems> CaptureOperationItems(int side, unsigned command);
    std::optional<OperationItems> TreeItem(int side, unsigned command, bool& inTree);
    void ReconcileTreeEdit(int side, const tree::FolderSubject& subject, const std::wstring& newPath,
                           std::optional<tabs::PanelEndpoint> creator = {});
    static bool IsTreeFolderCommand(unsigned command);
    std::vector<QtMenuPopupRow> NewMenuRows();
    std::vector<QtMenuPopupRow> WindowsTerminalRows();
    void CaptureMenuUndoTarget();
    bool MenuUndoEnabled() const { return CanUndo(menuUndoTarget_.data()); }
    std::function<void()> MenuUndoAction();
    bool CanUndo(QWidget* target) const;
    QWidget* CurrentUndoTarget() const;
    void ExecuteUndo(QWidget* target);
    std::wstring GeneralPath(int panel) const;
    std::wstring DriveFolder(wchar_t drive) const;
    PaneEnablerFacts EnablerFacts() const;
    void SyncCommandLine();
    std::wstring ShellPanelPath(int panel) const;
    void GoToDocuments(int panel);
    void GoToNetwork(int panel);
    void GoToHotPath(int panel, const std::wstring& path);
    void ChangeDir(int panel, const std::wstring& path);
    void ChangeDirectory(int panel, const std::wstring& typed = std::wstring(), bool again = false);
    void OpenDirectoryMenu(const QRect& button, bool keyboard, std::function<void(unsigned)> chosen);
    bool DirectoryMenuPath(unsigned command, const std::wstring& caption, const std::wstring& text, std::wstring& path);
    void BrowseFolder(QWidget* owner, const std::wstring& caption, const std::wstring& text,
                      std::function<void(const std::wstring&)> chosen);
    void OpenFocusedInOtherPanel(int panel, bool activate);
    void FocusShortcutTarget(int panel);
    void OpenActiveFolder(int panel);
    void ShowProperties(int panel);
    void OpenWith(int panel, const std::wstring& name);
    bool FileHistoryHasItem() const { return fileHistory_.HasItem(); }
    void SetDirectoryMenuHotPaths(std::function<std::vector<QtMenuPopupRow>(unsigned firstId)> rows,
                                  std::function<std::wstring(int index)> path)
    {
        directoryHotPathRows_ = std::move(rows);
        directoryHotPath_ = std::move(path);
    }
    std::vector<QtMenuPopupRow> FileHistoryRows() const;
    void FileHistoryExecute(int index);
    void SetVolumeRoots(std::vector<std::wstring> roots) { volumeFolders_.SetVolumes(std::move(roots)); }
    void ChooseVolume(int panel, const std::wstring& root);
    void GoToOtherPanelPath(int panel) { ChangePathToOtherPanelPath(panel); }
    std::wstring FreeSpaceText(const std::wstring& root) const;
    std::wstring DiskSizeText(std::uint64_t size, int mode, const std::wstring& bytes, const std::wstring& kilobytes) const
    {
        PaneDiskSizeStrings strings;
        strings.units = freeSpaceFormats_.sizeUnits;
        strings.decimal = freeSpaceFormats_.decimal;
        strings.thousands = freeSpaceFormats_.thousands;
        if (!kilobytes.empty())
            strings.kilobytes = kilobytes;
        const std::wstring plural = bytes.empty() ? std::wstring(L"{!}%s byte{s|0||1|s}") : bytes;
        strings.bytes = [plural](std::uint64_t value) {
            CQuadWord quad;
            quad.Value = value;
            return ExpandPluralStringOwnedW(plural.c_str(), 1, &quad);
        };
        return PaneDiskSizeFullText(size, mode, strings);
    }
    void HistoryGo(int panel, bool forward, int index);
    bool HasBackward(int panel) const { return history_[panel].HasBackward(); }
    bool HasForward(int panel) const { return history_[panel].HasForward(); }
    std::vector<std::wstring> HistoryList(int panel, bool forward) const;
    QImage DriveIconOn(int panel, const QColor& background) const;
    void SetHistoryChanged(std::function<void()> changed) { historyChanged_ = std::move(changed); }
    void HistoryChanged() const
    {
        if (historyChanged_)
            historyChanged_();
    }
    int ActivePanel() const { return LeftActive() ? 0 : 1; }
    bool Listed(int panel) const { return listed_[panel] && !pending_[panel].active; }
    void ViewOrEdit(int panel, bool edit, int alternate = 0, int with = -1);
    std::vector<commands::FileChoice> FileChoices() const;
    std::function<bool()> CaptureWithTarget(int panel) const;
    std::vector<QtMenuPopupRow> WithRows(bool edit, std::vector<commands::FileChoice>& choices) const;
    void SetChoiceShortcut(std::function<std::wstring(const std::wstring&)> shortcut) { choiceShortcut_ = std::move(shortcut); }
    void OpenFoundWith(const std::wstring& folder, const std::wstring& name, bool edit, int handler);
    void StopRefresh(bool stop);
    void SetPanelActivated(std::function<void(bool left)> activated) { panelActivated_ = std::move(activated); }
    ~QtMainClient() override;
    bool PanelKey(QKeyEvent* event);
    std::wstring CommandLineItemName(bool shortName) const;
    void SuggestPaths(QtDialogHost& dialog, int panel, bool files, bool newName, bool archiveFolders) const;
    void InsertIntoCommandLine(unsigned id);
    void PanelText(const std::wstring& text);
    void StoreSelection();
    void RestoreSelection();
    void SelectUnselect(bool select);
    void ChangeFilter(int panel, bool disable = false);
    const PaneFilterSetting& PanelFilter(int panel) const { return filters_[panel]; }
    void QuickRename();
    void SetUserMenu(std::vector<UserMenuItemValue> items) { userMenu_ = std::move(items); }
    Sally::UserMenuConditions::Context UserMenuContext() const;
    void OpenWithAssociation(const std::wstring& folder, const std::wstring& name);
    void ShowMailFailure(const struct QtMailFailure& failure);
    void ShowOperationNotStarted(std::uint32_t error);
    std::wstring TreeFolderPath() const;
    std::wstring TreeActionFolder();
    void RunUserMenuItem(int index, const std::vector<commands::UserMenuFile>& results = {});
    void CommandShell(unsigned id);
    const ShellTarget& CommandShellDefault() const { return spec_.commandShell; }
    const Sally::ShellProfiles::Shortcuts& ShellShortcuts() const { return spec_.shellShortcuts; }
    void ApplyCommandShells(const ShellTarget& target, const Sally::ShellProfiles::Shortcuts& shortcuts)
    {
        spec_.commandShell = target;
        spec_.shellShortcuts = shortcuts;
    }
    void SetShellShortcutConflicts(std::function<bool(size_t)> conflicts) { shellShortcutConflicts_ = std::move(conflicts); }
    bool ShellShortcutConflicts(size_t slot) const { return shellShortcutConflicts_ && shellShortcutConflicts_(slot); }
    bool ShellShortcutAssigned(size_t slot) const
    {
        return slot < spec_.shellShortcuts.size() && spec_.shellShortcuts[slot].kind != ShellTargetKind::Unassigned &&
               !ShellShortcutConflicts(slot);
    }
    bool ShellShortcutKey(const QKeyEvent& event);
    void ChangePanel(bool force = false);
    void FocusPanel(bool leftPanel);
    bool LeftPanelActive() const { return LeftActive(); }
    void CancelPanelsUI();

    double SplitPosition() const { return splitPosition_; }
    double BeforeZoomSplitPosition() const { return beforeZoomSplitPosition_; }
    QtClientMemory Memory() const;
    void FindFiles(int panel);
    using MenuBarMaker = std::function<QtMenuBar*(const std::vector<std::wstring>& labels,
                                                  const std::vector<std::vector<QtMenuPopupRow>>& rows, QWidget* parent)>;
    void SetMenuBarMaker(MenuBarMaker maker) { menuBarMaker_ = std::move(maker); }
    const MenuBarMaker& MenuBars() const { return menuBarMaker_; }
    void SetSplitPosition(double position);
    void ToggleZoom(bool leftPanel);
    bool SwapPanels();
    const ConfigPanelsValues& ConfigPanels() const { return configPanels_; }
    const ViewTemplates& Views() const { return *views_; }
    void ApplyViews(const ViewTemplates& views, bool rebuild, const std::array<int, ViewTemplateCount>& order = ViewOrderUnmoved());
    void ApplyConfigPanels(const ConfigPanelsValues& panels);
    void ApplyInfoLineContent(const std::wstring& content);
    void ApplySingleClick(bool on);
    const ConfigGeneralValues& ConfigGeneral() const { return configGeneral_; }
    void FocusFile(const std::wstring& folder, const std::wstring& name) { FocusFoundFile(folder, name); }
    void ApplyConfigGeneral(const ConfigGeneralValues& general);
    const ConfigHistoryValues& ConfigHistory() const { return configHistory_; }
    void ApplyConfigHistory(const ConfigHistoryValues& history);
    const ConfigRecycleValues& ConfigRecycle() const { return configRecycle_; }
    void ApplyConfigRecycle(const ConfigRecycleValues& recycle);
    const ConfigDrivesValues& ConfigDrives() const { return configDrives_; }
    void ApplyConfigDrives(const ConfigDrivesValues& drives);
    std::wstring RescuePath() const;
    ConfigConfirmationsValues ConfigConfirmations() const;
    bool ConfirmOnClose() const { return configConfirmations_.onSalClose; }
    void SetConfirmOnClose(bool on) { configConfirmations_.onSalClose = on; }
    void ApplyConfigConfirmations(const ConfigConfirmationsValues& confirmations);
    const QtMainClientSpec::Archivers& Archivers() const { return archivers_; }
    std::wstring ShownName(const std::wstring& name, bool isDir) const;
    std::wstring ArchiverProgram(const std::wstring& variable) const;
    void ApplyArchivers(const QtMainClientSpec::Archivers& value) { archivers_ = value; }
    void ClearHistory(std::function<void()> done = {});

    QtPanel* LeftPanel() const { return left_; }
    QtBottomToolBar* BottomToolBar() const { return bottomBar_; }
    QtCommandLine* CommandLine() const { return commandLine_; }
    QtPanel* RightPanel() const { return right_; }
    QRect SplitRect() const;
    int SplitBarWidth() const;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void childEvent(QChildEvent* event) override;
    bool event(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void ShowSplitTip(int barX);

private:
    void LayoutWindows();
    void PublishSplitState();
    void UpdateDirectoryLines();
    bool InSplitHitRect(const QPoint& p) const;
    bool PanelCanTakeFocus(bool leftPanel) const;
    std::wstring PanelPath(bool leftPanel) const;
    void Activated();

    QtMainClientSpec spec_;
    MainFramePaletteColors palette_;
    bool dark_;
    QtTopRebar* rebar_ = nullptr;
    QWidget* middleToolBar_ = nullptr;
    int middleToolBarWidth_ = 0;
    QtPanel* left_ = nullptr;
    QtPanel* right_ = nullptr;
    QtBottomToolBar* bottomBar_ = nullptr;
    QtCommandLine* commandLine_ = nullptr;
    PaneArrangement panes_ = PaneArrangement::Initial(2);
    std::unique_ptr<QtPaneLister> listers_[2];
    std::wstring livePaths_[2];
    unsigned listingSource_[2] = {0, 0};
    PaneCellFormats freeSpaceFormats_;
    std::unique_ptr<IChangeNotifier> notifier_;
    bool refreshPending_[2] = {false, false};
    int refreshHolds_ = 0;
    std::optional<unsigned> deferredRefresh_[2];
    InactiveRefreshThrottle inactiveRefresh_[2];
    StoredSelectionNames storedSelection_;
    int inactiveTimer_[2] = {0, 0};
    bool inactiveReading_[2] = {false, false};
    std::wstring inactivePath_[2];
    void NoteChange(int panel);
    void InactiveRefresh(int panel);
    std::vector<StockIcon> driveIconHistory_[2];
    StockIcon driveIconNow_[2] = {StockIcon::DriveSystem, StockIcon::DriveSystem};
    SalIconPixels driveIconOwn_[2];
    StockIcon defaultDriveIconId_ = StockIcon::DriveSystem;
    void StartDriveIcons(int panel, StockIcon icon);
    void ShowDriveIcon(int panel);
    std::function<void(QWidget*, const QPoint&, const std::wstring&)> showHint_;
    OpenDropMenu openDropMenu_;
    SalOperationsQueue<const void*> operationsQueue_;
    DWORD lastUsedSpeedLimit_ = 1024 * 1024;
    void ResumeQueued(const void* run);
    QPointer<class QtExitingDialog> exiting_;
    int nextFocusedOperation_ = 0;
    OpenMenu openMenu_;
    std::function<void(int)> openConfiguration_;
    void HeaderMenu(int panel, int column, const QPoint& global);
    bool firstRead_[2] = {true, true};
    void FolderRead(int panel);
    bool NavigationKey(int panel, QKeyEvent* event);
    void OpenRow(int panel, int row);
    void OpenFile(int panel, const std::wstring& name);
    void FocusFoundFile(const std::wstring& folder, const std::wstring& name);
    void GoUp(int panel);
    void GoToRoot(int panel);
    struct PathChange
    {
        std::wstring focusName;
        int focusIndex = -1;
        int top = -1;
        int pushTop = -1;
        bool clearMemoryOnFailure = false;
        bool isRefresh = false;
        bool focusFirstNew = false;
        bool silentCut = false;
        bool fromHistory = false;
        bool noHistory = false;
        bool internalMove = false;
        bool swapped = false;
        std::function<void()> prepareTab;
        std::function<void(bool)> finishTab;
        std::function<void(DWORD)> rejectTabPath;
        std::optional<tabs::SynchronizationRequest> linkRequest;
        std::function<bool()> stillValid;
        std::optional<tabs::PanelLocation> pairingDestination;
        std::shared_ptr<const QtPaneGeneration> preparedListing;
        std::optional<std::vector<std::wstring>> tabSelection;
        std::optional<std::wstring> tabDestination;
        unsigned queuedTabCommand = 0;
        std::vector<std::pair<bool, std::wstring>> selection;
    };
    void ChangePath(int panel, const std::wstring& path, const PathChange& change);
    bool TreeChangePath(int panel, const std::wstring& asked, const PathChange& change);
    void OpenOrdinaryTab(int panel, const tabs::PanelLocation& where);
    bool TreeShown(int panel) const;
    bool TreeCommand(unsigned id);
    void SortTree(int panel, int sortType);
    bool ChangePluginTabPath(int panel, const std::wstring& name, const std::wstring& part, int mode, PathChange how);
    struct PanelArchive
    {
        std::wstring file;
        std::shared_ptr<const sally::archives::ArchiveTree> tree;
        std::uint64_t size = 0, lastWrite = 0;
        std::wstring inner;
    };
    std::optional<PanelArchive> archive_[2];
    sally::archives::EditStamps editStamps_;
    void WatchArchiveCopy(const PanelArchive& shown, const std::wstring& cache, const std::wstring& name);
    bool OfferArchiveClose(int panel, const std::wstring& asked, std::function<void()> then);
    void OfferArchiveUpdate(int panel, const std::wstring& file, std::vector<sally::archives::EditStamp> changed,
                            std::function<void()> then);
    void PackArchiveUpdates(int panel, const std::wstring& file,
                            std::shared_ptr<std::vector<std::vector<sally::archives::EditStamp>>> groups, size_t next,
                            std::function<void()> then);
    std::shared_ptr<const QtPluginPanelView> ArchivePanelView(int panel);
    struct PluginFsPanel
    {
        std::shared_ptr<const int> owner;
        std::uintptr_t fs = 0;
        std::wstring fsName;
        int fsNameIndex = 0;
        std::wstring userPart;
        std::uint32_t services = 0;
        std::optional<DiskListingEntry> upDir;
        unsigned opened = 0;
    };
    unsigned fsOpened_ = 0;
    std::vector<PluginFsPanel> detachedFs_;
    bool detachFs_[2] = {false, false};
    void PruneDetachedFs();
    std::uintptr_t DetachedFsFor(int panel, const std::wstring& fsName, const std::wstring& userPart);
    int AttachPluginFsPath(int panel, std::uintptr_t fs, const std::wstring& fsName, const std::optional<std::wstring>& userPart, int mode,
                           PathChange how);
    std::optional<PluginFsPanel> pluginFs_[2];
    static int SdkPanel(int panel);
    void DisconnectNet();
    bool NetworkRestricted();
    void ShowPolicyError();
    void OnPluginFs(int panel, std::function<void(QtPluginHost&, const PluginFsPanel&)> call);
    bool ownFind_ = false;
    bool MayLeavePluginFs(int panel);
    std::wstring lastDisk_[2];
    bool leaveAgreed_ = false;
    void DropPluginFs(int panel);
    void ShowPluginFsListing(int panel, const DiskListing& listing, bool hasUpDir, const DiskListingEntry& upDir,
                             const PathChange& change);
    void ExecuteOnPluginFs(int panel, int row);
    void ExecutePluginFsItem(int panel, const DiskListingEntry& item, int isDir);
    std::function<QtPluginHost*()> archiverHost_;
    bool FindArchiver(const std::wstring& name, size_t& plugin) const;
    bool IsArchiveName(const std::wstring& name) const
    {
        size_t plugin = 0;
        return FindArchiver(name, plugin);
    }
    void PackerError(std::uint32_t textId);
    void CopyOutOfArchive(int panel, const std::vector<std::wstring>& names, const std::wstring& typed);
    void DeleteFromArchive(int panel, const std::vector<std::wstring>& names, bool temporary);
    enum class PackSource
    {
        Panel,
        Tree,
        Clipboard
    };
    void CopyIntoArchive(int panel, const std::vector<std::wstring>& names, const std::wstring& archiveFile,
                         const std::wstring& inner, bool move, bool optionsGiven, const std::wstring& source, PackSource origin,
                         tabs::PanelTabSet::DestinationIdentity destinationOwner);
    void OpenFromArchive(int panel, const std::wstring& name);
    std::wstring ArchiveCacheFolder();
    int archiveCacheSerial_ = 0;
    bool ChangePathToArchive(int panel, const std::wstring& file, const std::wstring& inner, const PathChange& change,
                             bool sayMissing);
    void OpenArchiveLater(int panel, const std::wstring& file, const std::wstring& inner, const PathChange& change,
                          bool sayMissing);
    std::optional<sally::archives::ArchivePathSplit> SplitArchive(const std::wstring& path) const;
    std::wstring DiskFolder(int panel) const;
    void Delivered(int panel, std::shared_ptr<const QtPaneGeneration> rows);
    std::wstring Text(std::uint32_t id) const;
    void ShowError(std::uint32_t titleId, const std::wstring& text, std::function<void()> closed = {});
    struct PendingRead
    {
        bool active = false;
        std::wstring path, previous, asked;
        int previousTop = 0, previousCaret = 0;
        std::uint32_t cutError = 0;
        PathChange change;
    };
    PendingRead pending_[2];
    struct HeldKey
    {
        tabs::PanelEndpoint origin;
        std::unique_ptr<QKeyEvent> event;
    };
    std::vector<HeldKey> heldKeys_[2];
    std::vector<std::function<void()>> heldCommands_[2];
    int queuedPanelChanges_ = 0;
    void ReplayPanelChanges();
    void Hold(int panel, bool held);
    bool WaitForRead(int panel, std::function<void()> command);
    std::unique_ptr<PaneTopIndexMemory> topIndexMemory_[2];
    struct PathHistoryEntry
    {
        std::wstring path;
        int top = -1;
        std::wstring focusName;
    };
    WorkingDirectoryState workDirectories_;
    VolumeFolderMemory volumeFolders_;
    StoredSelectionNames oldSelection_[2];
    void StoreOldSelection(int panel);
    void Reselect(int panel);
    std::vector<UserMenuItemValue> userMenu_;
    void WalkUserMenuItem(int panel, const UserMenuItemValue& item, const sally::usermenu::Files& files,
                          const sally::usermenu::AdvancedData& advanced, const sally::usermenu::Validation& validation);
    void ShowUserMenuProblem(const sally::usermenu::Problem& problem, bool throughShell);
    void CompareArgs(bool comparingFiles, const std::wstring& name1, const std::wstring& name2,
                     std::function<void(const std::wstring&, const std::wstring&)> ok);
    struct HiddenNames
    {
        std::vector<std::wstring> dirs, files;
    };
    std::shared_ptr<const HiddenNames> hiddenNames_[2];
    void ShowHideNames(int panel, int mode);
    void ApplyHiddenNames(int panel);
    PaneFilterSetting filters_[2];
    std::vector<std::wstring> filterHistory_;
    std::vector<std::wstring> changeDirHistory_;
    std::vector<std::wstring> commandHistory_;
    bool editPermanent_ = true;
    bool editMode_ = false;
    std::wstring lastText_;
    int lastSelStart_ = 0, lastSelEnd_ = 0;
    bool confirmChangeDirTC_ = true;
    std::shared_ptr<QtFindKept> findKept_;
    std::function<bool(QKeyEvent*)> acceleratorKey_;
    void ShowCommandLine(bool focus);
    void HideCommandLine(bool storeContent, bool focusPanel);
    void EnterEditMode();
    void LeaveEditMode();
    void RunCommandLine(const std::wstring& line, bool alt);
    void LaunchCommandLine(int panel, const std::wstring& line, bool alt);
    QtCommandLineHost CommandLineHost();
    QPointer<QWidget> changeDirDialog_;
    std::function<std::vector<QtMenuPopupRow>(unsigned)> directoryHotPathRows_;
    std::function<std::wstring(int)> directoryHotPath_;
    FileHistoryList fileHistory_;
    bool ChangeDirTo(int panel, std::wstring path, bool typed, const std::wstring& messagePath = std::wstring(), bool prepared = false);
#if !defined(_WIN32)
    struct ShareConnect;
    std::shared_ptr<ShareConnect> share_;
    void OpenNetworkShare(int panel, const SmbLocation& location, const std::wstring& text, bool typed);
    void ShowShareWait(const std::shared_ptr<ShareConnect>& job);
    void CancelShare();
    void ShareAsking(const std::weak_ptr<ShareConnect>& weak, bool asking);
    void AskShareLogon(const std::weak_ptr<ShareConnect>& weak, const std::wstring& place, const QtShareLogon& suggested, bool refused,
                       std::function<void(std::optional<QtShareLogon>)> answer);
    void AskShare(const std::weak_ptr<ShareConnect>& weak, const std::wstring& server, const std::vector<std::wstring>& shares,
                  std::function<void(const std::wstring&)> answer);
#endif
    bool ConnectingShare() const;
    std::uint32_t hiddenReasons_[2] = {0, 0};
    void FilterChanged(int panel);
    void ShowLinePath(int panel);
    void OpenStopFilterMenu(int panel);
    void UpdateWorkingDirectoryArrows();
    PaneHistory<PathHistoryEntry> history_[2];
    std::map<uint32_t, PaneHistory<PathHistoryEntry>> tabHistories_[2];
    std::optional<QtTabSession> closingTabs_[2];
    std::optional<int> closingActivePanel_;
    std::optional<tabs::TabRecord> startupTab_[2];
    bool launchingTab_[2] = {};
    bool recoveringTab_[2] = {};
    bool TabBusy(int panel) const;
    bool alwaysShowTabs_ = true;
    void BindTabStrip(int panel);
    void CaptureTab(int panel);
    void TabCommand(int panel, unsigned command, uint32_t tabId);
    bool TabCommandEnabled(int panel, unsigned command, size_t index) const;
    void ActivateTab(int panel, tabs::PanelTabSet next, uint32_t copyHistoryFrom = 0, std::function<void()> committed = {},
                     std::shared_ptr<const QtPaneGeneration> prepared = {}, bool restoreActive = false);
    void ToggleFolderTree(int panel, bool validated = false);
    void PresentTree(int panel);
    void FollowTree(int panel, const std::wstring& folder, tree::TreeSelectionValidation::Context intent);
    bool TreeFollowHeld() const;
    bool CurrentLinkRequest(int panel, const tabs::SynchronizationRequest& request) const;
    bool TreeDragProtected() const;
    void ResumeTreeFollows();
    std::function<void()> deferredTreeFollow_[2];
    tabs::PanelSynchronization tabLinks_;
    std::optional<tabs::SynchronizationRequest> interactiveRetry_[2];
    int linkContainers_[2]{0, 1};
    tabs::PanelEndpoint Endpoint(int side, const tabs::TabRecord& tab) const { return {linkContainers_[side], tab.Id, tab.Lifetime}; }
    struct LinkedRead
    {
        tabs::SynchronizationRequest request;
        uint64_t revision;
    };
    std::optional<LinkedRead> linkedReads_[2];
    std::optional<uint64_t> activationProbe_[2];
    std::optional<tabs::SynchronizationRequest> activationDemand_[2];
    std::vector<tabs::PanelEndpoint> linkedEndpoints_;
    void ReconcileTabLinks();
    void CommitLinkedLocation(int side, uint32_t tabId = 0);
    void ApplyLinkedLocation(int side, bool activating = false);
    void RefreshLinkedAvailability(int side);
    void TabMenu(int panel, uint32_t tabId, const QPoint& global, bool overflow, unsigned submenu = 0);
    void ApplyTabSettings(int panel, const tabs::TabRecord& tab);
    void RememberWhereLeft(int panel);
    void ChangePathToOtherPanelPath(int panel);
    void CommitQuickRename(int panel, int row, const std::wstring& typed, std::function<void(bool)> done,
                           std::optional<TreeSubject> tree = {});
    void ShowQuickRename(int panel, const std::wstring& source, const std::wstring& typed, bool directory,
                         std::optional<TreeSubject> tree = {});
    void EndModalRename();
    void ChangeCase(int panel);
    void CompareDirectories();
    void RunCompareDirectories();
    void MakeFileList(int panel);
    void Convert(int panel);
    void Pack(int panel);
    void Unpack(int panel);
    void EmailFiles(int panel);
    void DriveInfo(int panel);
    enum class NameToClipboard { Full, Name, Path, Unc };
    void CopyNameToClipboard(int panel, NameToClipboard mode);
    void UncToClipboard(const std::wstring& full, QWidget* owner);
    void ClipboardCopy(int panel, bool cut);
    void FilesToClipboard(const std::vector<std::wstring>& paths, bool cut);
    void ClipboardPaste(int panel, const std::wstring& folder = std::wstring());
    struct PasteSelection
    {
        std::vector<std::wstring> paths;
        std::wstring source;
        bool move = false;
    };
    std::optional<PasteSelection> ClipboardSelection(int panel) const;
    void PasteToPluginFs(int panel, const PasteSelection& selection);
    void ClearCutClipboard();
    void ClipboardChanged();
    void PasteFiles(int panel, const std::wstring& folder, const std::vector<std::wstring>& paths, bool move,
                    bool fromClipboard = true);
    void StartDrag(int panel, Qt::MouseButton button, const std::wstring& treeFolder = {});
    void ProviderDragOver(int panel, QDropEvent* event, const std::vector<std::wstring>& paths, bool drop);
    static bool SplitSources(PasteSelection& selection);
    void PasteToProvider(int panel, PasteSelection selection, bool fromClipboard);
    void PanelDragOver(int panel, QDropEvent* event, int row, bool drop, const std::wstring* treeFolder = nullptr);
    void PanelDrop(int panel, std::wstring folder, std::vector<std::wstring> paths, unsigned effect);
    void MakeLinks(int panel, const std::wstring& folder, const std::vector<std::wstring>& paths);
    bool DirectoryLineDrop(int panel, const QMimeData* data, bool drop);
    bool CommandLineDrop(const QMimeData* data, bool alt, std::wstring& text);
    int dragSource_ = -1;
    Qt::MouseButton dragButton_ = Qt::NoButton;
    std::string clipboardToken_;
    std::wstring cutFolder_;
    std::vector<std::wstring> cutNames_;
    void ApplyCutMarks();
    void ContextMenu(int panel, bool items, const QPoint& global, bool folderMenu = false);
    void TreeContextMenu(int panel, const QPoint& global);
#ifdef _WIN32
    bool ShellContextMenu(int panel, bool items, bool folderMenu, const std::vector<int>& subject, const QPoint& global);
    void TreeShellMenu(int panel, const TreeSubject& subject, const QPoint& global);
    bool InvokeShellVerb(QtShellMenu& menu, unsigned id, const std::wstring& verb, const std::wstring& folder, bool items, bool oneFolder,
                         const QPoint& global, bool (&released)[2]);
#endif
    void ChangeAttr(int panel);
    void ApplyNtfsState(int panel, bool encryption, bool enable);
    void ShowSecurityPermissions(int panel);
    std::shared_ptr<std::function<void(size_t)>> changeAttrHold_;
    void CreateDir(int panel);
    void ShowCreateDir(int panel, const std::wstring& typed, std::optional<TreeSubject> tree = {});
    void CreateDirTyped(int panel, const std::wstring& typed, std::optional<TreeSubject> tree);
    void EditNewFile(int panel);
    void ExecutePanelUndo();
    int RunningProgressCount() const;
    void PasteShortcut(int panel, const std::wstring& folder = std::wstring());
    void NewFromTemplate(int panel, size_t index);
    void ShowEditNew(int panel, const std::wstring& offered, int selectionEnd);
    void EditNewTyped(int panel, const std::wstring& typed);
    std::vector<std::wstring> createDirHistory_;
    std::vector<std::wstring> editNewHistory_;
    bool useEditNewDefault_ = false;
    std::wstring editNewDefault_;
    void DeleteFiles(int panel, bool invert);
    void ViewEditWith(int panel, bool edit);
    std::function<std::wstring(const std::wstring&)> choiceShortcut_;
    void EditFile(const std::wstring& folder, const std::wstring& name, int with);
    bool RunExternal(const std::wstring& folder, const std::wstring& name, const std::wstring& command,
                     const std::wstring& arguments, const std::wstring& initDir, bool editor);
    bool ViewFile(const std::wstring& folder, const std::wstring& name, bool alternate, int panel = -1, int with = -1);
    void OpenInternalViewer(const std::wstring& path, int panel = -1, const std::wstring& wholeCaption = std::wstring(),
                            const std::wstring& temporary = std::wstring());
    void CopyFiles(int panel, const std::wstring& typed = std::wstring(), bool move = false, const PaneCopyOptions* criteria = nullptr);
    void CopyTyped(int panel, const std::wstring& source, const std::vector<std::wstring>& names, const std::wstring& typed, bool move,
                   const PaneCopyOptions& criteria, bool treeSource, tabs::PanelTabSet::DestinationIdentity destinationOwner);
    void RecordCopyDestination(const tabs::PanelTabSet::DestinationIdentity& owner, const tabs::PanelLocation& location);
    PaneCompareDirsOptions compareDirs_;
    PaneFileListKept fileList_;
    std::vector<std::wstring> convertHistory_;
    std::optional<PaneCopyOptions> copyMoveOptions_;
    MenuBarMaker menuBarMaker_;
    std::vector<std::wstring> copyHistory_;
    bool confirmCreatePath_ = true;
    QtMainClientSpec::Archivers archivers_;
    int preferredPacker_ = -1;
    int preferredUnpacker_ = -1;
    bool OverwriteInfo(const std::wstring& path, std::wstring& info) const;
    void DirOverwriteInfo(const std::wstring& path, std::wstring& info) const;
    struct CopyRun;
    std::vector<std::weak_ptr<CopyRun>> copyRuns_;
    void CopyStep(std::shared_ptr<CopyRun> run);
    struct CopyBuild;
    std::shared_ptr<CopyBuild> build_;
    void BuildPlan(std::function<bool(const PaneCopyPlanHooks&)> plan, std::function<void(bool done, bool cancelled)> built);
    void ShowBuildWait();
    void AskCancelBuild();
    void AskFollowLink(std::shared_ptr<CopyBuild> job, const std::wstring& link);
    void AskListError(std::shared_ptr<CopyBuild> job, const std::wstring& folder, DWORD error);
    void AskBeforeRun(std::shared_ptr<CopyRun> run, size_t from);
    void StartRun(std::shared_ptr<CopyRun> run);
    bool SameVolume(const std::wstring& a, const std::wstring& b) const;
    DWORD ClearReadonlyMaskFor(const std::wstring& sourceFolder) const;
    void RemoveMovedSource(std::shared_ptr<CopyRun> run, const PaneCopyItem& item, std::function<void()> done);
    void AskFileCopy(std::shared_ptr<CopyRun> run, PaneFileCopy& copier, std::function<void(PaneFileCopyAnswer, bool)> answer);
    bool confirmFileOver_ = true;
    bool confirmSHFileOver_ = true;
    int useRecycleBin_ = 1;
    ConfigConfirmationsValues configConfirmations_;
    bool confirmFileDirDel_ = true;
    bool confirmSHFileDel_ = true;
    void AskRetryCancel(const std::wstring& title, const std::wstring& text, std::function<void(bool)> answered);
    void AskSkipSkipAllCancel(const std::wstring& title, const std::wstring& text, std::function<void(PaneCountAnswer)> answered);
    void CountFolderSize(int panel, const std::wstring& name, std::function<void(std::optional<std::uint64_t>)> counted);
    void CountItems(int panel, std::vector<PaneCountItem> items, PaneCountOptions options,
                    std::function<void(const PaneCountSizeWalk*)> counted, std::wstring folder = std::wstring());
    void OccupiedSpace(int panel);
    void CalculateDirSizes(int panel);
    void WriteCountedSizes(int panel, const PaneCountSizeWalk& walk, bool resort);
    void WriteFolderSizes(int panel, const std::vector<std::pair<std::wstring, std::uint64_t>>& sizes, bool resort);
    sally::archives::ArchiveSizes ArchiveSizesOf(int panel, const std::vector<std::wstring>& names) const;
    struct FolderCount;
    std::shared_ptr<FolderCount> count_;
    void RunCount();
    void CountStep(std::shared_ptr<FolderCount> job, PaneCountSizeWalk::State state);
    void AskCancelCount();
    void ShowCountWait(const std::shared_ptr<FolderCount>& job);
    bool confirmCreateDir_ = true;
    bool minBeepWhenDone_ = true;
    ConfigPanelsValues configPanels_;
    std::shared_ptr<ViewTemplates> views_;
    ConfigGeneralValues configGeneral_;
    ConfigHistoryValues configHistory_;
    ConfigRecycleValues configRecycle_;
    ConfigDrivesValues configDrives_;
    std::shared_ptr<const MaskGroup> recycleMasks_;
    void PanelsBehaviour();
    void PanelsSortOptions(PaneSortOptions& sort) const;
    void Beep();
    bool modalRename_ = false;
    bool undoInProgress_ = false;
    QPointer<QWidget> menuUndoTarget_;
    std::vector<std::wstring> newTemplates_;
#ifdef _WIN32
    std::shared_ptr<class QtShellMenu> newShellMenu_;
    std::vector<QtMenuPopupRow> ShellNewMenuRows();
    void ShellNewCommand(unsigned id);
#endif
    bool quickRenameWaits_[2] = {false, false};
    bool modalRefresh_[2] = {false, false};
    std::vector<std::wstring> quickRenameHistory_;
    bool CommitPanelsRename();
    std::function<bool(size_t)> shellShortcutConflicts_;
    std::function<void()> historyChanged_;
    std::function<void()> panelsChanged_;
    bool listed_[2] = {false, false};
    std::uint64_t listedVolume_[2] = {0, 0};
    bool VolumeGone(int panel) const;
    void ChangeToRescuePath(int panel);
    void Read(int panel, const std::wstring& path);
    void RefreshFreeSpace(int panel, const std::wstring& path, bool otherToo);
    void HideFreeSpace(int panel);
    void ShowWaitWindow(int panel);
    void HideWaitWindow(int panel);
    void AskStopReading(int panel);
    struct Reading
    {
        bool active = false;
        qint64 started = 0;
        int serial = 0;
        bool asking = false;
        std::shared_ptr<const QtPaneGeneration> deferred;
        QWidget* waitWindow = nullptr;
    };
    Reading reading_[2];
    bool suppressAutoRefresh_[2] = {false, false};
    bool automaticRefresh_[2] = {false, false};
    bool pollFolder_[2] = {false, false};
    qint64 polledStamp_[2] = {0, 0};
    QTimer* pollTimer_ = nullptr;
    static qint64 FolderStamp(const std::wstring& folder);
    void PollFolders();
    void Watch(int panel, bool add);
    bool failureBox_[2] = {false, false};
    QtMenuFontSpec envFont_;
    QtPanelColors panelColors_;
    void CreateBottomToolBar();
    void CreateCommandLine(const std::wstring& directory);
    void LinesMenu(int panel, const std::wstring& hotText, bool directoryLine, const QPoint& global);
    std::function<std::vector<QtMenuPopupRow>(unsigned)> hotPathRows_;
    std::function<bool(int, const std::wstring&)> assignHotPath_;
    std::function<bool(MainBarsMenuOwner, const QPoint&)> barsMenu_;
    std::wstring selectionMask_ = L"*.*";
    std::vector<std::wstring> selectHistory_;
    bool LeftActive() const { return panes_.Active() == panes_.First(); }
    bool activeResolved_ = false;
    int rebarHeight_ = 0;
    int panelsHeight_ = 0;
    double splitPosition_ = 0.5;
    double beforeZoomSplitPosition_ = 0.5;
    SplitLayout split_;
    bool dragging_ = false;
    int dragAnchorX_ = 0;
    int dragBarX_ = 0;
    double dragSplitPosition_ = 0.5;
    double splitAtDrag_ = 0.5;
    void CancelSplitDrag();
    std::function<void(const std::wstring&, const QPoint&)> splitTip_;
    std::function<void(bool left)> panelActivated_;
};
}
