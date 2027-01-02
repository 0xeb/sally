// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainClient.h"
#include "QtPanelTabStrip.h"
#include "QtFolderTreePane.h"
#include "QtSyncErrorPane.h"
#include "common/PanelDestination.h"
#include "common/PanelTabPairs.h"
#include "panel_item_commands.h"
#include "QtMainClientInternal.h"
#include "find/QtFindWindow.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtPluginHost.h"
#include "QtPanelIcons.h"
#include "QtDriveBar.h"
#include "../dialogs/QtMessageBox.h"
#include "../controls/QtFileDialogColumns.h"
#include <QDateTime>
#include <QFileInfo>
#include <QTimer>
#include "common/text/WindowsAnsiCodePages.h"
#ifdef _WIN32
#include "common/SalCodePage.h"
#endif
#include "common/lang/LanguageCatalog.h"
#include "common/ui/WaitWindowLayout.h"
#include "common/ui/NameDisplayText.h"
#include "common/ui/DialogPalette.h"
#include "../dialogs/QtWaitWindow.h"
#include "../dialogs/QtSelectMaskDialog.h"
#include "../dialogs/QtFilterDialog.h"
#include "../dialogs/QtChangeDirDialog.h"
#include "../dialogs/QtNetworkShareDialogs.h"
#include "../dialogs/QtPathSuggestions.h"
#include "../dialogs/QtCompareArgsDialog.h"
#include "../platform/QtShellIcons.h"
#include "common/IEnvironment.h"
#include "common/PaneFilterSetting.h"
#include "../dialogs/QtSelectionDialogs.h"
#include "../dialogs/QtQuickRenameDialog.h"
#include "../dialogs/QtCreateDirectoryDialog.h"
#include "../dialogs/QtEditNewFileDialog.h"
#include "common/EditNewFileName.h"
#include "common/ShellUndoPolicy.h"
#include "common/ui/SizeResultsText.h"
#include "../dialogs/QtChangeCaseDialog.h"
#include "../dialogs/QtConvertDialog.h"
#include "../dialogs/QtPackDialogs.h"
#include "common/PackNames.h"
#include "../dialogs/QtDriveInfoDialog.h"
#include "../dialogs/QtDisconnectDialog.h"
#include "../dialogs/QtSharesDialog.h"
#include "../platform/QtNetworkServices.h"
#include "../platform/QtNtfsServices.h"
#include "common/PlatformCapabilities.h"
#include "../dialogs/QtCompareDirsDialog.h"
#include "common/ArchiveEditStamps.h"
#include "../dialogs/QtArchiveUpdateDialog.h"
#include "../dialogs/QtFileListDialog.h"
#include "common/FileListOutput.h"
#include "common/FileListTextEncoding.h"
#include "common/PathFullName.h"
#include "common/PaneCompareDirs.h"
#ifdef _WIN32
#include "common/PathNameComparison.h"
#endif
#include "../dialogs/QtChangeAttrDialog.h"
#include "common/PaneChangeAttrs.h"
#include "common/ChangeAttrsMapping.h"
#include "common/PaneChangeCase.h"
#include "common/PaneConvert.h"
#include "common/PaneEmailFiles.h"
#include "../dialogs/QtSallyMessageBox.h"
#include "../dialogs/QtPrompt.h"
#include "../dialogs/QtCopyMoveDialog.h"
#include "common/NewDirectory.h"
#include "common/PaneDelete.h"
#include "common/PaneCopy.h"
#include "common/PaneCopyChecks.h"
#include "common/PaneFileCopy.h"
#include "common/OperationExecution.h"
#include "common/ui/CommandRecord.h"
#include "common/PaneCountSize.h"
#include "common/find/FindDialogSeed.h"
#include "lang/lang.rh"
#include "common/text/PluralExpander.h"
#include "../dialogs/QtOverwriteDialog.h"
#include "../dialogs/QtFileErrorDialog.h"
#include "../dialogs/QtSizeResultsDialog.h"
#include "../dialogs/QtSpeedLimitDialog.h"
#include "../dialogs/QtExitingDialog.h"
#include "../dialogs/QtProgressDialog.h"
#include "common/SpeedMeter.h"
#include "common/SpeedLimit.h"
#include "common/ui/ProgressDialogText.h"
#include "../platform/QtCommandShells.h"
#include "common/WindowsTerminalCatalog.h"
#include "resource.rh2"
#include "common/QuickRenameFlow.h"
#include <QEventLoop>
#include <QDrag>
#include <QFile>
#include <QDropEvent>
#include <QFileInfo>
#include <QCursor>
#include <QContextMenuEvent>
#include "common/PaneDragDrop.h"
#include "common/text/MaskGroup.h"
#include "common/ViewerAssociations.h"
#include "../viewer/QtViewerWindow.h"
#include "../app/QtMainMenuPopups.h"
#include "common/ConfigViewer.h"
#include "common/PaneFocus.h"
#include "common/CommandLineEdit.h"
#include "texts.rh2"
#include "QtMenuPopup.h"
#include "QtRightClick.h"
#include "common/ui/MainToolBarButtons.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <set>
#include <thread>
#include <QPointer>
#include <QColor>
#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QPainter>
#include <QProcess>
#include <QScreen>
#include <QShortcut>
#include <QScopedValueRollback>
#include <QTemporaryFile>
#include <QTimer>
#include <QWindow>
#include <QClipboard>
#include <QMimeData>
#include <QGuiApplication>
#include <QStyleHints>
#include <QElapsedTimer>
#include <QUrl>

#include "common/PackerConfig.h"
#include "common/ui/DriveBarSpec.h"

#include <algorithm>
#include <array>
#include <cwctype>
#include <utility>

const MaskFolds& Sally::UserMenuConditions::HostMaskFolds()
{
    static const MaskFolds folds = sally::qt::QtPlatformMaskFolds();
    return folds;
}

namespace sally::qt
{
namespace
{
    bool SameFile(const std::wstring& listed, const std::wstring& added)
    {
#ifdef _WIN32
        return FilesystemPathNamesEqual(listed, added, &QtPlatformFileSystem());
#else
        return listed == added;
#endif
    }

    std::uint32_t Ticks()
    {
        static const QElapsedTimer started = []
        {
            QElapsedTimer t;
            t.start();
            return t;
        }();
        return static_cast<std::uint32_t>(started.elapsed());
    }

    unsigned TabKeyCommand(const QKeyEvent& event)
    {
        const auto held = event.modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
        const int key = event.key();
        if (held == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_E)
            return CM_TAB_TREE;
        if (held == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_T)
            return CM_TAB_NEW;
        if (held == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_W)
            return CM_TAB_CLOSE;
        if ((key == Qt::Key_Tab || key == Qt::Key_Backtab) && (held & Qt::ControlModifier) && !(held & Qt::AltModifier))
            return (held & Qt::ShiftModifier) || key == Qt::Key_Backtab ? CM_TAB_PREV : CM_TAB_NEXT;
        if (held == (Qt::AltModifier | Qt::ShiftModifier) && (key == Qt::Key_Left || key == Qt::Key_Right))
            return key == Qt::Key_Left ? CM_TAB_PREV : CM_TAB_NEXT;
        return 0;
    }

    unsigned ClipboardNameCommand(const QKeyEvent& event)
    {
        if (event.key() != Qt::Key_Insert)
            return 0;
        const auto held = event.modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
        if (held == Qt::AltModifier)
            return CM_CLIPCOPYFULLNAME;
        if (held == (Qt::AltModifier | Qt::ShiftModifier))
            return CM_CLIPCOPYNAME;
        if (held == (Qt::ControlModifier | Qt::AltModifier))
            return CM_CLIPCOPYFULLPATH;
        if (held == (Qt::ControlModifier | Qt::ShiftModifier))
            return CM_CLIPCOPYUNCNAME;
        return 0;
    }
}

namespace
{
bool PathAtOrInside(PathFlavor flavor, const std::wstring& path, const std::wstring& folder)
{
    if (folder.empty())
        return false;
    const std::wstring a = PathTrimTrailingSeparators(flavor, path), b = PathTrimTrailingSeparators(flavor, folder);
    return QtPlatformPathsEqual(a, b) || (a.size() > b.size() && QtPlatformPathsEqual(a.substr(0, b.size()), b) &&
                                          (b.back() == PathSeparator(flavor) || a[b.size()] == PathSeparator(flavor)));
}

QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

std::wstring FormatPathError(const std::wstring& format, const std::wstring& path, const std::wstring& error)
{
    std::wstring out;
    int arg = 0;
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'%' && i + 1 < format.size() && format[i + 1] == L's' && arg < 2)
        {
            out += arg++ == 0 ? path : error;
            i++;
        }
        else
            out += format[i];
    }
    return out;
}
}

QtMainClient::QtMainClient(const QtMainClientSpec& spec, const MainFramePaletteColors& palette, bool dark,
                           const QtPanelColors& panelColors, QWidget* parent)
    : QWidget(parent),
      spec_(spec),
      palette_(palette),
      dark_(dark),
      splitPosition_(ClampSplitPosition(spec.splitPosition)),
      beforeZoomSplitPosition_(ClampSplitPosition(spec.beforeZoomSplitPosition)),
      workDirectories_([](const std::wstring& a, const std::wstring& b) { return QtPlatformPathsEqual(a, b); })
{
    createDirHistory_ = spec.memory.createDirHistory;
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive) skipPluginActivateRefresh_ = false;
    });
    editNewHistory_ = spec.memory.editNewHistory;
    useEditNewDefault_ = spec.memory.useEditNewDefault;
    editNewDefault_ = spec.memory.editNewDefault;
    copyHistory_ = spec.memory.copyHistory;
    compareDirs_ = spec.memory.compareDirs;
    fileList_ = spec.memory.fileList;
    convertHistory_ = spec.memory.convertHistory;
    copyMoveOptions_ = spec.memory.copyMoveDefaults;
    quickRenameHistory_ = spec.memory.quickRenameHistory;
    selectHistory_ = spec.memory.selectHistory;
    filterHistory_ = spec.memory.filterHistory;
    findKept_ = std::make_shared<QtFindKept>(spec.memory.find);
    changeDirHistory_ = spec.memory.changeDirHistory;
    commandHistory_ = spec.memory.commandHistory;
    for (const auto& [name, path] : spec.memory.defaultDirectories)
        volumeFolders_.Restore(name, path);
    if (commandHistory_.size() > static_cast<size_t>(CommandLineHistorySize))
        commandHistory_.resize(static_cast<size_t>(CommandLineHistorySize));
    editPermanent_ = spec.commandLine.visible;
    filters_[0] = spec.filters[0];
    filters_[1] = spec.filters[1];
    setMouseTracking(true);
    envFont_ = panelColors.envFont;
    panelColors_ = panelColors;
    left_ = new QtPanel(spec.panel, panelColors, spec.accessible.leftPanel, spec.accessible, this);
    right_ = new QtPanel(spec.rightPanel, panelColors, spec.accessible.rightPanel, spec.accessible, this);
    left_->setObjectName("leftPanel");
    right_->setObjectName("rightPanel");
    alwaysShowTabs_ = spec.showTabs;
    BindTabStrip(0);
    BindTabStrip(1);
    if (!spec.leftPanelActive)
        panes_ = panes_.Activated(panes_.Last());
    left_->DirectoryLine()->SetContent(spec.directoryLine);
    left_->ItemsBox()->SetPressed([this] { FocusPanel(true); });
    left_->ItemsBox()->SetQuickRenameSelectAll(spec.quickRenameSelectAll);
    minBeepWhenDone_ = spec.minBeepWhenDone;
    configPanels_ = spec.panels;
    configGeneral_ = spec.general;
    configHistory_ = spec.history;
    ApplyConfigRecycle(spec.recycle);
    configDrives_ = spec.drives;
    ApplyConfigConfirmations(spec.confirmations);
    archivers_ = spec.archivers;
    workDirectories_.Load(spec.workingDirectories);
    PanelsBehaviour();
    right_->ItemsBox()->SetQuickRenameSelectAll(spec.quickRenameSelectAll);
    right_->ItemsBox()->SetPressed([this] { FocusPanel(false); });
    left_->DirectoryLine()->SetPressed([this] {
        CancelPanelsUI();
        if (!LeftActive())
            ChangePanel();
    });
    left_->DirectoryLine()->SetZoomClicked([this] { ToggleZoom(true); });
    right_->DirectoryLine()->SetZoomClicked([this] { ToggleZoom(false); });
    left_->DirectoryLine()->SetSizeClicked([this] { DriveInfo(0); });
    right_->DirectoryLine()->SetSizeClicked([this] { DriveInfo(1); });
    right_->DirectoryLine()->SetPressed([this] {
        CancelPanelsUI();
        if (LeftActive())
            ChangePanel();
    });
    left_->ItemsBox()->HeaderLine()->SetColumns(spec.header);
    right_->ItemsBox()->HeaderLine()->SetColumns(spec.rightHeader);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, [this] { ClipboardChanged(); });
    for (int side = 0; side < 2; side++)
        (side == 0 ? left_ : right_)->ItemsBox()->SetContextMenuRequested([this, side](int row, const QPoint& global) {
            ContextMenu(side, row >= 0, global);
        });
    for (int side = 0; side < 2; side++)
    {
        QtPanel* panel = side == 0 ? left_ : right_;
        panel->ItemsBox()->SetDragStart([this, side](Qt::MouseButton button) { StartDrag(side, button); });
        panel->ItemsBox()->SetDropHooks([this, side](QDropEvent* event, int row, bool drop) { PanelDragOver(side, event, row, drop); },
                                        {});
        panel->DirectoryLine()->SetDrop([this, side](const QMimeData* data, bool drop) { return DirectoryLineDrop(side, data, drop); });
    }
    setProperty("fileDragging", false);
    setProperty("dragResult", QString());
    left_->ItemsBox()->HeaderLine()->SetContextMenu([this](int column, const QPoint& at) { HeaderMenu(0, column, at); });
    right_->ItemsBox()->HeaderLine()->SetContextMenu([this](int column, const QPoint& at) { HeaderMenu(1, column, at); });
    left_->ItemsBox()->SetColumns(spec.header);
    right_->ItemsBox()->SetColumns(spec.rightHeader);
    views_ = std::make_shared<ViewTemplates>(spec.views);
    left_->ItemsBox()->SetViewTemplates(views_, true, spec.columnLabels);
    right_->ItemsBox()->SetViewTemplates(views_, false, spec.columnLabels);
    if (spec.viewsStored)
    {
        left_->ItemsBox()->ReloadViewColumns();
        right_->ItemsBox()->ReloadViewColumns();
    }
    if (spec.liveListing)
    {
        for (int panel = 0; panel < 2; panel++)
        {
            QtPanel* const owner = panel == 0 ? left_ : right_;
            QtPanelItemsBox* box = owner->ItemsBox();
            listers_[panel] = std::make_unique<QtPaneLister>(
                QtPlatformFileSystem(),
                [this, panel](std::shared_ptr<const QtPaneGeneration> rows) { Delivered(panel, std::move(rows)); });
            livePaths_[panel] = panel == 1 && !spec.rightLivePath.empty() ? spec.rightLivePath : spec.livePath;
            if (!startupTab_[panel])
                owner->TabStrip()->tabs.ActiveTab().Primary = livePaths_[panel];
            owner->RefreshTabStrip(alwaysShowTabs_);
            owner->SetLiveInformation(Text(IDS_NOFILESFOUND));
            topIndexMemory_[panel] = std::make_unique<PaneTopIndexMemory>(NativePathFlavor(), QtPlatformPathsEqual);
            owner->DirectoryLine()->SetSegmentClicked([this, panel](const std::wstring& path) {
                if (pluginFs_[panel])
                {
                    OnPluginFs(panel, [this, panel, path](QtPluginHost& host, const PluginFsPanel& fs) {
                        std::wstring whole = path;
                        host.FsCompletePathPart(fs.fs, whole);
                        ChangeDirTo(panel, whole, false);
                    });
                    return;
                }
                if (failureBox_[panel] || WaitForRead(panel, [this, panel, path]() { ChangePath(panel, path, PathChange()); }))
                    return;
                ChangePath(panel, path, PathChange());
            });
            owner->DirectoryLine()->SetHiddenClicked([this, panel] { OpenStopFilterMenu(panel); });
            owner->DirectoryLine()->SetChangeDirectory([this] { QtPostMenuCommand(CM_ACTIVE_CHANGEDIR); });
            box->SetOpened([this, panel](int row) { OpenRow(panel, row); });
            box->SetEmptyPressed([this, panel] {
                if (!archive_[panel])
                    RefreshPanel(panel);
            });
            box->SetPropertiesAsked([this, panel] { ShowProperties(panel); });
            box->SetQuickRename(
                [this, panel](int row, const std::wstring& typed, QtPanelItemsBox::RenameDone done) {
                    CommitQuickRename(panel, row, typed, std::move(done));
                },
                [this, panel] { return listers_[panel] != nullptr && !pending_[panel].active && !failureBox_[panel]; },
                [this](bool editing) {
                    if (notifier_ == nullptr)
                        return;
                    if (editing)
                        notifier_->SuspendNotifications();
                    else
                        notifier_->ResumeNotifications();
                });
            box->SetPressedForRename([this] { return CommitPanelsRename(); });
            box->SetRenameElsewhere([this, panel, box](int row) {
                return !renameAsked_ && PluginRenames(panel, row, [this, box, row] {
                    QScopedValueRollback<bool> asked(renameAsked_, true);
                    box->BeginQuickRename(row);
                });
            });
            box->SetCountFolder([this, panel](const std::wstring& name, QtPanelItemsBox::FolderCounted counted) {
                CountFolderSize(panel, name, std::move(counted));
            });
            PaneSortOptions sort;
            sort.type = static_cast<CSortType>(spec.sortTypes[panel]);
            sort.reverse = spec.reverseSorts[panel];
            sort.collation.LocaleCompare = QtPlatformLocaleCompare();
            PanelsSortOptions(sort);
            box->SetSort(sort);
            listers_[panel]->SetSortOptions(sort);
            box->SetSortChanged([this, panel](const PaneSortOptions& order) {
                if (listers_[panel] != nullptr)
                    listers_[panel]->SetSortOptions(order);
            });
            PaneCellFormats formats = QtPlatformCellFormats(spec.dirColumnText, spec.invalidDateText, {spec.datePicture, spec.timePicture, spec.amDesignator, spec.pmDesignator});
            formats.sizeUnits = spec.sizeUnits;
            freeSpaceFormats_ = formats;
            listers_[panel]->SetCellFormats(formats);
            listers_[panel]->SetTypeNames(spec.typeNames);
            box->SetThousandsSeparator(formats.thousands);
            box->SetCellFormats(formats);
            PaneFilterOptions filter;
            filter.maskFolds = QtPlatformMaskFolds();
            filter.mask = PaneFilterMask(filters_[panel]);
            filter.hideHiddenAndSystem = configPanels_.hideHiddenSystem;
            listers_[panel]->SetFilterOptions(filter);
            listers_[panel]->SetFilesOnly(!owner->TabStrip()->tabs.ActiveTab().ShowFolders);
            box->SetThumbnailSize(spec.thumbnailSize);
            box->SetThumbnailSizeAsked([this](int size) {
                for (QtPanel* p : {LeftPanel(), RightPanel()})
                    p->ItemsBox()->SetThumbnailSize(size);
            });
            box->SetThumbnailLoaders(
                [this, panel](const std::wstring& name) {
                    QtPluginHost* host = PluginHost();
                    return host != nullptr && !archive_[panel] && !pluginFs_[panel] && host->ThumbnailLoaderTakes(name);
                },
                [this](const std::wstring& directory, const QtPanelIconReader::Entry& entry, int size, bool fast,
                       QtPanelIconReader::Thumbnail& thumbnail) {
                    QtPluginHost* host = PluginHost();
                    if (host == nullptr)
                        return false;
                    const bool slash = directory.find(L'\\') == std::wstring::npos && directory.find(L'/') != std::wstring::npos;
                    std::wstring path = directory;
                    if (!path.empty() && path.back() != L'\\' && path.back() != L'/')
                        path += slash ? L'/' : L'\\';
                    path += entry.name;
                    ThumbnailMakerCore maker;
                    if (!host->LoadThumbnail(path, entry.name, size, fast, maker, [] { return false; }))
                        return false;
                    thumbnail.width = maker.Width();
                    thumbnail.height = maker.Height();
                    thumbnail.pixels.assign(maker.Pixels(), maker.Pixels() + static_cast<size_t>(maker.Width()) * maker.Height());
                    thumbnail.onlyPreview = maker.OnlyPreview();
                    return true;
                });
            box->SetViewTemplate(views_->Chosen(spec.viewTemplates[panel]));
            Read(panel, livePaths_[panel]);
        }
        notifier_ = QtPlatformChangeNotifier(
            [](void* context, ChangeWatchOwner owner) {
                auto* self = static_cast<QtMainClient*>(context);
                const int panel = owner == &self->listers_[1] ? 1 : 0;
                QMetaObject::invokeMethod(
                    self,
                    [self, panel] {
                        self->NoteChange(panel);
                        const int other = 1 - panel;
                        if (!self->livePaths_[other].empty() &&
                            QtPlatformPathsEqual(self->livePaths_[other], self->livePaths_[panel]))
                            self->NoteChange(other);
                    },
                    Qt::QueuedConnection);
            },
            this);
        for (int panel = 0; panel < 2; panel++)
            Watch(panel, true);
        qApp->installEventFilter(this);
        auto* storeSelection = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F5), this);
        storeSelection->setContext(Qt::WindowShortcut);
        QObject::connect(storeSelection, &QShortcut::activated, this, [this]() { StoreSelection(); });
        auto* restoreSelection = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F6), this);
        restoreSelection->setContext(Qt::WindowShortcut);
        QObject::connect(restoreSelection, &QShortcut::activated, this, [this]() { RestoreSelection(); });
        for (const auto& [sequence, command] : {std::pair<QKeySequence, unsigned>{QKeySequence(Qt::CTRL | Qt::Key_F11), CM_ACTIVEZOOMPANEL},
                                                {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F11), CM_FULLSCREEN},
                                                {QKeySequence(Qt::SHIFT | Qt::Key_Escape), CM_MINIMIZE},
                                                {QKeySequence(Qt::CTRL | Qt::Key_U), CM_SWAPPANELS},
                                                {QKeySequence(Qt::CTRL | Qt::Key_W), CM_RESELECT}})
        {
            auto* shortcut = new QShortcut(sequence, this);
            shortcut->setContext(Qt::WindowShortcut);
            QObject::connect(shortcut, &QShortcut::activated, this, [this, id = command]() {
                CancelPanelsUI();
                if (id == CM_SWAPPANELS)
                    QtPostMenuCommand(id);
                else
                    NavigationCommand(id);
            });
        }
        auto* smartMode = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_N), this);
        smartMode->setContext(Qt::WindowShortcut);
        QObject::connect(smartMode, &QShortcut::activated, this, [this]() {
            CancelPanelsUI();
            QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
            if (box->DetailedView())
                box->ToggleSmartMode();
        });
        auto* toggleHidden = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_H), this);
        toggleHidden->setContext(Qt::WindowShortcut);
        QObject::connect(toggleHidden, &QShortcut::activated, this, [this]() { ToggleHiddenFiles(); });
    }
    else
    {
        firstRead_[0] = firstRead_[1] = false;
        const auto rows = std::make_shared<const QtPaneGeneration>(GenerationFromRows(spec.files));
        left_->ItemsBox()->SetGeneration(rows);
        right_->ItemsBox()->SetGeneration(rows);
    }
    const std::pair<int, unsigned> sortKeys[] = {
        {Qt::Key_F3, CM_ACTIVENAME}, {Qt::Key_F4, CM_ACTIVEEXT}, {Qt::Key_F5, CM_ACTIVETIME}, {Qt::Key_F6, CM_ACTIVESIZE}};
    for (const auto& [key, command] : sortKeys)
    {
        auto* sortKey = new QShortcut(QKeySequence(Qt::CTRL | key), this);
        sortKey->setContext(Qt::WindowShortcut);
        QObject::connect(sortKey, &QShortcut::activated, this, [this, command = command]() { NavigationCommand(command); });
    }
    auto* changeDirKey = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F7), this);
    changeDirKey->setContext(Qt::WindowShortcut);
    QObject::connect(changeDirKey, &QShortcut::activated, this, [this]() { ChangeDirectory(ActivePanel()); });
    if (spec.liveListing)
    {
        auto* activeFolderKey = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F3), this);
        activeFolderKey->setContext(Qt::WindowShortcut);
        QObject::connect(activeFolderKey, &QShortcut::activated, this, [this]() { OpenActiveFolder(ActivePanel()); });
    }
    auto* filterKey = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_F12), this);
    filterKey->setContext(Qt::WindowShortcut);
    QObject::connect(filterKey, &QShortcut::activated, this, [this]() { ChangeFilter(ActivePanel()); });
    for (const QKeySequence& keys : {QKeySequence(Qt::CTRL | Qt::Key_R), QKeySequence(Qt::CTRL | Qt::Key_F9)})
    {
        auto* refresh = new QShortcut(keys, this);
        refresh->setContext(Qt::WindowShortcut);
        QObject::connect(refresh, &QShortcut::activated, this, [this]() { ExplicitRefresh(ActivePanel()); });
    }
    right_->DirectoryLine()->SetContent(spec.rightDirectoryLine.textAssigned ? spec.rightDirectoryLine : spec.directoryLine);
    for (int panel = 0; panel < 2; panel++)
        if (listers_[panel] != nullptr && filters_[panel].enabled)
            ShowLinePath(panel);
    for (int panel = 0; panel < 2; panel++)
        RefreshFreeSpace(panel, DiskFolder(panel), false);
    for (size_t panel = 0; panel < 2 && !spec.files.info.empty(); panel++)
        (panel == 0 ? left_ : right_)->SetInformation(spec.files.info[std::min(panel, spec.files.info.size() - 1)], true);
    spec_.bottomToolBarHeight = 0;
    if (spec.bottomBar.visible)
        CreateBottomToolBar();
    spec_.editLineHeight = 0;
    if (spec.commandLine.visible)
    {
        const QtDirectoryLineContent& active =
            !spec.leftPanelActive && spec.rightDirectoryLine.textAssigned ? spec.rightDirectoryLine : spec.directoryLine;
        CreateCommandLine(active.textAssigned ? active.text : std::wstring());
    }
    if (spec.commandLine.focused)
        QTimer::singleShot(0, this, [this] { EditLine(); });
    for (int panel = 0; panel < 2; panel++)
    {
        QtPanel* owner = panel == 0 ? left_ : right_;
        new QtRightClick(owner->DirectoryLine(), [this, panel, owner](const QPoint& local, const QPoint& global) {
            if (owner->DirectoryLine()->DriveButton()->geometry().contains(local))
                return false;
            LinesMenu(panel, owner->DirectoryLine()->HotTextAt(local), true, global);
            return true;
        });
        new QtRightClick(owner->StatusLine(), [this, panel, owner](const QPoint&, const QPoint& global) {
            LinesMenu(panel, owner->StatusLine()->HotText(), false, global);
            return true;
        });
    }
    UpdateDirectoryLines();
}

void QtMainClient::CreateBottomToolBar()
{
    bottomBar_ = new QtBottomToolBar(spec_.bottomBar, panelColors_.bottomBar, panelColors_.envFont, spec_.accessible, this);
    bottomBar_->setObjectName("bottomToolBar");
    new QtRightClick(bottomBar_, [this](const QPoint&, const QPoint& global) {
        return barsMenu_ && barsMenu_(MainBarsMenuOwner::BottomToolBar, global);
    });
    bottomBar_->SetCommand([this](int button) {
        if (button == TBBE_QUICK_RENAME)
            QuickRename();
        else if (button == TBBE_FILTER)
            ChangeFilter(ActivePanel());
        else if (const CommandRecord command = ToolBarButtonRecordOf(button).active; command.Exists())
            QtPostMenuCommand(command.id);
    });
    spec_.bottomToolBarHeight = bottomBar_->NeededHeight();
}

void QtMainClient::CreateCommandLine(const std::wstring& directory)
{
    commandLine_ = new QtCommandLine(directory, spec_.commandLine.comboButtonFile, panelColors_.commandLine,
                                     panelColors_.envFont, panelColors_.vScrollWidth, CommandLineHost(), this);
    commandLine_->setObjectName("commandLine");
    commandLine_->SetDrop([this](const QMimeData* data, bool alt, std::wstring& text) { return CommandLineDrop(data, alt, text); });
    commandLine_->SetLimit(QtPlatformCommandShells().CommandLineLimit());
    commandLine_->SetHistory(spec_.commandLine.enableHistory ? commandHistory_ : std::vector<std::wstring>());
    QtCommandLine* line = commandLine_;
    new QtRightClick(commandLine_, [this, line](const QPoint& local, const QPoint& global) {
        return !line->InEdit(local) && barsMenu_ && barsMenu_(MainBarsMenuOwner::CommandLine, global);
    });
    spec_.editLineHeight = commandLine_->NeededHeight() + 1;
}

void QtMainClient::SetBottomToolBarVisible(bool visible)
{
    if (visible == (bottomBar_ != nullptr))
        return;
    if (visible)
    {
        CreateBottomToolBar();
        bottomBar_->show();
    }
    else
    {
        delete bottomBar_;
        bottomBar_ = nullptr;
        spec_.bottomToolBarHeight = 0;
    }
    LayoutWindows();
}

void QtMainClient::SetCommandLinePermanent(bool permanent, bool focus)
{
    editPermanent_ = permanent;
    if (commandLine_ != nullptr && !permanent)
        HideCommandLine(false, true);
    else if (commandLine_ == nullptr && permanent)
        ShowCommandLine(focus);
}

void QtMainClient::ShowCommandLine(bool focus)
{
    if (commandLine_ != nullptr)
        return;
    CreateCommandLine(PanelPath(LeftActive()));
    LayoutWindows();
    if (!lastText_.empty())
        commandLine_->SetText(lastText_, lastSelStart_, lastSelEnd_);
    commandLine_->show();
    SyncCommandLine();
    if (focus)
        commandLine_->TakeFocus();
}

void QtMainClient::HideCommandLine(bool storeContent, bool focusPanel)
{
    if (commandLine_ == nullptr)
        return;
    if (storeContent)
    {
        lastText_ = commandLine_->Text();
        lastSelStart_ = commandLine_->SelectionStart();
        lastSelEnd_ = commandLine_->SelectionEnd();
    }
    QtCommandLine* line = commandLine_;
    commandLine_ = nullptr;
    spec_.editLineHeight = 0;
    if (line->hasFocus())
        line->clearFocus();
    line->hide();
    line->deleteLater();
    if (focusPanel)
        LeaveEditMode();
    LayoutWindows();
}

void QtMainClient::SyncCommandLine()
{
    if (commandLine_ == nullptr)
        return;
    const int active = ActivePanel();
    const bool enabled = !archive_[active] && (!pluginFs_[active] || (pluginFs_[active]->services & PaneFsCommandLine) != 0);
    if (!enabled && commandLine_->hasFocus())
        FocusPanel(LeftActive());
    commandLine_->setEnabled(enabled);
    commandLine_->SetDirectory(enabled ? PanelPath(LeftActive()) : std::wstring());
}

void QtMainClient::EditLine()
{
    if (commandLine_ != nullptr && !commandLine_->isEnabled())
        return;
    if (commandLine_ != nullptr)
        commandLine_->TakeFocus();
    else
        ShowCommandLine(true);
}

std::wstring QtMainClient::CommandLineItemName(bool shortName) const
{
    if (TreeActive())
    {
        std::wstring path = TreeFolderPath();
        if (path.empty() || PathIsRoot(NativePathFlavor(), path))
            return {};
        return PathLeaf(NativePathFlavor(), path);
    }
    const QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
    const int caret = box->Caret();
    if (caret < 0 || caret >= box->Model().RowCount())
        return {};
    const PaneRowValue& row = box->Model().Row(caret);
    return shortName && !row.dosName.empty() ? row.dosName : row.name;
}

void QtMainClient::InsertIntoCommandLine(unsigned id)
{
    const bool shortForm = id == CM_COMMAND_INSERT_SHORT_NAME || id >= CM_COMMAND_INSERT_LEFT_SHORT_PATH;
    const Qt::Key key = id == CM_COMMAND_INSERT_NAME || id == CM_COMMAND_INSERT_SHORT_NAME              ? Qt::Key_Return
                        : id == CM_COMMAND_INSERT_LEFT_PATH || id == CM_COMMAND_INSERT_LEFT_SHORT_PATH   ? Qt::Key_BracketLeft
                        : id == CM_COMMAND_INSERT_RIGHT_PATH || id == CM_COMMAND_INSERT_RIGHT_SHORT_PATH ? Qt::Key_BracketRight
                                                                                                         : Qt::Key_Space;
    if (!editMode_)
        EditLine();
    if (commandLine_ == nullptr || !commandLine_->isEnabled())
        return;
    QKeyEvent event(QEvent::KeyPress, key, shortForm ? Qt::ControlModifier | Qt::ShiftModifier : Qt::KeyboardModifiers(Qt::ControlModifier));
    commandLine_->Key(&event);
}

void QtMainClient::EnterEditMode()
{
    CancelPanelsUI();
    editMode_ = true;
    UpdateDirectoryLines();
}

void QtMainClient::LeaveEditMode()
{
    if (!editMode_)
        return;
    editMode_ = false;
    if (commandLine_ != nullptr && commandLine_->hasFocus())
        commandLine_->clearFocus();
    if (!editPermanent_)
        HideCommandLine(true, false);
    UpdateDirectoryLines();
}

QtCommandLineHost QtMainClient::CommandLineHost()
{
    QtCommandLineHost host;
    host.run = [this](const std::wstring& line, bool alt) { RunCommandLine(line, alt); };
    host.panelKey = [this](QKeyEvent* event) { return PanelKey(event); };
    host.shellShortcut = [this](QKeyEvent* event)
    { return !undoInProgress_ && ShellShortcutKey(*event); };
    host.accelerator = [this](QKeyEvent* event) { return acceleratorKey_ ? acceleratorKey_(event) : PanelKey(event); };
    host.focusPanel = [this] { FocusPanel(LeftActive()); };
    host.changePanel = [this] { ChangePanel(); };
    host.focused = [this] { EnterEditMode(); };
    host.selectUnselect = [this](bool select) { SelectUnselect(select); };
    host.focusedName = [this](bool shortName) { return CommandLineItemName(shortName); };
    host.panelPath = [this](int which, bool shortPath) {
        const bool left = which == 0 || (which == 2 && LeftActive());
        std::wstring path = PanelPath(left);
        const auto* panel = left ? left_ : right_;
        if (panel->TreePane() != nullptr && panel->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree)
            if (const std::wstring folder = panel->TreePane()->ActionPath(false); !folder.empty())
                path = folder;
        if (path.empty())
            return path;
        const PathFlavor flavor = livePaths_[left ? 0 : 1].empty() ? PathFlavor::Windows : NativePathFlavor();
        if (shortPath)
        {
            const sally::usermenu::Environment environment = QtPlatformUserMenuEnvironment();
            if (environment.shortPath)
            {
                const std::wstring shortened = environment.shortPath(path);
                if (!shortened.empty())
                    path = shortened;
            }
        }
        return CommandLineInsertedPath(flavor, path);
    };
    return host;
}

void QtMainClient::OpenDirectoryMenu(const QRect& button, bool keyboard, std::function<void(unsigned)> chosen)
{
    if (!openDropMenu_)
    {
        chosen(0);
        return;
    }
    std::vector<QtMenuPopupRow> rows;
    QtMenuPopupRow separator;
    separator.separator = true;
    for (const auto& [command, text] : {std::pair<unsigned, std::uint32_t>{ChangeDirMenuBrowse, IDS_PATHMENU_BROWSE},
                                        {0, 0},
                                        {ChangeDirMenuLeft, IDS_PATHMENU_LEFT},
                                        {ChangeDirMenuRight, IDS_PATHMENU_RIGHT}})
    {
        if (command == 0)
        {
            rows.push_back(separator);
            continue;
        }
        QtMenuPopupRow row;
        row.text = Text(text);
        row.id = command;
        rows.push_back(row);
    }
    if (directoryHotPathRows_)
    {
        const std::vector<QtMenuPopupRow> hotPaths = directoryHotPathRows_(ChangeDirMenuHotPath);
        if (!hotPaths.empty())
        {
            rows.push_back(separator);
            rows.insert(rows.end(), hotPaths.begin(), hotPaths.end());
        }
    }
    openDropMenu_(rows, QRect(button.right() + 1, button.top(), 0, 0), keyboard, std::move(chosen));
}

bool QtMainClient::DirectoryMenuPath(unsigned command, const std::wstring& caption, const std::wstring& text, std::wstring& path)
{
    if (command == ChangeDirMenuBrowse)
        return QtPlatformPickFolder(static_cast<std::uintptr_t>(window()->winId()), caption, Text(IDS_BROWSETARGETDIRECTORY), text,
                                    path);
    if (command == ChangeDirMenuLeft || command == ChangeDirMenuRight)
        path = GeneralPath(command == ChangeDirMenuLeft ? 0 : 1);
    else if (command >= ChangeDirMenuHotPath && command <= ChangeDirMenuHotPathLast && directoryHotPath_)
        path = directoryHotPath_(static_cast<int>(command - ChangeDirMenuHotPath));
    return !path.empty();
}

void QtMainClient::BrowseFolder(QWidget* owner, const std::wstring& caption, const std::wstring& text,
                                std::function<void(const std::wstring&)> chosen)
{
    QString start = QString::fromStdWString(text);
    const QFileInfo named(start);
    if (!named.isDir() && (named.fileName().contains(QLatin1Char('*')) || named.fileName().contains(QLatin1Char('?'))))
        start = named.path();
    auto* chooser = new QFileDialog(owner, QString::fromStdWString(caption), start);
    QtFitFileDialogColumns(chooser);
    chooser->setObjectName(QStringLiteral("pickFolder"));
    chooser->setAttribute(Qt::WA_DeleteOnClose);
    chooser->setFileMode(QFileDialog::Directory);
    chooser->setOption(QFileDialog::ShowDirsOnly, true);
    QPointer<QWidget> back(owner);
    connect(chooser, &QFileDialog::finished, owner, [back](int) {
        if (back != nullptr)
            back->activateWindow();
    });
    connect(chooser, &QFileDialog::fileSelected, owner, [chosen](const QString& folder) {
        chosen(QDir::cleanPath(folder).toStdWString());
    });
    chooser->open();
}

void QtMainClient::RunCommandLine(const std::wstring& line, bool alt)
{
    const int panel = ActivePanel();
    if (pluginFs_[panel])
    {
        const PluginFsPanel fsPanel = *pluginFs_[panel];
        QtPluginHost* host = PluginHost();
        if (host != nullptr && (host->FsServices(fsPanel.fs) & PaneFsCommandLine) != 0)
        {
            QTimer::singleShot(0, this, [this, panel, fsPanel, line] {
            if (!pluginFs_[panel] || pluginFs_[panel]->fs != fsPanel.fs) return;
            auto* host = PluginHost(); if (!host) return;
            std::wstring cmd = line;
            int selFrom = 0, selTo = 0;
            if (host->FsExecuteCommandLine(fsPanel.fs, cmd, selFrom, selTo))
            {
                if (commandLine_ != nullptr)
                {
                    if (spec_.commandLine.enableHistory)
                    {
                        CommandLineHistoryAdd(commandHistory_, line);
                        commandLine_->SetHistory(commandHistory_);
                    }
                    commandLine_->SetText(cmd, selFrom, selTo);
                }
                RefreshPanel(panel);
            }
            });
        }
        return;
    }
    if (CommandLineIsChangeDirAttempt(line) && confirmChangeDirTC_ && spec_.catalog != nullptr)
    {
        QtSallyMessageBoxSpec box;
        box.title = Text(IDS_INFOTITLE);
        box.text = Text(IDS_CHANGEDIR_TC_HINT);
        box.icon = QtSystemIcon::Asterisk;
        box.checkText = Text(IDS_DONTSHOWAGAIN2);
        box.hint = true;
        box.checked = !confirmChangeDirTC_;
        QtSallyMessageBox::Start(*spec_.catalog, box, QtControls(), window(),
                                 [this, panel, line, alt](int, bool checked) {
                                     confirmChangeDirTC_ = !checked;
                                     LaunchCommandLine(panel, line, alt);
                                 },
                                 [this](const QPoint& at, const std::wstring& text) {
                                     if (showHint_)
                                         showHint_(this, at, text);
                                 });
        return;
    }
    LaunchCommandLine(panel, line, alt);
}

void QtMainClient::LaunchCommandLine(int panel, const std::wstring& line, bool alt)
{
    if (listers_[panel] != nullptr)
        workDirectories_.Worked(panel);
    QtCommandShells& shells = QtPlatformCommandShells();
    DWORD error = 0;
    const bool keepOpen = CommandLineKeepShellOpen(spec_.commandLine.closeShell, alt);
    if (!shells.RunCommandLine(line, CommandShellFolder(listers_[panel] != nullptr, ShellPanelPath(panel)), keepOpen,
                               Text(IDS_COMMANDSHELL), error))
    {
        QtMessageBox::Start(Text(IDS_ERROREXECCMDLINE),
                            error == ERROR_FILENAME_EXCED_RANGE ? Text(IDS_TOOLONGPATH) : QtPlatformErrorText(error),
                            QtSystemIcon::Exclamation, QtControls(), window(), [](int) {});
        return;
    }
    if (spec_.commandLine.enableHistory)
        CommandLineHistoryAdd(commandHistory_, line);
    if (commandLine_ != nullptr)
    {
        commandLine_->SetHistory(spec_.commandLine.enableHistory ? commandHistory_ : std::vector<std::wstring>());
        commandLine_->SetText(std::wstring(), 0, 0);
    }
}

PanelLines QtMainClient::PanelLinesOf(int panel) const
{
    return (panel == 0 ? left_ : right_)->Lines();
}

bool QtMainClient::PanelDetailed(int panel) const
{
    return (panel == 0 ? left_ : right_)->ItemsBox()->DetailedView();
}

bool QtMainClient::PanelLinesCommand(unsigned id)
{
    const int panel = PanelLinesCommandPanel(id);
    if (panel < 0)
        return false;
    CancelPanelsUI();
    PanelLines lines = PanelLinesOf(panel);
    PanelLinesToggle(lines, id);
    (panel == 0 ? left_ : right_)->SetLines(lines);
    LayoutWindows();
    return true;
}

void QtMainClient::LinesMenu(int panel, const std::wstring& hotText, bool directoryLine, const QPoint& global)
{
    if (!openMenu_)
        return;
    CancelPanelsUI();
    std::vector<QtMenuPopupRow> rows;
    QtMenuPopupRow separator;
    separator.separator = true;
    constexpr unsigned CopyId = 1;
    constexpr unsigned AssignFirstId = 20;
    if (directoryLine)
    {
        QtMenuPopupRow change;
        change.text = Text(IDS_CHANGEDIRECTORY);
        change.id = panel == 0 ? CM_LEFT_CHANGEDIR : CM_RIGHT_CHANGEDIR;
        change.imageIndex = IDX_TB_CHANGE_DIR;
        rows.push_back(change);
        rows.push_back(separator);
        if (!hotText.empty())
        {
            QtMenuPopupRow assign;
            assign.text = Text(IDS_SETHOTPATH);
            assign.submenu = true;
            if (hotPathRows_)
                assign.children = hotPathRows_(AssignFirstId);
            rows.push_back(assign);
            QtMenuPopupRow copy;
            copy.text = Text(IDS_COPYTOCLIPBOARD);
            copy.id = CopyId;
            rows.push_back(copy);
            rows.push_back(separator);
        }
    }
    else if (!hotText.empty())
    {
        QtMenuPopupRow copy;
        copy.text = Text(IDS_COPYTOCLIPBOARD);
        copy.id = CopyId;
        rows.push_back(copy);
        rows.push_back(separator);
    }
    for (const MainBarsMenuRow& r : PanelLinesMenuRows(PanelLinesOf(panel), PanelDetailed(panel), panel))
    {
        QtMenuPopupRow row;
        row.separator = r.separator;
        if (!r.separator)
        {
            row.text = Text(r.textId);
            row.id = r.command;
            row.checked = r.checked;
            row.unavailable = r.greyed;
        }
        rows.push_back(row);
    }
    QtPanel* owner = panel == 0 ? left_ : right_;
    openMenu_(rows, global, [this, owner, hotText, directoryLine](unsigned id) {
        if (id == CopyId)
        {
            QGuiApplication::clipboard()->setText(QString::fromStdWString(hotText));
            if (directoryLine)
                owner->DirectoryLine()->FlashText();
        }
        else if (id >= AssignFirstId && id < AssignFirstId + 30)
        {
            if (assignHotPath_ && assignHotPath_(static_cast<int>(id - AssignFirstId), hotText))
                owner->DirectoryLine()->FlashText();
        }
        else
            QtPostMenuCommand(id);
    });
}

bool QtMainClient::PanelKey(QKeyEvent* event)
{
    if (undoInProgress_)
        return true;
    if (TreeActive() || LinkedListingUnavailable(ActivePanel()))
    {
        if (const auto command = TabKeyCommand(*event))
            return NavigationCommand(command);
        if ((event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab) &&
            !(event->modifiers() & (Qt::AltModifier | Qt::ControlModifier)))
        {
            ChangePanel();
            return true;
        }
        if (!TreeActive())
            return true;
        if (const auto command = ClipboardNameCommand(*event))
            return NavigationCommand(command);
        const auto mods = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
        if (mods == Qt::ControlModifier && (event->key() == Qt::Key_C || event->key() == Qt::Key_Insert || event->key() == Qt::Key_X))
            return NavigationCommand(event->key() == Qt::Key_X ? CM_CLIPCUT : CM_CLIPCOPY);
        if (mods == Qt::NoModifier && (event->key() == Qt::Key_F5 || event->key() == Qt::Key_F6))
            return NavigationCommand(event->key() == Qt::Key_F6 ? CM_MOVEFILES : CM_COPYFILES);
        if (mods == Qt::NoModifier && (event->key() == Qt::Key_F2 || event->key() == Qt::Key_F7))
            return NavigationCommand(event->key() == Qt::Key_F2 ? CM_RENAMEFILE : CM_CREATEDIR);
        if (mods == Qt::ControlModifier && event->key() == Qt::Key_F2)
            return NavigationCommand(CM_CHANGEATTR);
        if ((event->key() == Qt::Key_F10 && mods == Qt::ShiftModifier) || (event->key() == Qt::Key_Menu && mods == Qt::NoModifier))
            return NavigationCommand(CM_CONTEXTMENU);
        if (mods == Qt::ControlModifier && !editMode_)
            for (const auto& [key, command] : {std::pair<int, unsigned>{Qt::Key_F7, CM_CHANGECASE}, {Qt::Key_K, CM_CONVERTFILES},
                                               {Qt::Key_E, CM_EMAILFILES}, {Qt::Key_M, CM_FILELIST}})
                if (event->key() == key)
                    return NavigationCommand(command);
        if (mods == Qt::AltModifier && !editMode_)
            for (const auto& [key, command] : {std::pair<int, unsigned>{Qt::Key_F5, CM_PACK}, {Qt::Key_F10, CM_OCCUPIEDSPACE},
                                               {Qt::Key_Return, CM_PROPERTIES}, {Qt::Key_Enter, CM_PROPERTIES}})
                if (event->key() == key)
                    return NavigationCommand(command);
        if ((mods == Qt::NoModifier || mods == Qt::ShiftModifier) && (event->key() == Qt::Key_F8 || event->key() == Qt::Key_Delete))
        {
            DeleteFiles(ActivePanel(), mods == Qt::ShiftModifier);
            return true;
        }
        if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right))
            return NavigationCommand((event->key() == Qt::Key_Right) == LeftActive() ? CM_OPEN_IN_OTHER_PANEL_ACT : CM_OPEN_IN_OTHER_PANEL);
        if (event->key() == Qt::Key_Down && mods == (Qt::ControlModifier | Qt::ShiftModifier) && !editMode_)
            return NavigationCommand(CM_EDITLINE);
        if ((mods & Qt::ControlModifier) && !(mods & Qt::AltModifier) && !editMode_ &&
            (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_BracketLeft ||
             event->key() == Qt::Key_BracketRight || event->key() == Qt::Key_Space))
        {
            const bool shortForm = (mods & Qt::ShiftModifier) != 0;
            return NavigationCommand(event->key() == Qt::Key_BracketLeft    ? (shortForm ? CM_COMMAND_INSERT_LEFT_SHORT_PATH : CM_COMMAND_INSERT_LEFT_PATH)
                                     : event->key() == Qt::Key_BracketRight ? (shortForm ? CM_COMMAND_INSERT_RIGHT_SHORT_PATH : CM_COMMAND_INSERT_RIGHT_PATH)
                                     : event->key() == Qt::Key_Space ? (shortForm ? CM_COMMAND_INSERT_ACTIVE_SHORT_PATH : CM_COMMAND_INSERT_ACTIVE_PATH)
                                                                     : (shortForm ? CM_COMMAND_INSERT_SHORT_NAME : CM_COMMAND_INSERT_NAME));
        }
        if ((mods & Qt::ControlModifier) && !(mods & Qt::AltModifier) && event->key() == Qt::Key_Semicolon)
            return NavigationCommand(CM_PANEL_DOCUMENTS);
        if (mods == Qt::ControlModifier && (event->key() == Qt::Key_QuoteLeft || event->key() == Qt::Key_Comma))
            return NavigationCommand(CM_PANEL_NETWORK);
        return false;
    }
    QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
    box->KillQuickRenameTimer();
    if (event->key() == Qt::Key_Shift)
    {
        if (!event->isAutoRepeat())
            box->ShiftPressed();
        return false;
    }
    const Qt::KeyboardModifiers held = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
    if ((event->modifiers() & Qt::KeypadModifier) && held == Qt::NoModifier &&
        (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Minus))
    {
        SelectUnselect(event->key() == Qt::Key_Plus);
        return true;
    }
    if (ShellShortcutKey(*event))
        return true;
    if (event->key() == Qt::Key_Slash &&
        (((event->modifiers() & Qt::KeypadModifier) && held == Qt::NoModifier) ||
         (!(event->modifiers() & Qt::KeypadModifier) && held == Qt::ControlModifier)))
    {
        CommandShell(CM_DOSSHELL);
        return true;
    }
    const int active = LeftActive() ? 0 : 1;
    if (event->key() == Qt::Key_Escape && (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) == 0)
    {
        for (int panel : {active, 1 - active})
            if (reading_[panel].active && !reading_[panel].asking &&
                QDateTime::currentMSecsSinceEpoch() - reading_[panel].started >= WaitWindowEscPollMs)
            {
                AskStopReading(panel);
                return true;
            }
    }
    if (SwitchingTabs())
        return true;
    if (pending_[active].active || failureBox_[active])
    {
        heldKeys_[active].push_back({Endpoint(active, (active ? right_ : left_)->TabStrip()->tabs.ActiveTab()),
                                     std::unique_ptr<QKeyEvent>(static_cast<QKeyEvent*>(event->clone()))});
        return true;
    }
    if (event->key() == Qt::Key_F2 && held == Qt::NoModifier)
    {
        QuickRename();
        return true;
    }
    if (!editMode_)
    {
        if (const unsigned command = TabKeyCommand(*event))
            return NavigationCommand(command);
    }
    if (event->key() == Qt::Key_Down && held == (Qt::ControlModifier | Qt::ShiftModifier) && !editMode_)
    {
        EditLine();
        return true;
    }
    if ((held & Qt::ControlModifier) && !(held & Qt::AltModifier) && !editMode_ &&
        (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_BracketLeft ||
         event->key() == Qt::Key_BracketRight || event->key() == Qt::Key_Space))
    {
        EditLine();
        if (commandLine_ != nullptr)
            commandLine_->Key(event);
        return true;
    }
    if ((event->key() == Qt::Key_F10 && held == Qt::AltModifier) || (event->key() == Qt::Key_Q && held == Qt::ControlModifier))
    {
        OccupiedSpace(active);
        return true;
    }
    if (event->key() == Qt::Key_M && held == Qt::ControlModifier)
    {
        MakeFileList(active);
        return true;
    }
    if ((event->key() == Qt::Key_F1 || event->key() == Qt::Key_L) && held == Qt::ControlModifier)
    {
        DriveInfo(active);
        return true;
    }
    if (event->key() == Qt::Key_F9 && held == (Qt::ControlModifier | Qt::ShiftModifier))
    {
        NavigationCommand(CM_SHARES);
        return true;
    }
    if (event->key() == Qt::Key_F11 && held == Qt::NoModifier)
    {
        NavigationCommand(CM_CONNECTNET);
        return true;
    }
    if (event->key() == Qt::Key_F12 && held == Qt::NoModifier)
    {
        NavigationCommand(CM_DISCONNECTNET);
        return true;
    }
    if (event->key() == Qt::Key_K && held == Qt::ControlModifier)
    {
        Convert(active);
        return true;
    }
    if (event->key() == Qt::Key_E && held == Qt::ControlModifier)
    {
        EmailFiles(active);
        return true;
    }
    if ((event->key() == Qt::Key_F10 && held == Qt::ShiftModifier) || (event->key() == Qt::Key_Menu && held == Qt::NoModifier))
    {
        if (box->Model().RowCount() > 0)
            ContextMenu(active, true, box->ContextMenuPoint());
        return true;
    }
    if (event->key() == Qt::Key_F10 && held == (Qt::AltModifier | Qt::ShiftModifier))
    {
        ContextMenu(active, false, box->ContextMenuPoint(), true);
        return true;
    }
    if (held == Qt::ControlModifier && (event->key() == Qt::Key_C || event->key() == Qt::Key_X))
    {
        const QtPaneModel& model = box->Model();
        bool files = false;
        for (int i = 0; i < model.RowCount() && !files; i++)
            files = box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir;
        const int caret = box->Caret();
        if (!files && caret >= 0 && caret < model.RowCount() && model.Row(caret).kind != PaneRowKind::UpDir)
            files = true;
        if (files)
        {
            ClipboardCopy(active, event->key() == Qt::Key_X);
            return true;
        }
    }
    if ((held == Qt::ControlModifier && event->key() == Qt::Key_Insert) || (held == Qt::ShiftModifier && event->key() == Qt::Key_Insert))
    {
        if (held == Qt::ControlModifier)
            ClipboardCopy(active, false);
        else
            ClipboardPaste(active);
        return true;
    }
    if (held == Qt::ControlModifier && event->key() == Qt::Key_Z)
    {
        if (!event->isAutoRepeat())
            ExecuteUndo(box);
        return true;
    }
    if (held == Qt::ControlModifier && event->key() == Qt::Key_V)
    {
        ClipboardPaste(active);
        return true;
    }
    if (held == Qt::ControlModifier && event->key() == Qt::Key_S)
    {
        PasteShortcut(active);
        return true;
    }
    if (const auto command = ClipboardNameCommand(*event))
        return NavigationCommand(command);
    if (event->key() == Qt::Key_F10 && held == Qt::ControlModifier)
    {
        CompareDirectories();
        return true;
    }
    if (event->key() == Qt::Key_F10 && held == (Qt::ControlModifier | Qt::ShiftModifier))
    {
        CalculateDirSizes(active);
        return true;
    }
    if (event->key() == Qt::Key_F7 && held == Qt::NoModifier)
    {
        CreateDir(active);
        return true;
    }
    if (event->key() == Qt::Key_F4 && held == Qt::ShiftModifier)
    {
        EditNewFile(active);
        return true;
    }
    if ((event->key() == Qt::Key_F7 && held == Qt::AltModifier) || (event->key() == Qt::Key_F && held == Qt::ControlModifier))
    {
        FindFiles(active);
        return true;
    }
    if (event->key() == Qt::Key_F2 && held == Qt::ControlModifier)
    {
        ChangeAttr(active);
        return true;
    }
    if (event->key() == Qt::Key_F7 && held == Qt::ControlModifier)
    {
        ChangeCase(active);
        return true;
    }
    if ((event->key() == Qt::Key_F3 || event->key() == Qt::Key_F4) && held == Qt::NoModifier)
    {
        ViewOrEdit(active, event->key() == Qt::Key_F4);
        return true;
    }
    if (event->key() == Qt::Key_F3 && held == Qt::AltModifier)
    {
        ViewOrEdit(active, false, 1);
        return true;
    }
    if ((event->key() == Qt::Key_F3 || event->key() == Qt::Key_F4) && held == (Qt::ControlModifier | Qt::ShiftModifier))
    {
        ViewEditWith(active, event->key() == Qt::Key_F4);
        return true;
    }
    if (event->key() == Qt::Key_F5 && held == Qt::NoModifier)
    {
        CopyFiles(active);
        return true;
    }
    if (event->key() == Qt::Key_F5 && held == Qt::AltModifier)
    {
        Pack(active);
        return true;
    }
    if (event->key() == Qt::Key_F9 && held == Qt::AltModifier)
    {
        Unpack(active);
        return true;
    }
    if (event->key() == Qt::Key_F6 && held == Qt::NoModifier)
    {
        CopyFiles(active, std::wstring(), true);
        return true;
    }
    if ((event->key() == Qt::Key_F8 || event->key() == Qt::Key_Delete) &&
        (held == Qt::NoModifier || held == Qt::ShiftModifier))
    {
        DeleteFiles(active, held == Qt::ShiftModifier);
        return true;
    }
    if (box->QuickSearchKey(event))
        return true;
    if (listers_[active] != nullptr && NavigationKey(active, event))
        return true;
    return box->SelectionKey(event->key(), event->modifiers());
}

bool QtMainClient::NavigationKey(int panel, QKeyEvent* event)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const Qt::KeyboardModifiers m = event->modifiers();
    const bool shift = (m & Qt::ShiftModifier) != 0, ctrl = (m & Qt::ControlModifier) != 0, alt = (m & Qt::AltModifier) != 0;
    const int key = event->key();
    const PaneRows& rows = box->Model().Generation().rows;
    const int dirs = static_cast<int>(rows.dirCount), files = static_cast<int>(rows.rows.size()) - dirs;
    const auto isArchiveRow = [this, panel, &rows, dirs](int fileIndex) {
        const size_t row = static_cast<size_t>(dirs + fileIndex);
        return !archive_[panel] && row < rows.rows.size() && IsArchiveName(rows.rows[row].name);
    };
    PaneOpen open;
    if ((key == Qt::Key_Left || key == Qt::Key_Right) && alt && !ctrl && !shift)
    {
        HistoryGo(panel, key == Qt::Key_Right, key == Qt::Key_Right ? 1 : 2);
        return true;
    }
    if ((key == Qt::Key_Left || key == Qt::Key_Right) && ctrl && shift && !alt)
    {
        OpenFocusedInOtherPanel(panel, (key == Qt::Key_Right) == (panel == 0));
        return true;
    }
    if (shift && !ctrl && !alt && key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        if constexpr (NativePathFlavor() == PathFlavor::Windows)
            ChooseVolume(panel, std::wstring(1, static_cast<wchar_t>(L'A' + (key - Qt::Key_A))) + L":\\");
        return true;
    }
    if (ctrl && !alt && !shift && key == Qt::Key_G)
    {
        ChangeDirectory(panel);
        return true;
    }
    if (ctrl && !alt && !shift && key == Qt::Key_T)
    {
        if (PaneEnablerState(MainMenuEnabler::FileOrDirLinkOnDisk, EnablerFacts()).value_or(false))
            FocusShortcutTarget(panel);
        return true;
    }
    if (ctrl && !alt && (key == Qt::Key_Period || (shift && (key == Qt::Key_AsciiTilde || key == Qt::Key_QuoteLeft))))
    {
        ChangePathToOtherPanelPath(panel);
        return true;
    }
    if (ctrl && !alt && key == Qt::Key_Semicolon)
    {
        GoToDocuments(panel);
        return true;
    }
    if (ctrl && !alt && !shift && (key == Qt::Key_QuoteLeft || key == Qt::Key_Comma))
    {
        GoToNetwork(panel);
        return true;
    }
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && (!ctrl || alt))
        open = PaneOpenIntent(true, alt, dirs, files, box->Caret(), isArchiveRow);
    else if (key == Qt::Key_PageDown && ctrl && !alt && !shift)
        open = PaneOpenIntent(false, false, dirs, files, box->Caret(), isArchiveRow);
    else if ((key == Qt::Key_Backspace && !ctrl && !alt && !shift) || (key == Qt::Key_PageUp && ctrl && !alt && !shift))
    {
        if (!archive_[panel] && listers_[panel] && listers_[panel]->Options().filesOnly)
        {
            GoUp(panel);
            return true;
        }
        open = PaneUpIntent(dirs, files, dirs > 0 && rows.rows.front().kind == PaneRowKind::UpDir);
    }
    else if ((key == Qt::Key_Backslash && ctrl && !alt && !shift) ||
             (key == Qt::Key_Backspace && !alt && (shift != ctrl)))
    {
        GoToRoot(panel);
        return true;
    }
    else
        return false;
    if (open.action == PaneOpenAction::Refresh)
        RefreshPanel(panel);
    else if (open.action == PaneOpenAction::Open)
        OpenRow(panel, open.index);
    else if (open.action == PaneOpenAction::Properties)
        ShowProperties(panel);
    return true;
}

void QtMainClient::OpenRow(int panel, int row)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (row < 0 || row >= model.RowCount() || listers_[panel] == nullptr)
        return;
    const PaneRowValue& value = model.Row(row);
    if (pluginFs_[panel])
    {
        ExecuteOnPluginFs(panel, row);
        return;
    }
    if (value.kind == PaneRowKind::UpDir)
    {
        GoUp(panel);
        return;
    }
    if (value.kind != PaneRowKind::Dir && archive_[panel])
    {
        OpenFromArchive(panel, value.name);
        return;
    }
    if (value.kind != PaneRowKind::Dir && !IsArchiveName(value.name))
    {
        OpenFile(panel, value.name);
        return;
    }
    PathChange change;
    change.pushTop = box->TopIndex();
    change.clearMemoryOnFailure = true;
    ChangePath(panel, PathJoin(NativePathFlavor(), livePaths_[panel], value.name), change);
}

void QtMainClient::OpenFile(int panel, const std::wstring& name)
{
    CancelPanelsUI();
    const std::wstring folder = livePaths_[panel];
    {
        FileInfo info;
        const FileResult r = QtPlatformFileSystem().GetFileInfo(folder.c_str(), info);
        if (!r.success || (info.attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        {
            RefreshPanel(panel);
            return;
        }
    }
    const auto owner = static_cast<std::uintptr_t>(window()->winId());
    const size_t dot = name.rfind(L'.');
    std::wstring ext = dot == std::wstring::npos ? std::wstring() : name.substr(dot + 1);
    for (wchar_t& c : ext)
        c = static_cast<wchar_t>(std::towlower(c));
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    std::wstring target;
    const QtShortcut shortcut = ext == L"lnk" ? QtPlatformResolveShortcut(owner, PathJoin(NativePathFlavor(), folder, name), target)
                                              : QtShortcut::NotRead;
    if (shortcut == QtShortcut::GivenUp)
    {
        QGuiApplication::restoreOverrideCursor();
        return;
    }
    if (shortcut == QtShortcut::Resolved)
    {
        const DWORD attributes = QtPlatformFileSystem().GetFileAttributes(target.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            QGuiApplication::restoreOverrideCursor();
            topIndexMemory_[panel]->Clear();
            ChangePath(panel, target, PathChange());
            return;
        }
    }
    OpenWithAssociation(folder, name);
    fileHistory_.Add(FileHistoryKind::Open, 0, PathJoin(NativePathFlavor(), folder, name), SameFile);
    QGuiApplication::restoreOverrideCursor();
}

void QtMainClient::FocusFoundFile(const std::wstring& folder, const std::wstring& name)
{
    QWidget* frame = window();
    if (frame->isMinimized())
        frame->showNormal();
    frame->raise();
    frame->activateWindow();
    const int panel = ActivePanel();
    if (listers_[panel] == nullptr)
        return;
    if (QtPlatformPathsEqual(livePaths_[panel], folder))
    {
        (panel == 0 ? left_ : right_)->ItemsBox()->FocusName(name);
        return;
    }
    topIndexMemory_[panel]->Clear();
    PathChange change;
    change.focusName = name;
    ChangePath(panel, folder, change);
}

void QtMainClient::GoUp(int panel)
{
    if (pluginFs_[panel])
    {
        if (pluginFs_[panel]->upDir)
            ExecutePluginFsItem(panel, *pluginFs_[panel]->upDir, 2);
        return;
    }
    const std::optional<PaneUpTarget> up = PathUpTarget(NativePathFlavor(), livePaths_[panel]);
    if (!up)
        return;
    PathChange change;
    change.focusName = up->focusName;
    if (!topIndexMemory_[panel]->FindAndPop(up->parent, change.top))
        change.top = -1;
    change.clearMemoryOnFailure = true;
    ChangePath(panel, up->parent, change);
}

bool QtMainClient::NavigationCommand(unsigned id)
{
    if (SwitchingTabs() || !TreeAllowsCommand(id))
        return true;
    if (TreeCommand(id))
        return true;
    if (id == CM_TAB_NEW || id == CM_TAB_DUPLICATE || id == CM_TAB_CLOSE || id == CM_TAB_CLOSEOTHERS ||
        id == CM_TAB_REOPEN || id == CM_TAB_NEXT || id == CM_TAB_PREV || id == CM_TAB_MOVELEFT ||
        id == CM_TAB_MOVERIGHT || id == CM_TAB_LOCK || id == CM_TAB_TOGGLEBAR || id == CM_TAB_OPENFOCUSED ||
        id == CM_TAB_RENAME || id == CM_TAB_COLOR || (id >= CM_TAB_TREE && id <= CM_TAB_SYNC_RETURN))
    {
        TabCommand(ActivePanel(), id, (LeftActive() ? left_ : right_)->TabStrip()->tabs.ActiveTab().Id);
        return true;
    }
    if (id >= CM_LEFTHISTORYPATH_MIN && id <= CM_RIGHTHISTORYPATH_MAX)
    {
        const bool left = id <= CM_LEFTHISTORYPATH_MAX;
        GoToWorkingDirectory(left ? 0 : 1, static_cast<int>(id - (left ? CM_LEFTHISTORYPATH_MIN : CM_RIGHTHISTORYPATH_MIN)));
        return true;
    }
    if (id >= CM_NEWMENU_MIN && id <= CM_NEWMENU_MAX)
    {
        CancelPanelsUI();
#ifdef _WIN32
        ShellNewCommand(id);
        return true;
#endif
        NewFromTemplate(ActivePanel(), id - CM_NEWMENU_MIN);
        return true;
    }
    if (id >= CM_PANEL_DRIVE_FIRST && id <= CM_PANEL_DRIVE_LAST)
    {
        if (NativePathFlavor() == PathFlavor::Windows)
            ChooseVolume(ActivePanel(), std::wstring(1, static_cast<wchar_t>(L'A' + id - CM_PANEL_DRIVE_FIRST)) + L":\\");
        return true;
    }
    if (id >= CM_COMMAND_INSERT_NAME && id <= CM_COMMAND_INSERT_ACTIVE_SHORT_PATH)
    {
        InsertIntoCommandLine(id);
        return true;
    }
    switch (id)
    {
    case CM_OPEN:
    case CM_PANEL_ENTER:
    {
        QKeyEvent key(QEvent::KeyPress, id == CM_OPEN ? Qt::Key_Return : Qt::Key_PageDown,
                      id == CM_OPEN ? Qt::NoModifier : Qt::ControlModifier);
        CancelPanelsUI();
        PanelKey(&key);
        break;
    }
    case CM_ACTIVEROOTDIR: CancelPanelsUI(); GoToRoot(ActivePanel()); break;
    case CM_ACTIVEPARENTDIR: CancelPanelsUI(); GoUp(ActivePanel()); break;
    case CM_PANEL_DOCUMENTS: GoToDocuments(ActivePanel()); break;
    case CM_PANEL_NETWORK: GoToNetwork(ActivePanel()); break;
    case CM_TOGGLEHIDDENFILES: ToggleHiddenFiles(); break;
    case CM_TOGGLEELASTICSMART:
    {
        CancelPanelsUI();
        QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
        if (box->DetailedView())
            box->ToggleSmartMode();
        break;
    }
    case CM_EDITLINE:
        if (editMode_)
            FocusPanel(LeftActive());
        else
            EditLine();
        break;
    case CM_LBACK: HistoryGo(0, false, 2); break;
    case CM_RBACK: HistoryGo(1, false, 2); break;
    case CM_LFORWARD: HistoryGo(0, true, 1); break;
    case CM_RFORWARD: HistoryGo(1, true, 1); break;
    case CM_ACTIVEBACK: HistoryGo(ActivePanel(), false, 2); break;
    case CM_ACTIVEFORWARD: HistoryGo(ActivePanel(), true, 1); break;
    case CM_LPARENTDIR: GoUp(0); break;
    case CM_RPARENTDIR: GoUp(1); break;
    case CM_LROOTDIR: GoToRoot(0); break;
    case CM_RROOTDIR: GoToRoot(1); break;
    case CM_ACTIVEZOOMPANEL: ToggleZoom(LeftActive()); break;
    case CM_LEFTZOOMPANEL: ToggleZoom(true); break;
    case CM_RIGHTZOOMPANEL: ToggleZoom(false); break;
    case CM_FULLSCREEN:
        if (window()->isMaximized())
            window()->showNormal();
        else
            window()->showMaximized();
        break;
    case CM_MINIMIZE: window()->showMinimized(); break;
    case CM_RESELECT: Reselect(ActivePanel()); break;
    case CM_FINDFILE: FindFiles(ActivePanel()); break;
    case CM_ACTIVESELECTALL:
    case CM_ACTIVEUNSELECTALL:
    case CM_ACTIVEINVERTSEL:
        (LeftActive() ? left_ : right_)
            ->ItemsBox()
            ->SelectionKey(id == CM_ACTIVESELECTALL     ? Qt::Key_Plus
                           : id == CM_ACTIVEUNSELECTALL ? Qt::Key_Minus
                                                        : Qt::Key_Asterisk,
                           id == CM_ACTIVEINVERTSEL ? Qt::KeyboardModifiers(Qt::KeypadModifier) : Qt::KeypadModifier | Qt::ControlModifier);
        break;
    case CM_ACTIVEINVERTSELALL:
    case CM_GOTO_NEXT_SEL:
    case CM_GOTO_PREV_SEL:
    case CM_SELECTBYFOCUSEDEXT:
    case CM_UNSELECTBYFOCUSEDEXT:
    case CM_SELECTBYFOCUSEDNAME:
    case CM_UNSELECTBYFOCUSEDNAME:
    {
        const Qt::KeyboardModifiers keypad = Qt::KeypadModifier;
        const bool select = id == CM_SELECTBYFOCUSEDEXT || id == CM_SELECTBYFOCUSEDNAME;
        const bool byName = id == CM_SELECTBYFOCUSEDNAME || id == CM_UNSELECTBYFOCUSEDNAME;
        QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
        if (id == CM_ACTIVEINVERTSELALL)
            box->SelectionKey(Qt::Key_Asterisk, keypad | Qt::ControlModifier);
        else if (id == CM_GOTO_NEXT_SEL || id == CM_GOTO_PREV_SEL)
            box->SelectionKey(id == CM_GOTO_NEXT_SEL ? Qt::Key_Down : Qt::Key_Up, Qt::AltModifier);
        else
            box->SelectionKey(select ? Qt::Key_Plus : Qt::Key_Minus,
                              keypad | Qt::ShiftModifier | (byName ? Qt::ControlModifier : Qt::NoModifier));
        break;
    }
    case CM_SHOW_ALL_NAME: ShowHideNames(ActivePanel(), 0); break;
    case CM_HIDE_SELECTED_NAMES: ShowHideNames(ActivePanel(), 1); break;
    case CM_HIDE_UNSELECTED_NAMES: ShowHideNames(ActivePanel(), 2); break;
    case CM_CHANGEFILTER: ChangeFilter(ActivePanel()); break;
    case CM_LCHANGEFILTER: ChangeFilter(0); break;
    case CM_RCHANGEFILTER: ChangeFilter(1); break;
    case CM_LEFT_AS_OTHER: ChangePathToOtherPanelPath(0); break;
    case CM_RIGHT_AS_OTHER: ChangePathToOtherPanelPath(1); break;
    case CM_ACTIVE_AS_OTHER: ChangePathToOtherPanelPath(ActivePanel()); break;
    case CM_ACTIVE_CHANGEDIR: ChangeDirectory(ActivePanel()); break;
    case CM_LEFT_CHANGEDIR: ChangeDirectory(0); break;
    case CM_RIGHT_CHANGEDIR: ChangeDirectory(1); break;
    case CM_LEFTREFRESH: ExplicitRefresh(0); break;
    case CM_RIGHTREFRESH: ExplicitRefresh(1); break;
    case CM_ACTIVEREFRESH: ExplicitRefresh(ActivePanel()); break;
    case CM_REFRESHASSOC:
        left_->ItemsBox()->IconsChanged();
        right_->ItemsBox()->IconsChanged();
        RefreshPanel(0);
        RefreshPanel(1);
        if (const int settle = QtAssociationsSettleMs(); settle > 0)
            QTimer::singleShot(settle, this, [this] {
                left_->ItemsBox()->IconsChanged();
                right_->ItemsBox()->IconsChanged();
                RefreshPanel(0);
                RefreshPanel(1);
            });
        break;
    case CM_OPEN_IN_OTHER_PANEL: OpenFocusedInOtherPanel(ActivePanel(), false); break;
    case CM_OPEN_IN_OTHER_PANEL_ACT: OpenFocusedInOtherPanel(ActivePanel(), true); break;
    case CM_AFOCUSSHORTCUT:
        if (PaneEnablerState(MainMenuEnabler::FileOrDirLinkOnDisk, EnablerFacts()).value_or(false))
            FocusShortcutTarget(ActivePanel());
        break;
    case CM_OPENACTUALFOLDER: OpenActiveFolder(ActivePanel()); break;
    case CM_PROPERTIES: ShowProperties(ActivePanel()); break;
    case CM_OPENDESKTOP:
    case CM_OPENMYCOMP:
    case CM_OPENCONROLPANEL:
    case CM_OPENNETNEIGHBOR:
    case CM_OPENRECYCLEBIN:
    case CM_OPENFONTS:
    case CM_OPENPRINTERS:
    case CM_OPENRECENT:
    case CM_OPENPERSONAL:
    case CM_OPENTEMPLATES:
    case CM_OPENSENDTO:
    case CM_OPENDESKTOPDIR:
    case CM_OPENSTARTMENU:
    case CM_OPENPROGRAMS:
    case CM_OPENSTARTUP:
    {
        QtSpecialFolder folder;
        if (SpecialFolderCommand(id, folder) && QtPlatformHasSpecialFolder(folder))
            if (const std::uint32_t error = QtPlatformOpenSpecialFolder(static_cast<std::uintptr_t>(window()->winId()), folder))
                ShowError(IDS_ERRORTITLE, QtPlatformErrorText(error));
        break;
    }
    case CM_CREATEDIR: CreateDir(ActivePanel()); break;
    case CM_RENAMEFILE: QuickRename(); break;
    case CM_EDITNEW: EditNewFile(ActivePanel()); break;
    case CM_UNDO:
        ExecuteUndo(CurrentUndoTarget());
        break;
    case CM_CHANGECASE: ChangeCase(ActivePanel()); break;
    case CM_COMPAREDIRS: CompareDirectories(); break;
    case CM_FILELIST: MakeFileList(ActivePanel()); break;
    case CM_DRIVEINFO: DriveInfo(ActivePanel()); break;
    case CM_CONNECTNET:
        if (!NetworkRestricted())
            QtPlatformConnectNetworkDrive(static_cast<std::uintptr_t>(window()->winId()));
        break;
    case CM_DISCONNECTNET: DisconnectNet(); break;
    case CM_SHARES:
    {
        if (spec_.catalog == nullptr || QtSharesDialog::Template(*spec_.catalog) == nullptr)
            break;
        const int active = ActivePanel();
        auto* dlg = new QtSharesDialog(
            *spec_.catalog,
            [this, active](const std::wstring& localPath) {
                if (!localPath.empty())
                    ChangeDir(active, localPath);
            },
            [this](const std::wstring& title, const std::wstring& text) {
                QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), window());
            },
            [](std::uint32_t error) { return QtPlatformErrorText(error); }, QtControls(), window());
        dlg->setObjectName("sharesDialog");
        dlg->Open([dlg](int) { dlg->deleteLater(); });
        break;
    }
    case CM_CONVERTFILES: Convert(ActivePanel()); break;
    case CM_PACK: Pack(ActivePanel()); break;
    case CM_UNPACK: Unpack(ActivePanel()); break;
    case CM_EMAILFILES: EmailFiles(ActivePanel()); break;
    case CM_CLIPCOPY: ClipboardCopy(ActivePanel(), false); break;
    case CM_CLIPCUT: ClipboardCopy(ActivePanel(), true); break;
    case CM_CLIPPASTE: ClipboardPaste(ActivePanel()); break;
    case CM_CLIPPASTELINKS: PasteShortcut(ActivePanel()); break;
    case CM_CONTEXTMENU:
    {
        if (TreeActive())
        {
            TreeContextMenu(ActivePanel(), (LeftActive() ? left_ : right_)->TreePane()->ContextMenuPoint());
            break;
        }
        QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
        if (box->Model().RowCount() > 0)
            ContextMenu(ActivePanel(), true, box->ContextMenuPoint());
        break;
    }
    case CM_DIRMENU:
    {
        QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
        ContextMenu(ActivePanel(), false, box->ContextMenuPoint(), true);
        break;
    }
    case CM_CLIPCOPYFULLNAME: CopyNameToClipboard(ActivePanel(), NameToClipboard::Full); break;
    case CM_CLIPCOPYNAME: CopyNameToClipboard(ActivePanel(), NameToClipboard::Name); break;
    case CM_CLIPCOPYFULLPATH: CopyNameToClipboard(ActivePanel(), NameToClipboard::Path); break;
    case CM_CLIPCOPYUNCNAME: CopyNameToClipboard(ActivePanel(), NameToClipboard::Unc); break;
    case CM_CHANGEATTR: ChangeAttr(ActivePanel()); break;
    case CM_COMPRESS: ApplyNtfsState(ActivePanel(), false, true); break;
    case CM_UNCOMPRESS: ApplyNtfsState(ActivePanel(), false, false); break;
    case CM_ENCRYPT: ApplyNtfsState(ActivePanel(), true, true); break;
    case CM_DECRYPT: ApplyNtfsState(ActivePanel(), true, false); break;
    case CM_SEC_PERMISSIONS: ShowSecurityPermissions(ActivePanel()); break;
    case CM_VIEW:
    case CM_EDIT: ViewOrEdit(ActivePanel(), id == CM_EDIT); break;
    case CM_ALTVIEW: ViewOrEdit(ActivePanel(), false, 1); break;
    case CM_VIEW_WITH: ViewEditWith(ActivePanel(), false); break;
    case CM_EDIT_WITH: ViewEditWith(ActivePanel(), true); break;
    case CM_COPYFILES: CopyFiles(ActivePanel()); break;
    case CM_OCCUPIEDSPACE: OccupiedSpace(ActivePanel()); break;
    case CM_CALCDIRSIZES: CalculateDirSizes(ActivePanel()); break;
    case CM_MOVEFILES: CopyFiles(ActivePanel(), std::wstring(), true); break;
    case CM_DELETEFILES:
        DeleteFiles(ActivePanel(), (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) != 0);
        break;
    case CM_LEFTNAME: SortPanel(0, stName); break;
    case CM_LEFTEXT: SortPanel(0, stExtension); break;
    case CM_LEFTTIME: SortPanel(0, stTime); break;
    case CM_LEFTSIZE: SortPanel(0, stSize); break;
    case CM_LEFTATTR: SortPanel(0, stAttr); break;
    case CM_RIGHTNAME: SortPanel(1, stName); break;
    case CM_RIGHTEXT: SortPanel(1, stExtension); break;
    case CM_RIGHTTIME: SortPanel(1, stTime); break;
    case CM_RIGHTSIZE: SortPanel(1, stSize); break;
    case CM_RIGHTATTR: SortPanel(1, stAttr); break;
    case CM_ACTIVENAME: SortPanel(ActivePanel(), stName); break;
    case CM_ACTIVEEXT: SortPanel(ActivePanel(), stExtension); break;
    case CM_ACTIVETIME: SortPanel(ActivePanel(), stTime); break;
    case CM_ACTIVESIZE: SortPanel(ActivePanel(), stSize); break;
    case CM_ACTIVEATTR: SortPanel(ActivePanel(), stAttr); break;
    default: return false;
    }
    return true;
}

void QtMainClient::SortPanel(int panel, CSortType type)
{
    CancelPanelsUI();
    (panel == 0 ? left_ : right_)->ItemsBox()->ChangeSortType(type, true);
}

bool QtMainClient::MenuCommandEnabled(unsigned id, bool original, const PaneEnablerFacts* batch) const
{
    if (id == CM_UNDO)
        return MenuUndoEnabled();
    static const auto enablers = [] {
        std::map<unsigned, MainMenuEnabler> result;
        for (const MainMenuRow& row : MainMenuRows)
            if (row.enabler != MainMenuEnabler::None && row.id != 0)
                result.emplace(row.id, row.enabler);
        return result;
    }();
    const auto e = enablers.find(id);
    if (e != enablers.end())
        if (const auto on = PaneEnablerState(e->second, batch ? *batch : EnablerFacts()))
            original = *on;
    return NavigationCommandEnabled(id, original);
}

bool QtMainClient::NavigationCommandEnabled(unsigned id, bool original) const
{
    if (!TreeAllowsCommand(id))
        return false;
    if (SwitchingTabs())
        return false;
    if (TreeActive() && (id == CM_OPEN || id == CM_PANEL_ENTER))
    {
        auto* view = (LeftActive() ? left_ : right_)->TreePane();
        return view != nullptr && !view->ActionPath(false).empty();
    }
    if (TreeActive() && IsTreeFolderCommand(id))
    {
        auto* view = (LeftActive() ? left_ : right_)->TreePane();
        const auto path = view ? view->ActionPath(false) : std::wstring();
        if (id == CM_AFOCUSSHORTCUT)
        {
            FileInfo info;
            if (path.empty() || PathIsRoot(NativePathFlavor(), path) || !QtPlatformFileSystem().GetFileInfo(path.c_str(), info).success ||
                !(info.attributes & FILE_ATTRIBUTE_REPARSE_POINT))
                return false;
        }
        const bool rootAllowed = RootSubjectCommandAllowed(id) && id != CM_OCCUPIEDSPACE && id != CM_PROPERTIES;
        if (id == CM_COMPRESS || id == CM_UNCOMPRESS || id == CM_ENCRYPT || id == CM_DECRYPT)
        {
            const bool encryption = id == CM_ENCRYPT || id == CM_DECRYPT;
            const PlatformCapabilities platform = CurrentPlatformCapabilities();
            VolumeCapabilities caps = {};
            if (path.empty() || !(encryption ? platform.supportsNtfsEncryption : platform.supportsNtfsCompression) ||
                !QtPlatformFileSystem().QueryVolumeCapabilities(path.c_str(), caps).success ||
                !(encryption ? caps.SupportsEncryption() : caps.SupportsCompression()))
                return false;
        }
        return !path.empty() && (rootAllowed || !PathIsRoot(NativePathFlavor(), path));
    }
    if (id >= CM_TAB_NEW && id <= CM_TAB_SYNC_RETURN)
        return TabCommandEnabled(ActivePanel(), id, (LeftActive() ? left_ : right_)->TabStrip()->tabs.Active());
    switch (id)
    {
    case CM_DIRHISTORY: return workDirectories_.HasPaths();
    case CM_ACTIVEBACK: return HasBackward(ActivePanel());
    case CM_ACTIVEFORWARD: return HasForward(ActivePanel());
    case CM_ACTIVEROOTDIR: return NavigationCommandEnabled(LeftActive() ? CM_LROOTDIR : CM_RROOTDIR, original);
    case CM_ACTIVEPARENTDIR: return NavigationCommandEnabled(LeftActive() ? CM_LPARENTDIR : CM_RPARENTDIR, original);
    case CM_TOGGLEELASTICSMART: return PanelDetailed(ActivePanel());
    case CM_EDITLINE: return commandLine_ == nullptr || commandLine_->isEnabled();
    case CM_COMMAND_INSERT_NAME:
    case CM_COMMAND_INSERT_SHORT_NAME:
        return (commandLine_ == nullptr || commandLine_->isEnabled()) && !CommandLineItemName(false).empty();
    case CM_COMMAND_INSERT_LEFT_PATH:
    case CM_COMMAND_INSERT_LEFT_SHORT_PATH:
    case CM_COMMAND_INSERT_RIGHT_PATH:
    case CM_COMMAND_INSERT_RIGHT_SHORT_PATH:
    case CM_COMMAND_INSERT_ACTIVE_PATH:
    case CM_COMMAND_INSERT_ACTIVE_SHORT_PATH:
    {
        const int panel = id == CM_COMMAND_INSERT_LEFT_PATH || id == CM_COMMAND_INSERT_LEFT_SHORT_PATH     ? 0
                          : id == CM_COMMAND_INSERT_RIGHT_PATH || id == CM_COMMAND_INSERT_RIGHT_SHORT_PATH ? 1
                                                                                                           : ActivePanel();
        return (commandLine_ == nullptr || commandLine_->isEnabled()) && !archive_[panel] && !pluginFs_[panel];
    }
    case CM_LBACK: return HasBackward(0);
    case CM_RBACK: return HasBackward(1);
    case CM_LFORWARD: return HasForward(0);
    case CM_RFORWARD: return HasForward(1);
    case CM_LPARENTDIR:
    case CM_RPARENTDIR:
    {
        const int panel = id == CM_LPARENTDIR ? 0 : 1;
        return pluginFs_[panel] ? pluginFs_[panel]->upDir.has_value() : PathUpTarget(NativePathFlavor(), livePaths_[panel]).has_value();
    }
    case CM_LROOTDIR: return !PathIsRoot(NativePathFlavor(), livePaths_[0]);
    case CM_RROOTDIR: return !PathIsRoot(NativePathFlavor(), livePaths_[1]);
    case CM_LCUSTOMIZEVIEW:
        return PanelDetailed(0);
    case CM_RCUSTOMIZEVIEW:
        return PanelDetailed(1);
    case CM_RESELECT: return oldSelection_[ActivePanel()].Count() > 0;
    case CM_CLIPPASTE:
        return listers_[ActivePanel()] != nullptr && (ClipboardSelection(ActivePanel()) || !QGuiApplication::clipboard()->text().isEmpty());
    case CM_CLIPPASTELINKS:
        return listers_[ActivePanel()] && !archive_[ActivePanel()] && !pluginFs_[ActivePanel()] && ClipboardSelection(ActivePanel()).has_value();
    case CM_UNDO:
        return CanUndo(CurrentUndoTarget());
    case CM_SHOW_ALL_NAME: return hiddenNames_[ActivePanel()] != nullptr;
    case CM_SEC_PERMISSIONS:
    {
        if (!CurrentPlatformCapabilities().supportsNtfsPermissions)
            return false;
        const int panel = ActivePanel();
        if (listers_[panel] == nullptr || livePaths_[panel].empty() || archive_[panel] || pluginFs_[panel])
            return false;
        VolumeCapabilities caps = {};
        if (!QtPlatformFileSystem().QueryVolumeCapabilities(livePaths_[panel].c_str(), caps).success || !caps.SupportsACLs())
            return false;
        const QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        const QtPaneModel& model = box->Model();
        bool containsFile = false, containsDir = false;
        for (int i = 0; i < model.RowCount(); i++)
            if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
                (model.Row(i).kind == PaneRowKind::File ? containsFile : containsDir) = true;
        if (!containsFile && !containsDir)
        {
            const int caret = box->Caret();
            if (caret >= 0 && caret < model.RowCount() && model.Row(caret).kind != PaneRowKind::UpDir)
                (model.Row(caret).kind == PaneRowKind::File ? containsFile : containsDir) = true;
        }
        return PanePermissionsCommandAvailable(true, containsFile || containsDir, true, containsFile, containsDir);
    }
    case CM_HIDE_SELECTED_NAMES:
    case CM_HIDE_UNSELECTED_NAMES:
    {
        const QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
        const QtPaneModel& model = box->Model();
        for (int i = 0; i < model.RowCount(); i++)
            if (model.Row(i).kind != PaneRowKind::UpDir && box->Selected(i) == (id == CM_HIDE_SELECTED_NAMES))
                return true;
        return false;
    }
    default: return original;
    }
}

PaneEnablerFacts QtMainClient::EnablerFacts() const
{
    const int panel = ActivePanel();
    const QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    PaneEnablerFacts f;
    if (TreeActive() || LinkedListingUnavailable(panel))
    {
        f.onDisk = TreeActive();
        return f;
    }
    for (int i = 0; i < model.RowCount(); i++)
    {
        const PaneRowKind kind = model.Row(i).kind;
        (kind == PaneRowKind::File ? f.files : f.dirs)++;
        if (box->Selected(i))
            f.selected++;
    }
    f.upDir = model.RowCount() > 0 && model.Row(0).kind == PaneRowKind::UpDir;
    if (listers_[panel] && listers_[panel]->Options().filesOnly && !archive_[panel])
        f.parentWithoutRow = pluginFs_[panel] ? pluginFs_[panel]->upDir.has_value()
                                              : PathUpTarget(NativePathFlavor(), livePaths_[panel]).has_value();
    f.caret = model.RowCount() > 0 ? box->Caret() : -1;
    f.firstSelected = box->Selected(0);
    for (int i = 0; i < model.RowCount(); i++)
        if (box->Selected(i) && i != f.caret)
            (i < f.caret ? f.existPrevSel : f.existNextSel) = true;
    f.onDisk = listers_[panel] != nullptr && !archive_[panel] && !pluginFs_[panel];
    f.archive = archive_[panel].has_value();
    f.pluginFs = pluginFs_[panel].has_value();
    f.fsServices = pluginFs_[panel] ? pluginFs_[panel]->services : 0;
    if (f.archive)
    {
        size_t plugin = 0;
        QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
        f.archiveEdit = host != nullptr && FindArchiver(archive_[panel]->file, plugin) && host->ArchiverEdits(plugin, archive_[panel]->file);
    }
    f.oldSelection = oldSelection_[panel].Count() > 0;
    f.hiddenNames = hiddenNames_[panel] != nullptr;
    f.globalSelection = storedSelection_.Count() > 0;
    f.caretLink = f.caret >= 0 && f.caret < model.RowCount() &&
                  (model.Row(f.caret).attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    f.fileHistory = fileHistory_.HasItem();
    f.backward = HasBackward(panel);
    f.forward = HasForward(panel);
    VolumeCapabilities caps = {};
    if (f.onDisk && QtPlatformFileSystem().QueryVolumeCapabilities(livePaths_[panel].c_str(), caps).success)
    {
        f.fileBasedCompression = caps.SupportsCompression();
        f.fileBasedEncryption = caps.SupportsEncryption();
    }
    return f;
}

void QtMainClient::UpdateWorkingDirectoryArrows()
{
    for (QtPanel* panel : {left_, right_})
        panel->DirectoryLine()->SetHistory(workDirectories_.HasPaths(), Text(IDS_DIRHISTORY));
}

void QtMainClient::GoToWorkingDirectory(int panel, int index)
{
    const auto paths = workDirectories_.Newest();
    if (index < 0 || index >= static_cast<int>(paths.size()) || listers_[panel] == nullptr)
        return;
    topIndexMemory_[panel]->Clear();
    PathChange change;
    change.silentCut = true;
    ChangePath(panel, paths[static_cast<size_t>(index)], change);
}

void QtMainClient::GoToDocuments(int panel)
{
    if (listers_[panel] == nullptr || failureBox_[panel] || WaitForRead(panel, [this, panel]() { GoToDocuments(panel); }))
        return;
    std::wstring path;
    if (QtPlatformDocuments(path))
        GoToHotPath(panel, path);
}

void QtMainClient::GoToNetwork(int panel)
{
    if (listers_[panel] == nullptr || failureBox_[panel] || WaitForRead(panel, [this, panel]() { GoToNetwork(panel); }))
        return;
    CancelPanelsUI();
    if (const QtPluginHost* host = PluginHost())
        for (const QtPluginRecord& plugin : host->Plugins())
            if (plugin.isNethood && !plugin.fsNames.empty())
            {
                QTimer::singleShot(0, this, [this, panel, name = plugin.fsNames.front()] {
                    ChangePathToPluginFS(panel, name, std::wstring(), pluginfs::ChangePathPlugin, false);
                });
                return;
            }
    std::wstring path;
    if (QtPlatformNetworkFolder(static_cast<std::uintptr_t>(window()->winId()),
                                Text(IDS_CHANGEDRIVE), Text(IDS_CHANGEDRIVETEXT), path))
        GoToHotPath(panel, path);
}

void QtMainClient::GoToHotPath(int panel, const std::wstring& path)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || path.empty())
        return;
    topIndexMemory_[panel]->Clear();
    ChangePath(panel, path, PathChange());
}

void QtMainClient::ChangeDir(int panel, const std::wstring& path)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || path.empty())
        return;
    FileInfo info;
    const FileResult r = QtPlatformFileSystem().GetFileInfo(path.c_str(), info);
    if (!r.success && (r.errorCode == ERROR_FILE_NOT_FOUND || r.errorCode == ERROR_PATH_NOT_FOUND ||
                       r.errorCode == ERROR_BAD_PATHNAME))
    {
        CancelPanelsUI();
        ShowError(IDS_ERRORCHANGINGDIR, FormatPathError(Text(IDS_PATHERRORFORMAT), path, Text(IDS_PATHNOTFOUND)));
        return;
    }
    GoToHotPath(panel, path);
}

std::wstring QtMainClient::DriveFolder(wchar_t drive) const
{
    const std::wstring root = std::wstring(1, static_cast<wchar_t>(std::towupper(drive))) + L":\\";
    for (const int panel : {ActivePanel(), 1 - ActivePanel()})
        if (!pluginFs_[panel] && livePaths_[panel].size() >= 2 && livePaths_[panel][1] == L':' &&
            static_cast<wchar_t>(std::towupper(livePaths_[panel][0])) == root[0])
            return DiskFolder(panel);
    return volumeFolders_.FolderFor(root);
}

std::wstring QtMainClient::GeneralPath(int panel) const
{
    if (listers_[panel] != nullptr && !livePaths_[panel].empty())
        return livePaths_[panel];
    const QtDirectoryLineContent& line = (panel == 0 ? left_ : right_)->DirectoryLine()->Content();
    return line.pathChars > 0 && line.pathChars <= static_cast<int>(line.text.size()) ? line.text.substr(0, static_cast<size_t>(line.pathChars))
                                                                                    : line.text;
}

void QtMainClient::ChangeDirectory(int panel, const std::wstring& typed, bool again)
{
    if (panel < 0 || panel > 1 || spec_.catalog == nullptr || QtChangeDirDialog::Template(*spec_.catalog) == nullptr)
        return;
    if (changeDirDialog_ != nullptr)
        return;
    if (!again)
    {
        CancelPanelsUI();
        if (listers_[panel] != nullptr &&
            (failureBox_[panel] || WaitForRead(panel, [this, panel, typed]() { ChangeDirectory(panel, typed); })))
            return;
    }
    QtChangeDirDialogContext context;
    context.history = &changeDirHistory_;
    const MaskFolds folds = QtPlatformMaskFolds();
    context.equalNoCase = [folds](const std::wstring& a, const std::wstring& b) {
        return folds.compareNoCase(a.c_str(), b.c_str()) == 0;
    };
    context.showHint = [this](const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(this, at, text);
    };
    context.openDirectoryMenu = [this](const QRect& button, bool keyboard, std::function<void(unsigned)> chosen) {
        OpenDirectoryMenu(button, keyboard, std::move(chosen));
    };
    const SalLangDialog* changeDirTemplate = QtChangeDirDialog::Template(*spec_.catalog);
    const std::wstring caption = changeDirTemplate != nullptr ? changeDirTemplate->Caption : std::wstring();
    context.directoryCommand = [this, caption](unsigned command, const std::wstring& text, std::wstring& path) {
        return DirectoryMenuPath(command, caption, text, path);
    };
#if !defined(_WIN32)
    context.browse = [this, caption](const std::wstring& text, std::function<void(const std::wstring&)> chosen) {
        BrowseFolder(changeDirDialog_ != nullptr ? changeDirDialog_.data() : static_cast<QWidget*>(this), caption, text,
                     std::move(chosen));
    };
#endif
    if (notifier_ != nullptr)
        notifier_->SuspendNotifications();
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    auto* dialog = new QtChangeDirDialog(*spec_.catalog, again ? typed : GeneralPath(panel), std::move(context), QtControls(), box);
    dialog->setObjectName(QStringLiteral("changeDirectory"));
    SuggestPaths(*dialog, panel, false, false, true);
    changeDirDialog_ = dialog;
    dialog->Open([this, dialog, panel](int result) {
        dialog->deleteLater();
        changeDirDialog_ = nullptr;
        if (notifier_ != nullptr)
            notifier_->ResumeNotifications();
        if (result != 1)
            return;
        const std::wstring path = dialog->Path();
        if (pluginFs_[panel] || ChangeDirIsPluginPath(path))
            QTimer::singleShot(0, this, [this, panel, path] { ChangeDirTo(panel, path, true); });
        else
            ChangeDirTo(panel, path, true);
    });
}

bool QtMainClient::ChangeDirTo(int panel, std::wstring path, bool typed, const std::wstring& messagePath, bool cleaned)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    if (listers_[panel] == nullptr)
        return false;
    auto again = [this, panel, typed](const std::wstring& text) {
        return [this, panel, typed, text]() {
            if (typed)
                ChangeDirectory(panel, text, true);
        };
    };
    if (typed && !cleaned)
    {
#if defined(_WIN32)
        const ChangeDirPrepared prepared = ChangeDirPrepareText(path, PathTextServices());
#else
        SmbLocation share;
        const ChangeDirPrepared prepared = ChangeDirPrepareText(path, PathTextServices(), &share);
        if (prepared == ChangeDirPrepared::Share)
        {
            OpenNetworkShare(panel, share, path, true);
            return false;
        }
#endif
        if (prepared == ChangeDirPrepared::InvalidUrl)
        {
            ShowError(IDS_ERRORCHANGINGDIR, Text(IDS_THEPATHISINVALID), again(path));
            return false;
        }
        if (prepared == ChangeDirPrepared::Failed)
        {
            ChangeDirectory(panel, path, true);
            return false;
        }
    }
    if (pluginFs_[panel] && !cleaned && !path.empty() && !ChangeDirIsPluginPath(path) && !(path.size() > 1 && path[1] == L':') && path.rfind(L"\\\\", 0) != 0)
    {
        std::wstring full = path;
        bool good = false;
        QtPluginHost* host = PluginHost();
        if (host != nullptr && host->FsGetFullPath(pluginFs_[panel]->fs, pluginFs_[panel]->fsName, full, good))
        {
            if (!good)
            {
                if (typed)
                    ChangeDirectory(panel, path, true);
                return false;
            }
            path = full;
        }
    }
    topIndexMemory_[panel]->Clear();
    std::wstring fsName;
    if (ChangeDirIsPluginPath(path, &fsName))
    {
        if (TreeShown(panel))
        {
            OpenOrdinaryTab(panel, {tabs::LocationKind::PluginFS, fsName, path.substr(path.find(L':') + 1)});
            return true;
        }
        size_t plugin = 0;
        int index = 0;
        QtPluginHost* host = PluginHost();
        if (host != nullptr && host->FindFsName(fsName, plugin, index))
        {
            size_t start = 0;
            while (start < path.size() && path[start] >= 1 && path[start] <= L' ')
                start++;
            const size_t colon = path.find(L':', start);
            const std::wstring name = path.substr(start, colon - start), part = path.substr(colon + 1);
            if (const std::uintptr_t kept = DetachedFsFor(panel, name, part))
                return AttachPluginFsPath(panel, kept, name, part, pluginfs::ChangePathCommand, PathChange()) == 0;
            return ChangePathToPluginFS(panel, name, part, pluginfs::ChangePathCommand);
        }
        ShowError(IDS_ERRORCHANGINGDIR, FormatPathError(Text(IDS_PATHERRORFORMAT), path, Text(IDS_NOTPLUGINFS)), again(path));
        return false;
    }
    IFileSystem& fs = QtPlatformFileSystem();
    ChangeDirDisk disk;
    disk.find = [&fs](const std::wstring& name) {
        ChangeDirLookup found;
#if defined(_WIN32)
        WIN32_FIND_DATAW data;
        const HANDLE h = fs.FindFirstFile(name.c_str(), &data);
        if (h == INVALID_HANDLE_VALUE)
        {
            found.error = SalGetLastError();
            return found;
        }
        fs.CloseFind(h);
        found.found = true;
        found.attributes = data.dwFileAttributes;
        found.name = data.cFileName;
#else
        FileInfo info;
        const FileResult r = fs.GetFileInfo(name.c_str(), info);
        if (!r.success)
        {
            found.error = r.errorCode;
            return found;
        }
        found.found = true;
        found.attributes = info.attributes;
        found.name = PathLeaf(flavor, name);
#endif
        return found;
    };
    disk.listable = [&fs](const std::wstring& folder) {
        std::wstring pattern = folder;
        if (pattern.empty() || !IsPathSeparator(flavor, pattern.back()))
            pattern += PathSeparator(flavor);
        pattern += flavor == PathFlavor::Windows ? L"*.*" : L"*";
        WIN32_FIND_DATAW data;
        const HANDLE h = fs.FindFirstFile(pattern.c_str(), &data);
        if (h == INVALID_HANDLE_VALUE)
            return SalGetLastError() == ERROR_FILE_NOT_FOUND;
        fs.CloseFind(h);
        return true;
    };
    disk.attributes = [&fs](const std::wstring& name) { return static_cast<std::uint32_t>(fs.GetFileAttributes(name.c_str())); };
    if (archiverHost_)
        disk.isArchive = [this](const std::wstring& name) { return IsArchiveName(name); };
    disk.defaultDirForDrive = [this](wchar_t drive) {
        std::wstring root;
        root += static_cast<wchar_t>(std::towupper(drive));
        root += L":\\";
        return volumeFolders_.FolderFor(root);
    };
    const ChangeDirTarget target = ChangeDirResolve(flavor, path, livePaths_[panel], disk);
    switch (target.outcome)
    {
    case ChangeDirOutcome::Nothing: return false;
    case ChangeDirOutcome::Error:
    {
        const std::wstring reason = target.textId != 0 ? Text(static_cast<std::uint32_t>(target.textId)) : QtPlatformErrorText(target.error);
        ShowError(IDS_ERRORCHANGINGDIR,
                  FormatPathError(Text(IDS_PATHERRORFORMAT), messagePath.empty() ? target.path : messagePath, reason),
                  again(target.path));
        return false;
    }
    case ChangeDirOutcome::Archive:
        if (TreeShown(panel))
        {
            OpenOrdinaryTab(panel, {tabs::LocationKind::Archive, target.path, target.archivePath});
            return true;
        }
        OpenArchiveLater(panel, target.path, target.archivePath, PathChange(), true);
        return true;
    case ChangeDirOutcome::Folder:
    case ChangeDirOutcome::FileFocused:
    {
        PathChange change;
        change.focusName = target.focusName;
        const bool tree = TreeShown(panel);
        ChangePath(panel, target.path, change);
        return tree || pending_[panel].active;
    }
    }
    return false;
}

#if !defined(_WIN32)
constexpr int ShareWaitDelayMs = 500;

struct QtMainClient::ShareConnect
{
    std::shared_ptr<QtShareConnection> connection;
    QPointer<QtWaitWindow> wait;
    bool waitDue = false;
    bool asking = false;
    std::function<void()> cancelled;

    ~ShareConnect()
    {
        if (connection)
            connection->Cancel();
        if (wait)
            wait->deleteLater();
    }
};

bool QtMainClient::ConnectingShare() const { return share_ != nullptr; }

void QtMainClient::OpenNetworkShare(int panel, const SmbLocation& location, const std::wstring& text, bool typed)
{
    if (share_ || listers_[panel] == nullptr)
        return;
    const std::wstring mounted = QtPlatformMountedShare(location);
    if (!mounted.empty())
    {
        ChangeDirTo(panel, mounted, typed, std::wstring(), true);
        return;
    }
    const auto job = std::make_shared<ShareConnect>();
    const std::weak_ptr<ShareConnect> weak = job;
    share_ = job;
    window()->setProperty("operationBusy", true);
    job->cancelled = [this, panel, text, typed] {
        if (typed)
            ChangeDirectory(panel, text, true);
    };
    const QPointer<QtMainClient> self(this);
    QtShareRequest request;
    request.location = location;
    request.done = [self, weak, panel, text, typed](const QtShareResult& result) {
        const auto held = weak.lock();
        if (self == nullptr || !held || held != self->share_)
            return;
        self->share_.reset();
        self->window()->setProperty("operationBusy", false);
        if (!result.path.empty())
        {
            self->ChangeDirTo(panel, result.path, typed, std::wstring(), true);
            return;
        }
        if (result.cancelled)
        {
            held->cancelled();
            return;
        }
        const std::wstring reason = result.textId != 0     ? self->Text(static_cast<std::uint32_t>(result.textId))
                                    : !result.text.empty() ? result.text
                                                           : QtPlatformErrorText(result.error);
        self->ShowError(IDS_ERRORCHANGINGDIR, FormatPathError(self->Text(IDS_PATHERRORFORMAT), text, reason), held->cancelled);
    };
    const std::wstring place = SmbShareUrl(location, false);
    request.askLogon = [self, weak, place](const QtShareLogon& suggested, bool refused, std::function<void(std::optional<QtShareLogon>)> answer) {
        if (self != nullptr)
            self->AskShareLogon(weak, place, suggested, refused, std::move(answer));
    };
    request.chooseShare = [self, weak, server = location.host](const std::vector<std::wstring>& shares, std::function<void(const std::wstring&)> answer) {
        if (self != nullptr)
            self->AskShare(weak, server, shares, std::move(answer));
    };
    job->connection = QtPlatformConnectShare(std::move(request));
    QTimer::singleShot(ShareWaitDelayMs, this, [this, weak] {
        if (const auto held = weak.lock())
        {
            held->waitDue = true;
            ShowShareWait(held);
        }
    });
}

void QtMainClient::ShowShareWait(const std::shared_ptr<ShareConnect>& job)
{
    if (!job->waitDue || job->asking)
        return;
    if (!job->wait)
    {
        const QtControlColors& c = QtControls().Colors();
        const SalRgb face = dark_ ? DialogDarkBackground : c.systemFace;
        const SalRgb ink = dark_ ? DialogDarkText : c.windowText;
        job->wait = new QtWaitWindow(Text(IDS_TRYINGRECONNECTESC), envFont_, QColor(face.R, face.G, face.B), QColor(ink.R, ink.G, ink.B),
                                     this, [this] { CancelShare(); });
    }
    job->wait->show();
}

void QtMainClient::ShareAsking(const std::weak_ptr<ShareConnect>& weak, bool asking)
{
    const auto job = weak.lock();
    if (!job || job != share_)
        return;
    job->asking = asking;
    window()->setProperty("operationBusy", !asking);
    if (!asking)
        ShowShareWait(job);
    else if (job->wait)
        job->wait->hide();
}

void QtMainClient::AskShareLogon(const std::weak_ptr<ShareConnect>& weak, const std::wstring& place, const QtShareLogon& suggested, bool refused,
                                 std::function<void(std::optional<QtShareLogon>)> answer)
{
    ShareAsking(weak, true);
    if (refused)
    {
        ShowError(IDS_NETWORKERROR, PaneFormatOne(Text(IDS_RECONNET_TEXT), place), [this, weak, place, suggested, answer] {
            if (!weak.expired())
                AskShareLogon(weak, place, suggested, false, answer);
        });
        return;
    }
    auto* dialog = new QtNetworkPasswordDialog(*spec_.catalog, place, suggested, QtControls(), window());
    dialog->Open([this, dialog, weak, answer](int id) {
        dialog->deleteLater();
        ShareAsking(weak, false);
        answer(id == 1 ? std::optional<QtShareLogon>(dialog->Logon()) : std::nullopt);
    });
}

void QtMainClient::AskShare(const std::weak_ptr<ShareConnect>& weak, const std::wstring& server, const std::vector<std::wstring>& shares,
                            std::function<void(const std::wstring&)> answer)
{
    ShareAsking(weak, true);
    auto* dialog = new QtSelectShareDialog(*spec_.catalog, server, shares, QtControls(), window());
    dialog->Open([this, dialog, weak, answer](int id) {
        dialog->deleteLater();
        ShareAsking(weak, false);
        answer(id == 1 ? dialog->Share() : std::wstring());
    });
}

void QtMainClient::CancelShare()
{
    const auto job = share_;
    if (!job || job->asking)
        return;
    share_.reset();
    window()->setProperty("operationBusy", false);
    if (job->connection)
        job->connection->Cancel();
    if (job->wait)
        job->wait->hide();
    const auto cancelled = job->cancelled;
    QTimer::singleShot(0, this, [cancelled] { cancelled(); });
}
#else
bool QtMainClient::ConnectingShare() const { return false; }
#endif

void QtMainClient::OpenFocusedInOtherPanel(int panel, bool activate)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || listers_[1 - panel] == nullptr)
        return;
    auto* owner = panel ? right_ : left_;
    std::wstring path;
    if (owner->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree)
    {
        const auto folder = TreeActionSubject(panel, CM_OPEN_IN_OTHER_PANEL);
        if (!folder)
            return;
        path = folder->path;
    }
    else
    {
        QtPanelItemsBox* box = owner->ItemsBox();
        const int caret = box->Caret();
        if (LinkedListingUnavailable(panel) || caret < 0 || caret >= box->Model().RowCount())
            return;
        path = PathJoin(NativePathFlavor(), livePaths_[panel], box->Model().Row(caret).name);
    }
    CancelPanelsUI();
    const bool moved = ChangeDirTo(1 - panel, path, false);
    if (activate && moved && panel == ActivePanel())
        ChangePanel();
}

void QtMainClient::FocusShortcutTarget(int panel)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr)
        return;
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (model.RowCount() == 0)
        return;
    const int caret = std::clamp(box->Caret(), 0, model.RowCount() - 1);
    CancelPanelsUI();
    const PaneRowValue& row = model.Row(caret);
    const bool isDir = row.kind != PaneRowKind::File;
    const std::wstring name = row.name;
    const std::wstring fullName = PathJoin(NativePathFlavor(), livePaths_[panel], name);
    std::wstring target;
    const QtLinkTarget link = QtPlatformLinkTarget(fullName, target);
    if (link == QtLinkTarget::Link || link == QtLinkTarget::Junction)
    {
        ChangeDirTo(panel, target, false, target);
        return;
    }
    if (link == QtLinkTarget::MountPoint)
    {
        ShowError(IDS_ERRORTITLE, PaneFormatOne(Text(IDS_DIRLINK_MOUNT_POINT), fullName));
        return;
    }
    if (isDir)
    {
        ShowError(IDS_ERRORTITLE, Text(IDS_DIRLINK_WRONG_PATH));
        return;
    }
    const QtShortcut shortcut = QtPlatformResolveShortcut(static_cast<std::uintptr_t>(window()->winId()), fullName, target);
    if (shortcut == QtShortcut::GivenUp)
        return;
    if (shortcut == QtShortcut::NotRead)
    {
        ShowError(IDS_ERRORTITLE, PaneFormatOne(Text(IDS_SHORTCUT_INVALID), fullName));
        return;
    }
    const std::wstring root = PathRootTarget(NativePathFlavor(), target);
    if (shortcut == QtShortcut::NoPath || target.empty() ||
        QtPlatformFileSystem().GetFileAttributes(root.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        ShowError(IDS_ERRORTITLE, Text(IDS_SHORTCUT_WRONG_PATH));
        return;
    }
    ChangeDirTo(panel, target, false);
}

namespace
{
std::wstring FormatValues(const std::wstring& format, const std::vector<std::wstring>& values);
}

void QtMainClient::OpenActiveFolder(int panel)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || livePaths_[panel].empty() || LinkedListingUnavailable(panel))
        return;
    const bool tree = (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree;
    if (archive_[panel])
        return;
    if (pluginFs_[panel] && (pluginFs_[panel]->services & PaneFsOpenActiveFolder) == 0)
        return;
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    if (pluginFs_[panel])
    {
        OnPluginFs(panel, [](QtPluginHost& host, const PluginFsPanel& fs) { host.FsOpenActiveFolder(fs.fs, fs.fsName); });
        return;
    }
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    std::wstring item;
    const int caret = box->Caret();
    if (!tree && caret >= 0 && caret < model.RowCount() && model.Row(caret).kind != PaneRowKind::UpDir)
        item = model.Row(caret).name;
    const std::wstring folder = livePaths_[panel];
    std::uint32_t error = 0;
    if (QtPlatformFileSystem().GetFileAttributes(folder.c_str()) == INVALID_FILE_ATTRIBUTES)
        error = std::max<std::uint32_t>(1, SalGetLastError());
    else
        error = QtPlatformOpenFolder(static_cast<std::uintptr_t>(window()->winId()), folder, item);
    if (error != 0)
        ShowError(IDS_ERRORTITLE, FormatValues(Text(IDS_FILEERRORFORMAT),
                                               {item.empty() ? folder : PathJoin(NativePathFlavor(), folder, item), QtPlatformErrorText(error)}));
}

void QtMainClient::OpenWithAssociation(const std::wstring& folder, const std::wstring& name)
{
    if (const std::uint32_t error = QtPlatformOpenFile(static_cast<std::uintptr_t>(window()->winId()), folder, name))
        ShowError(IDS_ERRORTITLE,
                  FormatValues(Text(IDS_FILEERRORFORMAT), {PathJoin(NativePathFlavor(), folder, name), QtPlatformErrorText(error)}));
}

void QtMainClient::ShowMailFailure(const QtMailFailure& failure)
{
    std::wstring text;
    switch (failure.kind)
    {
    case QtMailFailure::Kind::Path: text = PaneFormatOne(Text(IDS_EMAILFILES_PATHERROR), failure.path); break;
    case QtMailFailure::Kind::NoMail: text = Text(IDS_EMAILFILES_MAPIERROR); break;
    case QtMailFailure::Kind::Provider:
        text = Text(IDS_EMAILFILES_PROVIDERERROR);
        if (const size_t at = text.find(L"%u"); at != std::wstring::npos)
            text.replace(at, 2, std::to_wstring(failure.code));
        text = PaneFormatOne(Text(IDS_EMAILFILES_SENDERROR), text);
        break;
    case QtMailFailure::Kind::System: text = PaneFormatOne(Text(IDS_EMAILFILES_SENDERROR), QtPlatformErrorText(failure.code)); break;
    }
    ShowError(IDS_ERRORTITLE, text);
}

void QtMainClient::ShowOperationNotStarted(std::uint32_t error)
{
    ShowError(IDS_ERRORTITLE, PaneFormatOne(Text(IDS_OPERATIONSTARTFAILED), QtPlatformErrorText(error)));
}

void QtMainClient::ShowProperties(int panel)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || livePaths_[panel].empty())
        return;
    if (panel == ActivePanel() && TreeActive())
    {
        if (const auto tree = CaptureOperationItems(panel, CM_PROPERTIES))
            QtPlatformShowProperties(static_cast<std::uintptr_t>(window()->winId()), tree->parent, tree->names);
        return;
    }
    if (panel != ActivePanel() || !PaneEnablerState(MainMenuEnabler::ShowProperties, EnablerFacts()).value_or(false))
        return;
    CancelPanelsUI();
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    std::vector<std::wstring> names;
    for (int i = 0; i < model.RowCount(); i++)
        if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
            names.push_back(model.Row(i).name);
    const int caret = box->Caret();
    if (names.empty() && caret >= 0 && caret < model.RowCount() && model.Row(caret).kind != PaneRowKind::UpDir)
        names.push_back(model.Row(caret).name);
    if (names.empty())
        return;
    StoreOldSelection(panel);
    if (pluginFs_[panel])
    {
        int files = 0, dirs = 0;
        for (int i = 0; i < model.RowCount(); i++)
            if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
                (model.Row(i).kind == PaneRowKind::Dir ? dirs : files)++;
        OnPluginFs(panel, [panel, files, dirs](QtPluginHost& host, const PluginFsPanel& fs) {
            host.FsShowProperties(fs.fs, fs.fsName, SdkPanel(panel), files, dirs);
        });
        return;
    }
    QtPlatformShowProperties(static_cast<std::uintptr_t>(window()->winId()), livePaths_[panel], names);
}

void QtMainClient::OpenWith(int panel, const std::wstring& name)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || livePaths_[panel].empty() || name.empty())
        return;
    workDirectories_.Worked(panel);
    QtPlatformOpenWith(static_cast<std::uintptr_t>(window()->winId()), livePaths_[panel], name);
}

std::vector<QtMenuPopupRow> QtMainClient::FileHistoryRows() const
{
    std::vector<QtMenuPopupRow> rows;
    const std::vector<std::wstring> texts = fileHistory_.MenuTexts(NativePathFlavor(), Text(IDS_FILEHISTORY_VIEW),
                                                                   Text(IDS_FILEHISTORY_EDIT), Text(IDS_FILEHISTORY_OPEN));
    for (size_t i = 0; i < texts.size(); i++)
    {
        QtMenuPopupRow row;
        row.text = texts[i];
        row.id = static_cast<unsigned>(i + 1);
        SalIconPixels icon;
        if (QtShellFileIcon(fileHistory_.Entries()[i].fileName, icon))
            row.icon = icon;
        rows.push_back(row);
    }
    return rows;
}

void QtMainClient::FileHistoryExecute(int index)
{
    const FileHistoryEntry* entry = fileHistory_.At(index);
    if (entry == nullptr)
        return;
    const FileHistoryEntry chosen = *entry;
    const std::wstring folder = PathParent(NativePathFlavor(), chosen.fileName).value_or(std::wstring());
    const std::wstring name = PathLeaf(NativePathFlavor(), chosen.fileName);
    if (folder.empty() || name.empty())
        return;
    if (chosen.kind == FileHistoryKind::Open)
    {
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        OpenWithAssociation(folder, name);
        QGuiApplication::restoreOverrideCursor();
        return;
    }
    const bool edit = chosen.kind == FileHistoryKind::Edit;
    fileHistory_.Add(chosen.kind, chosen.handlerId, chosen.fileName, SameFile);
    if (!edit)
    {
        ViewFile(folder, name, false);
        return;
    }
    EditFile(folder, name, -1);
}

void QtMainClient::ChooseVolume(int panel, const std::wstring& root)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || failureBox_[panel] || root.empty() ||
        WaitForRead(panel, [this, panel, root]() { ChooseVolume(panel, root); }))
        return;
    topIndexMemory_[panel]->Clear();
    PathChange change;
    change.silentCut = true;
    ChangePath(panel, volumeFolders_.FolderFor(root), change);
}

std::wstring QtMainClient::FreeSpaceText(const std::wstring& root) const
{
    constexpr PathFlavor flavor = NativePathFlavor();
    std::wstring folder = root;
    if (folder.empty())
        return std::wstring();
    if (!IsPathSeparator(flavor, folder.back()))
        folder += PathSeparator(flavor);
    std::uint64_t free = 0;
    if (!QtPlatformFileSystem().GetDiskFree(folder.c_str(), &free, nullptr).success)
        return std::wstring();
    return PaneDiskSizeText(free, 0, freeSpaceFormats_.sizeUnits, freeSpaceFormats_.decimal);
}

void QtMainClient::GoToRoot(int panel)
{
    if (listers_[panel] == nullptr)
        return;
    topIndexMemory_[panel]->Clear();
    if (pluginFs_[panel])
    {
        std::wstring root;
        QtPluginHost* host = PluginHost();
        const std::wstring fsName = pluginFs_[panel]->fsName;
        if (host != nullptr && host->FsRootPath(pluginFs_[panel]->fs, root))
            ChangePathToPluginFS(panel, fsName, root, pluginfs::ChangePathPlugin);
        return;
    }
    if (archive_[panel] && !archive_[panel]->inner.empty())
    {
        ChangePathToArchive(panel, archive_[panel]->file, L"", PathChange(), false);
        return;
    }
    ChangePath(panel, PathRootTarget(NativePathFlavor(), livePaths_[panel]), PathChange());
}

int QtMainClient::PanelFromCode(int code) const
{
    switch (code)
    {
    case pluginfs::PanelSource: return pluginSource_ >= 0 ? pluginSource_ : ActivePanel();
    case pluginfs::PanelTarget: return 1 - (pluginSource_ >= 0 ? pluginSource_ : ActivePanel());
    case pluginfs::PanelLeft: return 0;
    case pluginfs::PanelRight: return 1;
    default: return -1;
    }
}

std::uint32_t QtMainClient::PluginProviderMask(int panel, size_t plugin, bool target) const
{
    const auto* host = PluginHost();
    return plugins::PluginProviderEvents(target, archive_[panel] && host && host->HandlesPanelArchive(plugin, archive_[panel]->file),
                                         pluginFs_[panel] && host && plugin < host->Plugins().size() &&
                                             pluginFs_[panel]->owner == host->Plugins()[plugin].instance);
}

std::shared_ptr<const QtPluginPanelView> QtMainClient::ArchivePanelView(int panel)
{
    QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
    if (host == nullptr || !archive_[panel])
        return nullptr;
    const PanelArchive& a = *archive_[panel];
    return host->PanelView(a.tree, a.file, a.inner);
}

void* QtMainClient::PanelPluginData(int panel) const
{
    return panel >= 0 && panel <= 1 && archive_[panel] && archive_[panel]->tree ? archive_[panel]->tree->PluginInterface() : nullptr;
}

std::uintptr_t QtMainClient::PanelPluginFs(int panel) const
{
    return panel >= 0 && panel <= 1 && pluginFs_[panel] ? pluginFs_[panel]->fs : 0;
}

bool QtMainClient::PluginPanelState(int panel, QtPluginPanelState& state) const
{
    if (panel < 0 || panel > 1)
        return false;
    state = QtPluginPanelState();
    if ((panel == 0 ? left_ : right_)->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree)
    {
        const auto* tree = (panel == 0 ? left_ : right_)->TreePane();
        state.path = tree != nullptr ? tree->ActionPath() : std::wstring();
        if (state.path.empty())
            return false;
        const tree::FolderSubject folder = tree::DescribeFolderSubject(state.path);
        if (!pluginItems_ || folder.root)
            return true;
        FileInfo info;
        if (!QtPlatformFileSystem().GetFileInfo(folder.path.c_str(), info).success)
            return false;
        state.path = folder.parent;
        QtPluginPanelItem item;
        item.name = folder.name;
        item.extOffset = folder.name.size();
        item.dir = item.selected = true;
        item.lastWrite = info.lastWriteTime;
        item.attributes = info.attributes;
        state.focused = 0;
        state.items.push_back(std::move(item));
        return true;
    }
    if (filters_[panel].enabled)
        state.filter = filters_[panel].masks;
    state.lastDisk = pluginFs_[panel]   ? lastDisk_[panel]
                     : archive_[panel] ? PathParent(NativePathFlavor(), archive_[panel]->file).value_or(std::wstring())
                                       : livePaths_[panel];
    if (pluginFs_[panel])
    {
        state.pluginFs = true;
        state.path = pluginFs_[panel]->fsName + L':' + pluginFs_[panel]->userPart;
        state.archiveOffset = pluginFs_[panel]->fsName.size();
    }
    else if (archive_[panel])
    {
        state.path = archive_[panel]->file;
        state.archiveOffset = state.path.size();
        if (!archive_[panel]->inner.empty())
            state.path += PathSeparator(NativePathFlavor()) + archive_[panel]->inner;
    }
    else
        state.path = livePaths_[panel];
    const QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const int caret = box->Caret();
    state.focusedUpDir = caret >= 0 && caret < box->Model().RowCount() && box->Model().Row(caret).kind == PaneRowKind::UpDir;
    for (int i = 0; i < box->Model().RowCount(); i++)
    {
        const PaneRowValue& row = box->Model().Row(i);
        if (row.kind == PaneRowKind::UpDir)
            continue;
        if (i == caret)
            state.focused = static_cast<int>(state.items.size());
        QtPluginPanelItem item;
        item.name = row.name;
        item.dosName = row.dosName;
        item.extOffset = row.extOffset;
        item.dir = row.kind == PaneRowKind::Dir;
        item.selected = box->Selected(i);
        item.size = row.size;
        item.lastWrite = row.lastWrite;
        item.attributes = row.attributes;
        state.items.push_back(std::move(item));
    }
    return true;
}

bool QtMainClient::MayLeavePluginFs(int panel)
{
    QtPluginHost* host = PluginHost();
    if (leaveAgreed_ || !pluginFs_[panel] || host == nullptr)
        return true;
    bool keep = false;
    const bool agreed = host->FsTryClose(pluginFs_[panel]->fs, false, pluginfs::TryCloseChangePath, &keep);
    detachFs_[panel] = keep;
    return agreed;
}

int QtMainClient::ViewerIndex(int panel, const std::wstring& file) const
{
    if (pluginFs_[panel] || archive_[panel] || IsTreePanel(panel) ||
        (!file.empty() && !QtPlatformPathsEqual(PathParent(NativePathFlavor(), file).value_or(std::wstring()), livePaths_[panel])))
        return -1;
    const auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const std::wstring name = PathLeaf(NativePathFlavor(), file);
    for (int row = 0, at = 0; row < box->Model().RowCount(); row++)
        if (box->Model().Row(row).kind == PaneRowKind::File)
        {
            if (file.empty() ? row == box->Caret() : QtPlatformPathsEqual(box->Model().Row(row).name, name))
                return at;
            at++;
        }
    return -1;
}

int QtMainClient::ViewerStep(int panel, bool previous, bool preferSelected, const std::wstring& masks, const std::wstring& current, int& index,
                             std::wstring& file) const
{
    using sally::viewer::OtherFileStep;
    if (pluginFs_[panel] || archive_[panel] || IsTreePanel(panel) ||
        (!current.empty() && !QtPlatformPathsEqual(PathParent(NativePathFlavor(), current).value_or(std::wstring()), livePaths_[panel])))
        return -1;
    const auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    std::vector<sally::viewer::OtherFile> files;
    bool selected = false;
    for (int row = 0; row < box->Model().RowCount(); row++)
        if (box->Model().Row(row).kind == PaneRowKind::File)
        {
            files.push_back({box->Model().Row(row).name, box->Selected(row)});
            selected = selected || box->Selected(row);
        }
    MaskGroup group;
    int error = 0;
    if (!group.Prepare(masks, false, error))
        return 0;
    const bool only = preferSelected && selected;
    int at = -1;
    if (index == -1 || current.empty())
    {
        for (int i = 0; i < static_cast<int>(files.size()); i++)
        {
            const int place = previous ? static_cast<int>(files.size()) - 1 - i : i;
            const auto& candidate = files[static_cast<size_t>(place)];
            if ((candidate.selected || !only) && group.Agree(candidate.name.c_str(), nullptr, QtPlatformMaskFolds()))
            {
                at = place;
                break;
            }
        }
    }
    else
        at = sally::viewer::OtherFileIndex(
            files, PathLeaf(NativePathFlavor(), current), index,
            previous ? (only ? OtherFileStep::PreviousSelected : OtherFileStep::Previous) : (only ? OtherFileStep::NextSelected : OtherFileStep::Next),
            group, QtPlatformMaskFolds(), [](const std::wstring& a, const std::wstring& b) { return QtPlatformPathsEqual(a, b); });
    if (at < 0)
        return 0;
    index = at;
    file = PathJoin(NativePathFlavor(), livePaths_[panel], files[static_cast<size_t>(at)].name);
    return 1;
}

std::optional<bool> QtMainClient::ViewerSelected(int panel, const std::wstring& file, std::optional<bool> select)
{
    const int index = file.empty() ? -1 : ViewerIndex(panel, file);
    auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    for (int row = 0, at = 0; index >= 0 && row < box->Model().RowCount(); row++)
        if (box->Model().Row(row).kind == PaneRowKind::File && at++ == index)
        {
            if (select && box->Selected(row) != *select)
                box->SetRowSelected(row, *select);
            return box->Selected(row);
        }
    return {};
}

void QtMainClient::PluginSecurityIcon(int panel, bool show, bool locked, const std::wstring& tooltip)
{
    using Lock = QtDirectoryLine::Lock;
    QtDirectoryLine* line = (panel == 0 ? left_ : right_)->DirectoryLine();
    line->SetLock(!show ? Lock::None : locked ? Lock::Closed : Lock::Open, tooltip);
    line->SetLockClicked([this, panel] {
        QTimer::singleShot(0, this, [this, panel] {
            if (QtPluginHost* host = PluginHost(); host != nullptr && pluginFs_[panel])
                host->FsSecurityInfo(pluginFs_[panel]->fs);
        });
    });
}

bool QtMainClient::PluginViewCopy(const std::wstring& file, bool alternate, int with)
{
    ViewFile(PathParent(NativePathFlavor(), file).value_or(std::wstring()), PathLeaf(NativePathFlavor(), file), alternate, -1, with);
    return true;
}

int QtMainClient::PluginStartBusy(int panel, const std::wstring& tooltip, int delay)
{
    return (panel == 0 ? left_ : right_)->DirectoryLine()->StartBusy(tooltip, delay);
}

bool QtMainClient::PluginStopBusy(int number) { return left_->DirectoryLine()->StopBusy(number) || right_->DirectoryLine()->StopBusy(number); }

int QtMainClient::PluginChangePath(int panel, const std::wstring& path, const std::wstring& focusName, int topIndex, bool diskOnly)
{
    constexpr int success = 0, invalidPath = 1, cannotClose = 4;
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || TabBusy(panel))
        return cannotClose;
    PathChange change;
    change.focusName = focusName;
    change.top = topIndex;
    std::wstring fsName;
    if (ChangeDirIsPluginPath(path, &fsName) && TreeShown(panel))
    {
        if (diskOnly)
            return invalidPath;
        OpenOrdinaryTab(panel, {tabs::LocationKind::PluginFS, fsName, path.substr(path.find(L':') + 1)});
        return success;
    }
    if (ChangeDirIsPluginPath(path, &fsName))
        return !diskOnly && ChangePluginTabPath(panel, fsName, path.substr(path.find(L':') + 1), pluginfs::ChangePathPlugin, change) ? success
                                                                                                                                    : invalidPath;
    FileInfo info;
    const bool folder = QtPlatformFileSystem().GetFileInfo(path.c_str(), info).success && (info.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (!folder && (diskOnly || !SplitArchive(path)))
        return invalidPath;
    if (!MayLeavePluginFs(panel))
        return cannotClose;
    QScopedValueRollback<bool> agreed(leaveAgreed_, true);
    ChangePath(panel, path, change);
    return success;
}

void QtMainClient::PluginLeaveFs(int panel)
{
    constexpr int invalidPath = 1;
    if (panel < 0 || panel > 1)
        return;
    for (std::optional<std::wstring> folder = lastDisk_[panel]; folder && !folder->empty(); folder = PathParent(NativePathFlavor(), *folder))
        if (PluginChangePath(panel, *folder, {}, -1, true) != invalidPath)
            return;
    ChangeToRescuePath(panel);
}

void QtMainClient::PluginFocusName(int panel, const std::wstring& folder, const std::wstring& name)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr)
        return;
    if (QWidget* top = window())
    {
        if (top->isMinimized())
            top->showNormal();
        top->raise();
        top->activateWindow();
    }
    if (!pluginFs_[panel] && !archive_[panel] && !IsTreePanel(panel) && QtPlatformPathsEqual(livePaths_[panel], folder))
        (panel == 0 ? left_ : right_)->ItemsBox()->FocusName(name);
    else
        PluginChangePath(panel, folder, name, -1, false);
}

void QtMainClient::PluginRefresh(int panel, bool force)
{
    if (panel < 0 || panel > 1)
        return;
    if (force && archive_[panel])
        archive_[panel]->size = archive_[panel]->lastWrite = ~std::uint64_t(0);
    RefreshPanel(panel);
}

void QtMainClient::PluginSelectItem(int panel, int item, bool select)
{
    if (panel < 0 || panel > 1 || IsTreePanel(panel) || LinkedListingUnavailable(panel))
        return;
    auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    for (int row = 0, at = 0; row < box->Model().RowCount(); row++)
        if (box->Model().Row(row).kind != PaneRowKind::UpDir && (item < 0 || at++ == item) && box->Selected(row) != select)
            box->SetRowSelected(row, select);
}

void QtMainClient::PluginFocusItem(int panel, int item)
{
    if (panel < 0 || panel > 1 || item < 0 || IsTreePanel(panel) || LinkedListingUnavailable(panel))
        return;
    auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    for (int row = 0, at = 0; row < box->Model().RowCount(); row++)
        if (box->Model().Row(row).kind != PaneRowKind::UpDir && at++ == item)
            return box->FocusName(box->Model().Row(row).name);
}

int QtMainClient::PluginTopItem(int panel) const
{
    return panel < 0 || panel > 1 || IsTreePanel(panel) ? 0 : (panel == 0 ? left_ : right_)->ItemsBox()->TopIndex();
}

void QtMainClient::PluginPathChanged(const std::wstring& path, bool subfolders)
{
    const bool ofFileSystem = ChangeDirIsPluginPath(path);
    for (int panel = 0; panel < 2; panel++)
        if (pluginFs_[panel])
        {
            if (QtPluginHost* host = PluginHost())
                host->FsPathChanged(pluginFs_[panel]->fs, pluginFs_[panel]->fsName, path, subfolders);
        }
        else if (!ofFileSystem && !IsTreePanel(panel))
        {
            std::optional<std::wstring> shown = DiskFolder(panel);
            while (subfolders && shown && !QtPlatformPathsEqual(*shown, path))
                shown = PathParent(NativePathFlavor(), *shown);
            if (shown && QtPlatformPathsEqual(*shown, path))
                RefreshPanel(panel);
        }
    PruneDetachedFs();
    const std::vector<PluginFsPanel> kept = detachedFs_;
    for (const PluginFsPanel& open : kept)
        if (QtPluginHost* host = PluginHost())
            host->FsPathChanged(open.fs, open.fsName, path, subfolders);
}

std::vector<std::wstring>* QtMainClient::PluginHistory(int id)
{
    switch (id)
    {
    case 1: return &quickRenameHistory_;
    case 2: return &copyHistory_;
    case 3: return &createDirHistory_;
    case 4: return &changeDirHistory_;
    case 5: return &editNewHistory_;
    case 6: return &convertHistory_;
    default: return nullptr;
    }
}

void QtMainClient::DropPluginFs(int panel)
{
    if (!pluginFs_[panel])
        return;
    PluginFsPanel left = *pluginFs_[panel];
    pluginFs_[panel].reset();
    const bool keep = std::exchange(detachFs_[panel], false);
    (panel == 0 ? left_ : right_)->DirectoryLine()->ClearSigns();
    QtPluginHost* host = PluginHost();
    if (host == nullptr)
        return;
    if (!keep)
    {
        host->FsClose(left.fs);
        return;
    }
    host->FsCurrentPath(left.fs, left.userPart);
    left.upDir.reset();
    const std::uintptr_t fs = left.fs;
    detachedFs_.push_back(std::move(left));
    host->FsEvent(fs, pluginfs::EventDetached, static_cast<std::uint32_t>(SdkPanel(panel)));
}

void QtMainClient::PruneDetachedFs()
{
    QtPluginHost* host = PluginHost();
    detachedFs_.erase(std::remove_if(detachedFs_.begin(), detachedFs_.end(),
                                     [host](const PluginFsPanel& kept) {
                                         size_t plugin = 0;
                                         return host == nullptr || !host->FsPlugin(kept.fs, plugin) || host->Plugins()[plugin].instance != kept.owner;
                                     }),
                      detachedFs_.end());
}

std::uintptr_t QtMainClient::DetachedFsFor(int panel, const std::wstring& fsName, const std::wstring& userPart)
{
    PruneDetachedFs();
    QtPluginHost* host = PluginHost();
    size_t plugin = 0;
    int index = 0;
    if (detachedFs_.empty() || host == nullptr || !host->FindFsName(fsName, plugin, index))
        return 0;
    const auto owner = host->Plugins()[plugin].instance;
    const auto takes = [&](const PluginFsPanel& open) { return open.owner == owner && host->FsIsOurPath(open.fs, open.fsNameIndex, index, userPart); };
    if (pluginFs_[panel] && takes(*pluginFs_[panel]))
        return 0;
    const std::vector<PluginFsPanel> kept = detachedFs_;
    for (const PluginFsPanel& open : kept)
        if (takes(open))
            return open.fs;
    return 0;
}

bool QtMainClient::CloseDetachedFs(std::uintptr_t fs, int reason, bool ask)
{
    PruneDetachedFs();
    QtPluginHost* host = PluginHost();
    const auto find = [this, fs] { return std::find_if(detachedFs_.begin(), detachedFs_.end(), [fs](const PluginFsPanel& kept) { return kept.fs == fs; }); };
    if (host == nullptr || find() == detachedFs_.end())
        return false;
    if (!host->FsTryClose(fs, false, reason))
    {
        const auto kept = find();
        if (!ask || kept == detachedFs_.end())
            return false;
        std::wstring text = Text(IDS_FSFORCECLOSE);
        for (const wchar_t* place : {L"%ls", L"%s"})
            if (const size_t at = text.find(place); at != std::wstring::npos)
            {
                text.replace(at, std::wcslen(place), kept->fsName + L":" + kept->userPart);
                break;
            }
        if (QtMessageBox::ShellDecision(Text(IDS_QUESTION), text, QtSystemIcon::Question, QtControls(), window(), QtMessageBoxButtons::YesNo) != 6)
            return false;
        host->FsTryClose(fs, true, reason);
    }
    const auto kept = find();
    if (kept == detachedFs_.end())
        return true;
    detachedFs_.erase(kept);
    host->FsClose(fs);
    return true;
}

int QtMainClient::AttachPluginFs(int panel, std::uintptr_t fs, const std::wstring& focusName)
{
    PathChange how;
    how.focusName = focusName;
    return AttachPluginFsPath(panel, fs, std::wstring(), std::nullopt, pluginfs::ChangePathRefresh, std::move(how));
}

int QtMainClient::AttachPluginFsPath(int panel, std::uintptr_t fs, const std::wstring& fsName, const std::optional<std::wstring>& userPart,
                                     int mode, PathChange how)
{
    constexpr int success = 0, invalidPath = 1, cannotClose = 4;
    QtPluginHost* host = PluginHost();
    if (host == nullptr || panel < 0 || panel > 1 || listers_[panel] == nullptr || TabBusy(panel))
        return cannotClose;
    PruneDetachedFs();
    const auto find = [this, fs] { return std::find_if(detachedFs_.begin(), detachedFs_.end(), [fs](const PluginFsPanel& kept) { return kept.fs == fs; }); };
    if (find() == detachedFs_.end())
        return invalidPath;
    CancelPanelsUI();
    if (!MayLeavePluginFs(panel))
        return cannotClose;
    if (find() == detachedFs_.end())
        return invalidPath;
    PluginFsPanel open = *find();
    std::wstring name = fsName.empty() ? open.fsName : fsName;
    int index = open.fsNameIndex;
    size_t plugin = 0;
    if (!fsName.empty() && !host->FindFsName(fsName, plugin, index))
        return invalidPath;
    bool cut = false;
    std::wstring cutFile;
    DiskListing listing;
    bool hasUpDir = false;
    DiskListingEntry upDir;
    const auto list = [&] {
        listing = DiskListing();
        return host->FsList(fs, false, listing, hasUpDir, upDir);
    };
    const bool listed = (!userPart && list()) || (host->FsChangePath(fs, open.fsNameIndex, name, index, userPart.value_or(open.userPart), mode, false,
                                                                     cut, cutFile) &&
                                                  list());
    if (find() == detachedFs_.end())
        return invalidPath;
    if (!listed)
    {
        detachFs_[panel] = false;
        CloseDetachedFs(fs, pluginfs::TryCloseAttachFailure, false);
        return invalidPath;
    }
    detachedFs_.erase(find());
    RememberWhereLeft(panel);
    DropPluginFs(panel);
    archive_[panel].reset();
    open.fsName = name;
    open.fsNameIndex = index;
    host->FsCurrentPath(fs, open.userPart);
    open.services = host->FsServices(fs);
    pluginFs_[panel] = open;
    if (cut)
        how.focusName = cutFile;
    topIndexMemory_[panel]->Clear();
    ShowPluginFsListing(panel, listing, hasUpDir, upDir, how);
    const std::uint32_t code = static_cast<std::uint32_t>(SdkPanel(panel));
    host->FsEvent(fs, pluginfs::EventAttached, code);
    host->FsEvent(fs, pluginfs::EventPathChanged, code);
    return success;
}

bool QtMainClient::ChangePathToPluginFS(int panel, const std::wstring& fsName, const std::wstring& userPart, int mode,
                                        bool isRefresh, const std::wstring& focusName)
{
    PathChange how;
    how.isRefresh = isRefresh;
    how.focusName = focusName;
    return ChangePluginTabPath(panel, fsName, userPart, mode, std::move(how));
}

bool QtMainClient::ChangePluginTabPath(int panel, const std::wstring& fsName, const std::wstring& userPart, int mode,
                                       PathChange how)
{
    QtPluginHost* host = PluginHost();
    if (host == nullptr || panel < 0 || panel > 1 || listers_[panel] == nullptr)
        return false;
    if (TabBusy(panel) && !how.tabDestination)
        return false;
    QScopedValueRollback<bool> staging(launchingTab_[panel], launchingTab_[panel] || how.tabDestination.has_value());
    if (inactiveRefresh_[panel].CancelTimer())
        ++inactiveTimer_[panel];
    if (!how.isRefresh)
        CancelPanelsUI();
    size_t plugin = 0;
    int fsNameIndex = 0;
    if (!host->FindFsName(fsName, plugin, fsNameIndex))
        return false;
    std::wstring name = fsName;
    bool cut = false;
    std::wstring cutFile;
    DiskListing listing;
    bool hasUpDir = false;
    DiskListingEntry upDir;
    const auto owner = host->Plugins()[plugin].instance;
    const bool same = pluginFs_[panel] && pluginFs_[panel]->owner == owner &&
                      host->FsIsOurPath(pluginFs_[panel]->fs, pluginFs_[panel]->fsNameIndex, fsNameIndex, userPart);
    if (same)
    {
        PluginFsPanel& open = *pluginFs_[panel];
        if (!host->FsChangePath(open.fs, open.fsNameIndex, name, fsNameIndex, userPart, mode, how.isRefresh, cut, cutFile) ||
            !host->FsList(open.fs, how.isRefresh, listing, hasUpDir, upDir))
            return false;
        if (!pluginFs_[panel] || pluginFs_[panel]->fs != open.fs)
            return false;
        RememberWhereLeft(panel);
        open.fsName = name;
        open.fsNameIndex = fsNameIndex;
        host->FsCurrentPath(open.fs, open.userPart);
        open.services = host->FsServices(open.fs);
        if (cut)
            how.focusName = cutFile;
        ShowPluginFsListing(panel, listing, hasUpDir, upDir, how);
        host->FsEvent(open.fs, pluginfs::EventPathChanged, static_cast<std::uint32_t>(panel == 0 ? pluginfs::PanelLeft : pluginfs::PanelRight));
        return true;
    }
    if (!MayLeavePluginFs(panel))
        return false;
    const std::uintptr_t fs = host->OpenFs(plugin, fsName, fsNameIndex);
    if (fs == 0)
        return false;
    if (!host->FsChangePath(fs, fsNameIndex, name, fsNameIndex, userPart, mode, false, cut, cutFile) ||
        !host->FsList(fs, false, listing, hasUpDir, upDir))
    {
        host->FsClose(fs);
        return false;
    }
    RememberWhereLeft(panel);
    DropPluginFs(panel);
    archive_[panel].reset();
    PluginFsPanel shown;
    shown.owner = owner;
    shown.fs = fs;
    shown.fsName = name;
    shown.fsNameIndex = fsNameIndex;
    host->FsCurrentPath(fs, shown.userPart);
    shown.services = host->FsServices(fs);
    shown.opened = ++fsOpened_;
    pluginFs_[panel] = shown;
    if (cut)
        how.focusName = cutFile;
    topIndexMemory_[panel]->Clear();
    ShowPluginFsListing(panel, listing, hasUpDir, upDir, how);
    const std::uint32_t code = static_cast<std::uint32_t>(panel == 0 ? pluginfs::PanelLeft : pluginfs::PanelRight);
    host->FsEvent(fs, pluginfs::EventOpened, code);
    host->FsEvent(fs, pluginfs::EventPathChanged, code);
    return true;
}

void QtMainClient::ShowPluginFsListing(int panel, const DiskListing& listing, bool hasUpDir, const DiskListingEntry& upDir,
                                       const PathChange& how)
{
    const PluginFsPanel& open = *pluginFs_[panel];
    const std::wstring path = open.fsName + L":" + open.userPart;
    QtPanel* owner = panel == 0 ? left_ : right_;
    QtPanelItemsBox* box = owner->ItemsBox();
    PendingRead& p = pending_[panel];
    p.active = true;
    p.asked = path;
    p.path = path;
    p.previous = livePaths_[panel];
    if (!ChangeDirIsPluginPath(p.previous))
        lastDisk_[panel] = p.previous;
    if (!QtPlatformPathsEqual(p.path, p.previous))
    {
        oldSelection_[panel].Clear();
        if (hiddenNames_[panel] != nullptr)
        {
            hiddenNames_[panel].reset();
            ApplyHiddenNames(panel);
        }
    }
    p.previousTop = box->TopIndex();
    p.previousCaret = box->Caret();
    p.cutError = 0;
    p.change = how;
    if (how.prepareTab)
        how.prepareTab();
    livePaths_[panel] = path;
    if (!how.isRefresh)
        listingSource_[panel]++;
    ShowLinePath(panel);
    QtDirectoryLineContent line = owner->DirectoryLine()->Content();
    if (!line.size.empty())
    {
        line.size.clear();
        owner->DirectoryLine()->SetContent(line);
    }
    if (commandLine_ != nullptr && (panel == 0) == LeftActive())
        SyncCommandLine();
    if (!how.isRefresh || how.tabDestination || path != p.previous)
        box->ExpectFolder(path, how.focusName, how.focusIndex, how.top);
    Hold(panel, true);
    pluginFs_[panel]->upDir = hasUpDir ? std::optional<DiskListingEntry>(upDir) : std::nullopt;
    listers_[panel]->RequestListed(QtPaneLister::Provider::PluginFS, path, listing, pluginFs_[panel]->upDir, hasUpDir,
                                   PluginHost() != nullptr ? PluginHost()->FsPanelView(pluginFs_[panel]->fs) : nullptr);
    Watch(panel, false);
    if (panelsChanged_)
        panelsChanged_();
}

void QtMainClient::ExecuteOnPluginFs(int panel, int row)
{
    QtPluginHost* host = PluginHost();
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (host == nullptr || !pluginFs_[panel] || row < 0 || row >= model.RowCount())
        return;
    const PaneRowValue& value = model.Row(row);
    DiskListingEntry item;
    item.name = value.kind == PaneRowKind::UpDir ? std::wstring(L"..") : value.name;
    item.size = value.size;
    item.attributes = value.attributes;
    item.lastWriteTime = value.lastWrite;
    const int isDir = value.kind == PaneRowKind::UpDir ? 2 : value.kind == PaneRowKind::Dir ? 1 : 0;
    ExecutePluginFsItem(panel, item, isDir);
}

void QtMainClient::ExecutePluginFsItem(int panel, const DiskListingEntry& item, int isDir)
{
    Hold(panel, true);
    QTimer::singleShot(0, this, [this, panel, item, isDir] {
        QtPluginHost* host = PluginHost();
        if (host != nullptr && pluginFs_[panel])
        {
            const PluginFsPanel open = *pluginFs_[panel];
            host->FsExecute(open.fs, panel == 0 ? pluginfs::PanelLeft : pluginfs::PanelRight, open.fsName, open.fsNameIndex,
                            item, isDir);
        }
        if (!pending_[panel].active)
            Hold(panel, false);
    });
}

std::vector<QtMainClient::PluginFsDriveRow> QtMainClient::PluginFsDriveRows(int panel) const
{
    QtPluginHost* host = PluginHost();
    std::vector<PluginFsDriveRow> rows;
    if (host == nullptr)
        return rows;
    std::vector<PluginFsPanel> open;
    for (int side = 0; side < 2; side++)
        if (pluginFs_[side])
            open.push_back(*pluginFs_[side]);
    for (const PluginFsPanel& kept : detachedFs_)
        if (size_t plugin = 0; host->FsPlugin(kept.fs, plugin) && host->Plugins()[plugin].instance == kept.owner)
            open.push_back(kept);
    std::sort(open.begin(), open.end(), [](const PluginFsPanel& a, const PluginFsPanel& b) { return a.opened < b.opened; });
    std::vector<sally::disconnect::Row> texts;
    std::vector<std::wstring> rest;
    for (const PluginFsPanel& fs : open)
    {
        PluginFsDriveRow row;
        if (!host->FsChangeDriveItem(fs.fs, fs.fsName, row.title))
            continue;
        row.fs = fs.fs;
        row.own = pluginFs_[panel] && pluginFs_[panel]->fs == fs.fs;
        row.otherPanel = !row.own && pluginFs_[1 - panel] && pluginFs_[1 - panel]->fs == fs.fs;
        const size_t first = row.title.find(L'\t');
        const size_t second = first == std::wstring::npos ? first : row.title.find(L'\t', first + 1);
        sally::disconnect::Row text;
        text.path = row.title.substr(0, second);
        texts.push_back(std::move(text));
        rest.push_back(second == std::wstring::npos ? std::wstring() : row.title.substr(second));
        rows.push_back(std::move(row));
    }
    sally::disconnect::NumberEqualPaths(texts, 0);
    for (size_t i = 0; i < rows.size(); i++)
        rows[i].title = texts[i].path + rest[i];
    return rows;
}

void QtMainClient::ChoosePluginFsRow(int panel, std::uintptr_t fs)
{
    if (pluginFs_[panel] && pluginFs_[panel]->fs == fs)
        RefreshPanel(panel);
    else
        AttachPluginFs(panel, fs, std::wstring());
}

void QtMainClient::RunPluginDriveItem(int panel, size_t plugin, const std::shared_ptr<const int>& owner, bool fromBar)
{
    if (QtPluginHost* host = PluginHost())
    {
        if ((!fromBar && panel != ActivePanel()) || plugin >= host->Plugins().size() || host->Plugins()[plugin].instance != owner ||
            !host->Plugins()[plugin].showInDrive)
            return;
        host->ExecuteChangeDriveItem(plugin, fromBar ? (panel == 0 ? pluginfs::PanelLeft : pluginfs::PanelRight) : pluginfs::PanelSource);
    }
}

void QtMainClient::PluginDriveItemMenu(int panel, std::uintptr_t fs, size_t plugin, const std::shared_ptr<const int>& owner, bool fromBar,
                                       const QPoint& global)
{
    QtPluginHost* host = PluginHost();
    if (host == nullptr)
        return;
    PluginFsPanel shown;
    const bool detached = fs != 0 && !(pluginFs_[panel] && pluginFs_[panel]->fs == fs);
    if (fs != 0)
    {
        PruneDetachedFs();
        if (!detached)
            shown = *pluginFs_[panel];
        for (const PluginFsPanel& kept : detachedFs_)
            if (detached && kept.fs == fs)
                shown = kept;
        if (shown.fs == 0 || !host->FsPlugin(fs, plugin))
            return;
    }
    else if (plugin >= host->Plugins().size() || host->Plugins()[plugin].instance != owner || !host->Plugins()[plugin].showInDrive)
        return;
    host->ChangeDriveItemMenu(plugin, fromBar ? SdkPanel(panel) : static_cast<int>(pluginfs::PanelSource), global.x(), global.y(), shown.fs,
                              shown.fsName, shown.fsNameIndex, detached);
}

#ifndef _WIN32
void QtMainClient::DriveShellMenu(const std::wstring&, const QPoint&)
{
}
#endif

bool QtMainClient::ClosePluginFileSystems()
{
    QtPluginHost* host = PluginHost();
    if (host == nullptr)
        return true;
    for (int panel = 0; panel < 2; panel++)
        if (pluginFs_[panel] && !host->FsTryClose(pluginFs_[panel]->fs, false, pluginfs::TryCloseUnload))
            return false;
    PruneDetachedFs();
    while (!detachedFs_.empty())
        if (!CloseDetachedFs(detachedFs_.back().fs, pluginfs::TryCloseUnloadDetached, true))
            return false;
    detachFs_[0] = detachFs_[1] = false;
    for (int panel = 0; panel < 2; panel++)
    {
        if (listers_[panel] != nullptr)
            listers_[panel]->CancelPending();
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        const bool pluginRows = box->Model().Generation().pluginView != nullptr ||
                                (reading_[panel].deferred && reading_[panel].deferred->pluginView != nullptr);
        if (!archive_[panel] && !pluginFs_[panel] && !pluginRows)
            continue;
        std::wstring disk = livePaths_[panel];
        if (archive_[panel])
            disk = PathParent(NativePathFlavor(), archive_[panel]->file).value_or(QtPaneStartFolder(L""));
        else if (pluginFs_[panel])
            disk = QtPaneStartFolder(L"");
        DropPluginFs(panel);
        PathChange change;
        change.silentCut = true;
        change.internalMove = true;
        ChangePath(panel, disk, change);
        if (archive_[panel] || pluginFs_[panel])
            return false;
        if (listers_[panel] != nullptr)
        {
            listers_[panel]->CancelPending();
            reading_[panel].deferred.reset();
            reading_[panel].asking = false;
            auto rows = std::make_shared<const QtPaneGeneration>(
                ListPaneFolder(QtPlatformFileSystem(), livePaths_[panel], listers_[panel]->Latest(),
                               listers_[panel]->Options(), {}));
            if (rows->rows.status == DiskListingStatus::Failed)
            {
                Delivered(panel, std::move(rows));
                return false;
            }
            Delivered(panel, std::move(rows));
        }
    }
    return true;
}

void QtMainClient::ChangePath(int panel, const std::wstring& asked, const PathChange& change)
{
    if ((change.linkRequest && !CurrentLinkRequest(panel, *change.linkRequest)) || (change.stillValid && !change.stillValid()))
        return;
    if (TabBusy(panel) && !change.tabDestination)
        return;
    if (TreeChangePath(panel, asked, change))
        return;
    if (!change.isRefresh && OfferArchiveClose(panel, asked, [this, panel, asked, change] { ChangePath(panel, asked, change); }))
        return;
    std::wstring fsName;
    if (ChangeDirIsPluginPath(asked, &fsName))
    {
        const size_t colon = asked.find(L':');
        size_t plugin = 0;
        int index = 0;
        QtPluginHost* host = PluginHost();
        const std::uintptr_t kept = !change.isRefresh && !change.tabDestination && !change.linkRequest && !change.pairingDestination
                                        ? DetachedFsFor(panel, fsName, asked.substr(colon + 1)) : 0;
        if (kept != 0)
            AttachPluginFsPath(panel, kept, fsName, asked.substr(colon + 1), pluginfs::ChangePathPlugin, change);
        else if (host != nullptr && host->FindFsName(fsName, plugin, index))
            ChangePluginTabPath(panel, fsName, asked.substr(colon + 1),
                                change.isRefresh ? pluginfs::ChangePathRefresh : pluginfs::ChangePathPlugin, change);
        else if (change.tabDestination)
            ShowError(IDS_ERRORCHANGINGDIR, FormatPathError(Text(IDS_PATHERRORFORMAT), asked, Text(IDS_NOTPLUGINFS)));
        return;
    }
    if (!MayLeavePluginFs(panel))
        return;
    const auto* exact = change.linkRequest ? &change.linkRequest->Location :
                        change.pairingDestination ? &*change.pairingDestination : nullptr;
    if (exact && exact->Kind == tabs::LocationKind::Archive)
    {
        OpenArchiveLater(panel, exact->Primary, exact->Secondary, change, false);
        return;
    }
    if (archiverHost_ && !change.rejectTabPath)
    {
        FileInfo info;
        const FileResult r = QtPlatformFileSystem().GetFileInfo(asked.c_str(), info);
        if (!r.success || (info.attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            if (const std::optional<sally::archives::ArchivePathSplit> split = SplitArchive(asked))
            {
                OpenArchiveLater(panel, split->archive, split->inner, change, false);
                return;
            }
    }
    if (inactiveRefresh_[panel].CancelTimer())
        ++inactiveTimer_[panel];
    constexpr PathFlavor flavor = NativePathFlavor();
    if (!change.isRefresh)
        CancelPanelsUI();
    RememberWhereLeft(panel);
    IFileSystem& fs = QtPlatformFileSystem();
    std::wstring path = asked;
    PathChange how = change;
    std::uint32_t cutError = 0;
    for (;;)
    {
        FileInfo info;
        const FileResult r = fs.GetFileInfo(path.c_str(), info);
        if (r.success && (info.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
            break;
        const std::uint32_t error = r.success ? ERROR_DIRECTORY : r.errorCode;
        if (how.rejectTabPath)
        {
            how.rejectTabPath(error);
            return;
        }
        const std::optional<std::wstring> parent = PathErrorCutsToParent(error) || error == ERROR_DIRECTORY
                                                       ? PathParent(flavor, path)
                                                       : std::nullopt;
        if (!parent)
        {
            if (how.clearMemoryOnFailure)
                topIndexMemory_[panel]->Clear();
            if (!how.isRefresh && !how.silentCut)
                ShowError(IDS_ERRORTITLE, QtPlatformErrorText(error));
            return;
        }
        cutError = error;
        path = *parent;
        how.focusName.clear();
        how.focusIndex = -1;
        how.top = -1;
    }
    QtPanel* owner = panel == 0 ? left_ : right_;
    QtPanelItemsBox* box = owner->ItemsBox();
    PendingRead& p = pending_[panel];
    p.active = true;
    p.asked = asked;
    p.path = PathTrimTrailingSeparators(flavor, path);
    p.previous = livePaths_[panel];
    if (!QtPlatformPathsEqual(p.path, p.previous) && !how.swapped)
    {
        oldSelection_[panel].Clear();
        if (hiddenNames_[panel] != nullptr)
        {
            hiddenNames_[panel].reset();
            ApplyHiddenNames(panel);
        }
    }
    if (!how.finishTab && workDirectories_.Leave(panel, p.previous, p.path, how.isRefresh))
        UpdateWorkingDirectoryArrows();
    p.previousTop = box->TopIndex();
    p.previousCaret = box->Caret();
    p.cutError = cutError;
    p.change = how;
    if (how.prepareTab)
        how.prepareTab();
    archive_[panel].reset();
    DropPluginFs(panel);
    livePaths_[panel] = p.path;
    if (!cutFolder_.empty())
        ApplyCutMarks();
    if (!how.isRefresh)
        listingSource_[panel]++;
    ShowLinePath(panel);
    if (commandLine_ != nullptr && (panel == 0) == LeftActive())
        SyncCommandLine();
    box->ExpectFolder(p.path, how.focusName, how.focusIndex, how.top);
    Hold(panel, true);
    if (!how.preparedListing)
        Read(panel, p.path);
    else
        RefreshFreeSpace(panel, p.path, true);
    if (!QtPlatformPathsEqual(p.path, p.previous))
        suppressAutoRefresh_[panel] = false;
    if (!suppressAutoRefresh_[panel])
        Watch(panel, false);
    if (panelsChanged_)
        panelsChanged_();
    if (how.preparedListing)
    {
        p.change.preparedListing.reset();
        Delivered(panel, std::move(how.preparedListing));
    }
}

void QtMainClient::Hold(int panel, bool held)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    box->SetHeld(held);
    if (held)
        return;
    std::vector<HeldKey> keys;
    keys.swap(heldKeys_[panel]);
    for (size_t i = 0; i < keys.size(); i++)
    {
        if (ActivePanel() != panel || Endpoint(panel, (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab()) != keys[i].origin)
            continue;
        if (pending_[panel].active)
        {
            heldKeys_[panel].push_back(std::move(keys[i]));
            continue;
        }
        PanelKey(keys[i].event.get());
    }
    std::vector<std::function<void()>> commands;
    commands.swap(heldCommands_[panel]);
    for (size_t i = 0; i < commands.size(); i++)
    {
        if (pending_[panel].active)
        {
            heldCommands_[panel].push_back(std::move(commands[i]));
            continue;
        }
        commands[i]();
    }
}

bool QtMainClient::WaitForRead(int panel, std::function<void()> command)
{
    if (!pending_[panel].active)
        return false;
    heldCommands_[panel].push_back(std::move(command));
    return true;
}

void QtMainClient::Read(int panel, const std::wstring& path)
{
    if (pluginFs_[panel] && path == livePaths_[panel])
    {
        const PluginFsPanel open = *pluginFs_[panel];
        if (!ChangePathToPluginFS(panel, open.fsName, open.userPart, pluginfs::ChangePathRefresh, true))
            Hold(panel, false);
        return;
    }
    if (archive_[panel] && QtPlatformPathsEqual(path, livePaths_[panel]))
    {
        PanelArchive& a = *archive_[panel];
        FileInfo info;
        const FileResult r = QtPlatformFileSystem().GetFileInfo(a.file.c_str(), info);
        if (!r.success || info.size != a.size || info.lastWriteTime != a.lastWrite)
        {
            PathChange refresh;
            refresh.isRefresh = true;
            ChangePathToArchive(panel, a.file, a.inner, refresh, false);
            return;
        }
        HideFreeSpace(panel);
        DiskListingEntry up;
        up.name = L"..";
        up.lastWriteTime = a.lastWrite;
        const sally::archives::ArchiveNode* folder = a.tree->Find(a.inner);
        listers_[panel]->RequestListed(QtPaneLister::Provider::Archive, path, sally::archives::ArchiveTree::List(folder != nullptr ? *folder : a.tree->Root()), up,
                                       true, ArchivePanelView(panel));
        return;
    }
    RefreshFreeSpace(panel, path, true);
    Reading& r = reading_[panel];
    r.active = true;
    r.started = QDateTime::currentMSecsSinceEpoch();
    const int serial = ++r.serial;
    listers_[panel]->Request(path);
    QTimer::singleShot(WaitWindowDelayMs, this, [this, panel, serial] {
        if (reading_[panel].active && reading_[panel].serial == serial && !reading_[panel].asking &&
            window()->isActiveWindow())
            ShowWaitWindow(panel);
    });
}

void QtMainClient::HideFreeSpace(int panel)
{
    if (spec_.freeSpaceRecorded)
        return;
    QtPanel* owner = panel == 0 ? left_ : right_;
    QtDirectoryLineContent line = owner->DirectoryLine()->Content();
    if (!line.size.empty())
    {
        line.size.clear();
        owner->DirectoryLine()->SetContent(line);
    }
}

void QtMainClient::RefreshFreeSpace(int panel, const std::wstring& path, bool otherToo)
{
    if (spec_.freeSpaceRecorded || listers_[panel] == nullptr || path.empty())
        return;
    constexpr PathFlavor flavor = NativePathFlavor();
    IFileSystem& fs = QtPlatformFileSystem();
    std::wstring folder = path;
    if (!IsPathSeparator(flavor, folder.back()))
        folder += PathSeparator(flavor);
    std::uint64_t free = 0;
    const bool known = fs.GetDiskFree(folder.c_str(), &free, nullptr).success;
    std::wstring size = known ? PaneDiskSizeText(free, 0, freeSpaceFormats_.sizeUnits, freeSpaceFormats_.decimal) : std::wstring();
    QtPanel* owner = panel == 0 ? left_ : right_;
    QtDirectoryLineContent line = owner->DirectoryLine()->Content();
    if (line.size != size)
    {
        line.size = std::move(size);
        owner->DirectoryLine()->SetContent(line);
    }
    if (!otherToo)
        return;
    const int other = 1 - panel;
    const std::wstring otherPath = livePaths_[other];
    FileInfo info;
    if (listers_[other] != nullptr && !otherPath.empty() && PathsHaveTheSameRoot(flavor, path.c_str(), otherPath.c_str()) &&
        fs.GetFileInfo(otherPath.c_str(), info).success)
        RefreshFreeSpace(other, otherPath, false);
}

void QtMainClient::ShowWaitWindow(int panel)
{
    Reading& r = reading_[panel];
    if (r.waitWindow != nullptr)
    {
        r.waitWindow->show();
        return;
    }
    std::wstring text = Text(IDS_READINGPATHESC);
    const size_t at = text.find(L"%s");
    if (at != std::wstring::npos)
        text.replace(at, 2, livePaths_[panel]);
    const QtControlColors& c = QtControls().Colors();
    const SalRgb face = dark_ ? DialogDarkBackground : c.systemFace;
    const SalRgb ink = dark_ ? DialogDarkText : c.windowText;
    auto* wait = new QtWaitWindow(text, envFont_, QColor(face.R, face.G, face.B), QColor(ink.R, ink.G, ink.B), this,
                                  [this, panel] {
                                      if (!reading_[panel].asking)
                                          AskStopReading(panel);
                                  });
    r.waitWindow = wait;
    wait->show();
}

void QtMainClient::HideWaitWindow(int panel)
{
    Reading& r = reading_[panel];
    if (r.waitWindow != nullptr)
    {
        r.waitWindow->hide();
        r.waitWindow->deleteLater();
        r.waitWindow = nullptr;
    }
}

void QtMainClient::AskStopReading(int panel)
{
    if (spec_.catalog == nullptr)
        return;
    Reading& r = reading_[panel];
    r.asking = true;
    if (r.waitWindow != nullptr)
        r.waitWindow->hide();
    const PromptRequest request = MakePromptRequest(PromptMethod::AskYesNoCancel, Text(IDS_QUESTION).c_str(),
                                                    Text(IDS_READDIRTERMINATED).c_str());
    QtPresentPrompt(request, *spec_.catalog, QtControls(), window(),
                        [this, panel](int command, bool) {
                            const PromptAnswer answer = PromptAnswerFor(PromptMethod::AskYesNoCancel, command);
                            Reading& rr = reading_[panel];
                            rr.asking = false;
                            rr.started = QDateTime::currentMSecsSinceEpoch();
                            if (answer == PromptAnswer::Yes && listers_[panel] != nullptr)
                                listers_[panel]->StopKeeping();
                            else if (answer == PromptAnswer::No)
                            {
                                suppressAutoRefresh_[panel] = true;
                                if (notifier_ != nullptr)
                                    notifier_->RemoveWatch(&listers_[panel]);
                            }
                            if (rr.deferred != nullptr)
                            {
                                std::shared_ptr<const QtPaneGeneration> rows = std::move(rr.deferred);
                                rr.deferred.reset();
                                Delivered(panel, std::move(rows));
                            }
                            else if (rr.active && rr.waitWindow != nullptr && window()->isActiveWindow())
                                rr.waitWindow->show();
                        });
}

void QtMainClient::Delivered(int panel, std::shared_ptr<const QtPaneGeneration> rows)
{
    {
        Reading& r = reading_[panel];
        if (r.asking)
        {
            r.deferred = std::move(rows);
            return;
        }
        r.active = false;
        HideWaitWindow(panel);
        if (!pending_[panel].active && !heldCommands_[panel].empty())
            QTimer::singleShot(0, this, [this, panel] {
                if (!pending_[panel].active && !reading_[panel].active)
                    Hold(panel, false);
            });
    }
    QtPanel* owner = panel == 0 ? left_ : right_;
    QtPanelItemsBox* box = owner->ItemsBox();
    PendingRead& p = pending_[panel];
    const bool changed = p.active && rows->path == p.path;
    if (changed)
    {
        p.active = false;
        if (p.change.finishTab)
        {
            auto finish = std::move(p.change.finishTab);
            p.change.prepareTab = {};
            finish(rows->rows.status != DiskListingStatus::Failed);
            if (rows->rows.status != DiskListingStatus::Failed && p.change.queuedTabCommand)
            {
                const unsigned command = p.change.queuedTabCommand;
                const auto tab = owner->TabStrip()->tabs.ActiveTab().Id;
                heldCommands_[panel].push_back([this, panel, owner, tab, command] {
                    if (owner->TabStrip()->tabs.ActiveTab().Id == tab)
                        TabCommand(panel, command, tab);
                });
            }
            if (rows->rows.status == DiskListingStatus::Failed)
            {
                recoveringTab_[panel] = true;
                heldKeys_[panel].clear();
                heldCommands_[panel].clear();
            }
        }
        if (rows->rows.status != DiskListingStatus::Failed)
            QTimer::singleShot(0, this, [this, panel] {
                if (!pending_[panel].active)
                    Hold(panel, false);
            });
    }
    if (!changed && rows->rows.status == DiskListingStatus::Failed && !p.active && rows->path == livePaths_[panel])
    {
        if (VolumeGone(panel))
        {
            ChangeToRescuePath(panel);
            return;
        }
        PathChange quiet;
        quiet.isRefresh = listed_[panel];
        quiet.silentCut = true;
        quiet.internalMove = true;
        ChangePath(panel, livePaths_[panel], quiet);
        return;
    }
    if (changed && rows->rows.status == DiskListingStatus::Failed && p.change.isRefresh)
    {
        const std::optional<std::wstring> parent = PathParent(NativePathFlavor(), p.path);
        box->SetGeneration(std::move(rows));
        if (VolumeGone(panel))
        {
            p.active = false;
            ChangeToRescuePath(panel);
            return;
        }
        if (parent)
        {
            PathChange quiet;
            quiet.isRefresh = true;
            ChangePath(panel, *parent, quiet);
        }
        else
            Hold(panel, false);
        return;
    }
    if (changed && rows->rows.status == DiskListingStatus::Failed)
    {
        const std::uint32_t error = rows->rows.osError;
        box->SetGeneration(std::move(rows));
        const PendingRead failed = p;
        failureBox_[panel] = true;
        ShowError(IDS_ERRORTITLE, QtPlatformErrorText(error), [this, panel, failed] {
            failureBox_[panel] = false;
            if (recoveringTab_[panel] && !failed.previous.empty())
            {
                PathChange back;
                back.fromHistory = true;
                back.focusIndex = failed.previousCaret;
                back.top = failed.previousTop;
                const auto& source = (panel == 0 ? left_ : right_)->TabStrip()->tabs.ActiveTab();
                back.focusName = source.FocusedName;
                back.tabSelection = source.SelectedNames;
                back.tabDestination = failed.previous;
                recoveringTab_[panel] = false;
                ChangePath(panel, failed.previous, back);
                return;
            }
            if (failed.change.clearMemoryOnFailure)
                topIndexMemory_[panel]->Clear();
            const std::optional<std::wstring> parent = PathParent(NativePathFlavor(), failed.path);
            if (!parent)
            {
                Hold(panel, false);
                return;
            }
            PathChange back;
            back.fromHistory = failed.change.fromHistory;
            if (QtPlatformPathsEqual(*parent, failed.previous))
            {
                back.focusIndex = failed.previousCaret;
                back.top = failed.previousTop;
            }
            ChangePath(panel, *parent, back);
        });
        return;
    }
    owner->DirectoryLine()->SetHidden(rows->rows.hidden.files, rows->rows.hidden.dirs);
    hiddenReasons_[panel] = rows->rows.hidden.reasons;
    const bool listed = rows->rows.status != DiskListingStatus::Failed && rows->path == livePaths_[panel];
    if (rows->rows.status != DiskListingStatus::Failed)
    {
        if (!listed_[panel])
            workDirectories_.Started(panel);
        listed_[panel] = true;
        if (rows->path == livePaths_[panel] && !QtPlatformVolumeId(livePaths_[panel], listedVolume_[panel]))
            listedVolume_[panel] = 0;
    }
    box->SetGeneration(std::move(rows), listed && changed && p.change.focusFirstNew);
    if (inactiveReading_[panel])
    {
        inactiveReading_[panel] = false;
        inactiveRefresh_[panel].Ended(Ticks(), QtPlatformPathsEqual(livePaths_[panel], inactivePath_[panel]));
    }
    FolderRead(panel);
    if (listed && !(changed && (p.change.fromHistory || p.change.noHistory)))
    {
        std::unique_ptr<PathHistoryEntry> entry(new PathHistoryEntry);
        entry->path = livePaths_[panel];
        history_[panel].Add(std::move(entry), [](const PathHistoryEntry& a, const PathHistoryEntry& b) {
            return QtPlatformPathsEqual(a.path, b.path);
        });
        if (historyChanged_)
            historyChanged_();
    }
    if (listed)
    {
        const bool manual = changed && !p.change.isRefresh && !p.change.swapped && !p.change.tabDestination && p.previous != p.path;
        if (manual)
            owner->TabStrip()->tabs.ActiveTab().AdoptTreeCompanion();
        CaptureTab(panel);
        if (manual && owner->TabStrip()->tabs.ActiveTab().PairKey)
            CommitLinkedLocation(panel);
        owner->RefreshTabStrip(alwaysShowTabs_);
        const int active = LeftActive() ? 0 : 1;
        for (int side : {1 - active, active})
            if (!pending_[side].active && listed_[side] && !livePaths_[side].empty())
                volumeFolders_.Remember(DiskFolder(side));
        if (owner->TabStrip()->tabs.ActiveTab().PendingLocation)
            QTimer::singleShot(0, this, [this, panel] { ApplyLinkedLocation(panel); });
    }
    if (!changed)
        return;
    if (p.change.tabSelection && p.change.tabDestination && QtPlatformPathsEqual(*p.change.tabDestination, p.path))
    {
        const auto& names = *p.change.tabSelection;
        box->ApplySelection([&names](bool, const std::wstring& name, bool) {
            return std::find(names.begin(), names.end(), name) != names.end();
        });
    }
    else if (!p.change.selection.empty())
    {
        const std::vector<std::pair<bool, std::wstring>> names = p.change.selection;
        box->ApplySelection([&names](bool dir, const std::wstring& name, bool) {
            return std::find(names.begin(), names.end(), std::make_pair(dir, name)) != names.end();
        });
    }
    if (p.change.pushTop >= 0)
        topIndexMemory_[panel]->Push(p.previous, p.change.pushTop);
    if (p.cutError != 0 && !p.change.isRefresh && !p.change.silentCut)
    {
        if (p.change.clearMemoryOnFailure)
            topIndexMemory_[panel]->Clear();
        ShowError(IDS_ERRORCHANGINGDIR, FormatPathError(Text(IDS_PATHERRORFORMAT), p.asked, QtPlatformErrorText(p.cutError)));
    }
}

std::wstring QtMainClient::Text(std::uint32_t id) const
{
    const std::wstring* s = spec_.catalog != nullptr ? spec_.catalog->FindStringPointer(id) : nullptr;
    return s != nullptr ? *s : std::wstring();
}

void QtMainClient::StopRefresh(bool stop)
{
    if (stop)
    {
        if (++refreshHolds_ == 1 && notifier_)
            notifier_->SuspendNotifications();
        return;
    }
    if (refreshHolds_ == 0 || --refreshHolds_ != 0)
        return;
    if (notifier_)
        notifier_->ResumeNotifications();
    for (int panel = 0; panel < 2; ++panel)
    {
        if (!deferredRefresh_[panel])
            continue;
        const auto source = *deferredRefresh_[panel];
        deferredRefresh_[panel].reset();
        QTimer::singleShot(0, this, [this, panel, source]
                           {
            if (source == listingSource_[panel] && !pending_[panel].active)
                RefreshPanel(panel); });
    }
}

void QtMainClient::ShowError(std::uint32_t titleId, const std::wstring& text, std::function<void()> closed)
{
    QtMessageBox::Start(Text(titleId), text, QtSystemIcon::Exclamation, QtControls(), window(),
                        [closed](int) {
                            if (closed)
                                closed();
                        });
}

void QtMainClient::EndModalRename()
{
    modalRename_ = false;
    QTimer::singleShot(0, this, [this] { ResumeTreeFollows(); });
    if (notifier_)
        notifier_->ResumeNotifications();
    for (int panel = 0; panel < 2; ++panel)
        if (modalRefresh_[panel])
        {
            modalRefresh_[panel] = false;
            RefreshPanel(panel);
        }
}

void QtMainClient::QuickRename()
{
    if (LinkedListingUnavailable(ActivePanel()))
        return;
    const int panel = ActivePanel();
    if (TreeActive())
    {
        auto tree = TreeActionSubject(panel, CM_RENAMEFILE);
        if (!tree || !spec_.catalog || !QtQuickRenameDialog::Template(*spec_.catalog))
            return;
        modalRename_ = true;
        if (notifier_) notifier_->SuspendNotifications();
        workDirectories_.Worked(panel);
        ShowQuickRename(panel, tree->name, tree->name, true, tree);
        return;
    }
    auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const int row = box->Caret();
    if (!modalRename_ && !failureBox_[panel] && listers_[panel] != nullptr && (reading_[panel].active || pending_[panel].active))
    {
        if (!quickRenameWaits_[panel])
        {
            quickRenameWaits_[panel] = true;
            heldCommands_[panel].push_back([this, panel] {
                quickRenameWaits_[panel] = false;
                if (ActivePanel() == panel)
                    QuickRename();
            });
        }
        return;
    }
    if (modalRename_ || failureBox_[panel] || listers_[panel] == nullptr ||
        !PaneQuickRenameCanBegin(true, row, box->Model().RowCount(),
            box->Model().RowCount() > 0 && box->Model().Row(0).kind == PaneRowKind::UpDir) ||
        spec_.catalog == nullptr || QtQuickRenameDialog::Template(*spec_.catalog) == nullptr)
        return;
    workDirectories_.Worked(panel);
    CancelPanelsUI();
    const auto name = box->Model().Row(row).name;
    const bool directory = box->Model().Row(row).kind != PaneRowKind::File;
    const auto standard = [this, panel, name, directory] {
        modalRename_ = true;
        if (notifier_)
            notifier_->SuspendNotifications();
        ShowQuickRename(panel, name, name, directory);
    };
    if (!PluginRenames(panel, row, standard))
        standard();
}

bool QtMainClient::PluginRenames(int panel, int row, std::function<void()> standard)
{
    if (!pluginFs_[panel])
        return false;
    const PluginFsPanel fs = *pluginFs_[panel];
    if (auto* host = PluginHost(); host == nullptr || !(host->FsServices(fs.fs) & PaneFsQuickRename))
        return true;
    const PaneRowValue& value = (panel == 0 ? left_ : right_)->ItemsBox()->Model().Row(row);
    QTimer::singleShot(0, this, [this, panel, fs, name = value.name, directory = value.kind != PaneRowKind::File, standard = std::move(standard)] {
        QtPluginHost* host = PluginHost();
        if (host == nullptr || !pluginFs_[panel] || pluginFs_[panel]->fs != fs.fs)
            return;
        std::wstring renamed;
        bool cancel = false;
        const bool ok = host->FsQuickRename(fs.fs, fs.fsName, 1, name, directory, renamed, cancel);
        if (ok && !cancel)
        {
            if (!renamed.empty())
                (panel == 0 ? left_ : right_)->ItemsBox()->SetNextFocusName(renamed);
            RefreshPanel(panel);
        }
        else if (!ok && !cancel)
            standard();
    });
    return true;
}

void QtMainClient::ShowQuickRename(int panel, const std::wstring& source, const std::wstring& typed, bool directory, std::optional<TreeSubject> tree)
{
    auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    int row = -1;
    for (int i = 0; !tree && i < box->Model().RowCount(); ++i)
        if (box->Model().Row(i).name == source)
            row = i;
    if ((!tree && row < 0) || (tree && !TreeSubjectCurrent(panel, *tree)))
    {
        EndModalRename();
        return;
    }
    const bool temporarySelection = !tree && box->SelectedCount() == 0;
    if (temporarySelection)
        box->SetRowSelected(row, true);
    auto* dialog = new QtQuickRenameDialog(*spec_.catalog, tree ? tree->path : source, directory, typed, quickRenameHistory_, QtControls(), tree ? window() : box);
    dialog->setObjectName("quickRenameDialog");
    dialog->Open([this, dialog, box, panel, row, source, directory, temporarySelection, tree](int answer) {
        const auto value = dialog->Value();
        dialog->deleteLater();
        if (temporarySelection)
            for (int i = 0; i < box->Model().RowCount(); ++i)
                if (box->Model().Row(i).name == source)
                    box->SetRowSelected(i, false);
        if (answer != 1)
        {
            EndModalRename();
            return;
        }
        CommitQuickRename(panel, row, value, [this, panel, source, value, directory, tree](bool close) {
            if (close)
                EndModalRename();
            else
                ShowQuickRename(panel, source, value, directory, tree);
        }, tree);
    });
    dialog->SelectName(directory, configGeneral_.quickRenameSelectAll);
}

void QtMainClient::ApplyNtfsState(int panel, bool encryption, bool enable)
{
    const PlatformCapabilities plat = CurrentPlatformCapabilities();
    if (encryption ? !plat.supportsNtfsEncryption : !plat.supportsNtfsCompression)
        return;
    if (panel < 0 || panel > 1 || modalRename_ || build_ || listers_[panel] == nullptr || livePaths_[panel].empty() ||
        archive_[panel] || pluginFs_[panel])
        return;
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    bool inTree = false;
    const auto tree = TreeItem(panel, encryption ? (enable ? CM_ENCRYPT : CM_DECRYPT) : (enable ? CM_COMPRESS : CM_UNCOMPRESS), inTree);
    if (inTree && !tree)
        return;
    std::vector<int> rows;
    for (int i = 0; !inTree && i < model.RowCount(); i++)
        if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
            rows.push_back(i);
    if (!inTree && rows.empty())
    {
        const int caret = box->Caret();
        if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
            return;
        rows.push_back(caret);
    }
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    if (!inTree)
        StoreOldSelection(panel);
    const std::wstring folder = tree ? tree->parent : livePaths_[panel];
    constexpr PathFlavor flavor = NativePathFlavor();
    IFileSystem& fs = QtPlatformFileSystem();

    std::function<void(const std::wstring&, bool)> applyTree = [&](const std::wstring& path, bool isDir) {
        std::uint32_t err = 0;
        if (encryption)
            QtPlatformSetNtfsEncryption(path, enable, &err);
        else
            QtPlatformSetNtfsCompression(path, enable, &err);
        if (!isDir)
            return;
        std::wstring pattern = path;
        if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/')
            pattern += flavor == PathFlavor::Windows ? L'\\' : L'/';
        pattern += flavor == PathFlavor::Windows ? L"*.*" : L"*";
        WIN32_FIND_DATAW data{};
        HANDLE h = fs.FindFirstFile(pattern.c_str(), &data);
        if (h == INVALID_HANDLE_VALUE)
            return;
        do
        {
            const std::wstring leaf = data.cFileName;
            if (leaf != L"." && leaf != L"..")
                applyTree(PathJoin(flavor, path, leaf), (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
        } while (fs.FindNextFile(h, &data));
        fs.CloseFind(h);
    };

    if (tree)
        applyTree(PathJoin(flavor, folder, tree->names.front()), true);
    for (int row : rows)
    {
        const PaneRowValue& r = model.Row(row);
        applyTree(PathJoin(flavor, folder, r.name), r.kind != PaneRowKind::File);
    }
    RefreshPanel(panel);
}

void QtMainClient::ShowSecurityPermissions(int panel)
{
    if (!CurrentPlatformCapabilities().supportsNtfsPermissions)
        return;
    if (panel < 0 || panel > 1 || modalRename_ || build_ || listers_[panel] == nullptr || livePaths_[panel].empty() ||
        archive_[panel] || pluginFs_[panel])
        return;
    if ((panel == 0 ? left_ : right_)->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree)
    {
        if (const auto tree = TreeActionSubject(panel, CM_SEC_PERMISSIONS))
        {
            workDirectories_.Worked(panel);
            QtPlatformShowSecurityPermissions(static_cast<std::uintptr_t>(window()->winId()), tree->path);
        }
        return;
    }
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    int targetRow = -1;
    for (int i = 0; i < model.RowCount(); i++)
        if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
        {
            targetRow = i;
            break;
        }
    if (targetRow < 0)
    {
        const int caret = box->Caret();
        if (caret >= 0 && caret < model.RowCount() && model.Row(caret).kind != PaneRowKind::UpDir)
            targetRow = caret;
    }
    if (targetRow < 0)
        return;
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    StoreOldSelection(panel);
    const std::wstring full = PathJoin(NativePathFlavor(), livePaths_[panel], model.Row(targetRow).name);
    QtPlatformShowSecurityPermissions(static_cast<std::uintptr_t>(window()->winId()), full);
}

void QtMainClient::CreateDir(int panel)
{
    if (modalRename_ || LinkedListingUnavailable(panel) || spec_.catalog == nullptr || QtCreateDirectoryDialog::Template(*spec_.catalog) == nullptr)
        return;
    workDirectories_.Worked(panel);
    std::optional<TreeSubject> tree;
    if ((panel ? right_ : left_)->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree)
    {
        tree = TreeActionSubject(panel, CM_CREATEDIR);
        if (!tree) return;
    }
    if (!tree && archive_[panel])
        return;
    if (!tree && pluginFs_[panel])
    {
        const PluginFsPanel fsPanel = *pluginFs_[panel];
        QtPluginHost* host = PluginHost();
        if (host == nullptr || (host->FsServices(fsPanel.fs) & PaneFsCreateDir) == 0)
            return;
        CancelPanelsUI();
        QTimer::singleShot(0, this, [this, panel, host, fsPanel] {
            if (!pluginFs_[panel] || pluginFs_[panel]->fs != fsPanel.fs)
                return;
            std::wstring suggested;
            bool cancel = false;
            if (host->FsCreateDir(fsPanel.fs, fsPanel.fsName, 1, suggested, cancel) || cancel)
            {
                RefreshPanel(panel);
                return;
            }
            modalRename_ = true;
            if (notifier_)
                notifier_->SuspendNotifications();
            ShowCreateDir(panel, suggested);
        });
        return;
    }
    CancelPanelsUI();
    modalRename_ = true;
    if (notifier_)
        notifier_->SuspendNotifications();
    ShowCreateDir(panel, std::wstring(), tree);
}

void QtMainClient::SuggestPaths(QtDialogHost& dialog, int panel, bool files, bool newName, bool archiveFolders) const
{
    if (!configGeneral_.suggestPathNames)
        return;
    QtPathSuggestionOptions options;
    if (!archive_[panel] && !pluginFs_[panel])
        options.baseDirectory = livePaths_[panel];
    options.files = files;
    options.isArchive = [this](const std::wstring& name) { return IsArchiveName(name); };
    options.appendSeparator = newName;
    options.acceptOnlyWhileShown = newName || files;
    if (archiveFolders)
        for (const int side : {0, 1})
        {
            if (!archive_[side] || !archive_[side]->tree || (side == 1 && archive_[0] && archive_[0]->file == archive_[1]->file))
                continue;
            Sally::PathCompletion::ArchiveFolderTree tree;
            tree.Archive = archive_[side]->file;
            size_t copied = 0;
            std::vector<std::pair<std::wstring, const archives::ArchiveNode*>> pending = {{std::wstring(), &archive_[side]->tree->Root()}};
            while (!pending.empty() && copied < Sally::PathCompletion::MaxArchiveFolders)
            {
                const auto [inner, node] = pending.back();
                pending.pop_back();
                auto& names = tree.Children[Sally::PathCompletion::FoldArchiveKey(inner)];
                for (const auto& folder : node->dirs)
                {
                    if (++copied > Sally::PathCompletion::MaxArchiveFolders)
                        break;
                    names.push_back(folder->entry.name);
                    pending.emplace_back(inner.empty() ? folder->entry.name : inner + L"\\" + folder->entry.name, folder.get());
                }
            }
            options.archives.push_back(std::move(tree));
        }
    QtAttachPathSuggestions(dialog, IDE_PATH, std::move(options));
}

void QtMainClient::ShowCreateDir(int panel, const std::wstring& typed, std::optional<TreeSubject> tree)
{
    auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    auto* dialog = new QtCreateDirectoryDialog(*spec_.catalog, typed, createDirHistory_, QtControls(), tree ? window() : box);
    dialog->setObjectName("createDirectoryDialog");
    SuggestPaths(*dialog, panel, false, true, false);
    dialog->Open([this, dialog, panel, tree](int answer) {
        const std::wstring value = dialog->Value();
        dialog->deleteLater();
        if (answer != 1 || listers_[panel] == nullptr || livePaths_[panel].empty())
        {
            EndModalRename();
            return;
        }
        if (tree && !TreeSubjectCurrent(panel, *tree))
        {
            EndModalRename();
            ShowError(IDS_ERRORCREATINGDIR, Text(IDS_ACTION_UNAVAILABLE));
            return;
        }
        CreateDirTyped(panel, value, tree);
    });
}

void QtMainClient::EditNewFile(int panel)
{
    if (modalRename_ || spec_.catalog == nullptr || QtEditNewFileDialog::Template(*spec_.catalog) == nullptr ||
        listers_[panel] == nullptr || livePaths_[panel].empty())
        return;
    workDirectories_.Worked(panel);
    CancelPanelsUI();
    modalRename_ = true;
    if (notifier_)
        notifier_->SuspendNotifications();
    const QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    const int caret = box->Caret();
    EditNewFocus focus = EditNewFocus::None;
    std::wstring name;
    if (caret >= 0 && caret < model.RowCount() && model.Row(caret).kind != PaneRowKind::UpDir)
    {
        focus = model.Row(caret).kind == PaneRowKind::File ? EditNewFocus::File : EditNewFocus::Directory;
        name = model.Row(caret).name;
    }
    const std::wstring offered = EditNewSuggestion(useEditNewDefault_, editNewDefault_, focus, name, Text(IDS_EDITNEWFILE_DEFAULTNAME));
    ShowEditNew(panel, offered, EditNewSelectionEnd(configGeneral_.editNewSelectAll, offered));
}

void QtMainClient::ShowEditNew(int panel, const std::wstring& offered, int selectionEnd)
{
    auto* box = (panel == 0 ? left_ : right_)->ItemsBox();
    auto openMenu = [this](const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen) {
        if (openMenu_)
            openMenu_(rows, QPoint(button.right() + 1, button.top()), std::move(chosen));
    };
    auto defaults = [this, panel](unsigned command, const std::wstring& text) -> std::uint32_t {
        if (command == 1)
        {
            if (const std::uint32_t problem = EditNewDefaultProblem(NativePathFlavor(), text, livePaths_[panel]))
                return problem;
            useEditNewDefault_ = true;
            editNewDefault_ = text;
        }
        else if (command == 2)
        {
            useEditNewDefault_ = true;
            editNewDefault_ = Text(IDS_EDITNEWFILE_DEFAULTNAME);
        }
        else
        {
            useEditNewDefault_ = false;
            editNewDefault_.clear();
        }
        if (spec_.persistEditNewDefault)
            spec_.persistEditNewDefault(useEditNewDefault_, editNewDefault_);
        return 0;
    };
    auto* dialog = new QtEditNewFileDialog(*spec_.catalog, offered, selectionEnd, editNewHistory_, openMenu, defaults, QtControls(), box);
    dialog->setObjectName("editNewFileDialog");
    dialog->Open([this, dialog, panel](int answer) {
        const std::wstring value = dialog->Value();
        dialog->deleteLater();
        if (answer != 1 || listers_[panel] == nullptr || livePaths_[panel].empty())
        {
            EndModalRename();
            return;
        }
        EditNewTyped(panel, value);
    });
}

void QtMainClient::EditNewTyped(int panel, const std::wstring& typed)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    NewDirectoryPlan plan;
    NewDirectoryFailure failure;
    const std::wstring folder = livePaths_[panel];
    if (!NewDirectoryPrepare(flavor, typed, folder.c_str(), plan, &failure,
                             [](wchar_t drive) { return std::wstring(1, static_cast<wchar_t>(std::towupper(drive))) + L":\\"; }))
    {
        const std::wstring shown = failure.stage == NewDirectoryFailure::kResolve && failure.errorTextId == IDS_PATHISINVALID
                                       ? failure.path
                                       : typed;
        ShowError(IDS_ERRORTITLE, Text(static_cast<std::uint32_t>(failure.errorTextId)),
                  [this, panel, shown] { ShowEditNew(panel, shown, -1); });
        return;
    }
    IFileSystem& fs = QtPlatformFileSystem();
    if (fs.GetFileAttributes(plan.parentPath.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        const std::uint32_t error = SalGetLastError();
        const bool missing = error == 0 || error == ERROR_DIRECTORY || error == ERROR_FILE_NOT_FOUND ||
                             error == ERROR_PATH_NOT_FOUND || error == ERROR_BAD_PATHNAME;
        ShowError(IDS_ERRORTITLE, missing ? PaneFormatOne(Text(IDS_DIRNAMEINVALID), plan.parentPath) : QtPlatformErrorText(error),
                  [this] { EndModalRename(); });
        return;
    }
    const std::wstring full = plan.fullPath.c_str();
    auto edit = [this, panel, plan, full] {
        (panel == 0 ? left_ : right_)->ItemsBox()->SetNextFocusName(plan.nextFocus);
        std::wstring folderOf = full, leaf = full;
        if (NewDirectoryCutParent(flavor, folderOf))
        {
            const size_t slash = full.rfind(PathSeparator(flavor));
            leaf = slash == std::wstring::npos ? full : full.substr(slash + 1);
        }
        fileHistory_.Add(FileHistoryKind::Edit, 0, full, SameFile);
        EditFile(folderOf, leaf, -1);
        for (int side = 0; side < 2; side++)
            if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], plan.parentPath))
                modalRefresh_[side] = true;
        EndModalRename();
    };
    DWORD error = ERROR_SUCCESS;
    if (NewDirectoryLeafInvalid(flavor, full))
        error = ERROR_INVALID_NAME;
    else
    {
        HANDLE h = fs.CreateFile(full.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE)
        {
            fs.CloseFileHandle(h);
            edit();
            return;
        }
        error = SalGetLastError();
        if (error == 0)
            error = ERROR_ACCESS_DENIED;
    }
    if (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS)
    {
        QtMessageBox::Start(L"Confirm Overwrite", L"\n" + Text(IDS_EDITNEWALREADYEX), QtSystemIcon::Question, QtControls(), window(),
                            [this, edit](int answer) {
                                if (answer == 6)
                                    edit();
                                else
                                    EndModalRename();
                            },
                            QtMessageBoxButtons::YesNoDefaultNo);
        return;
    }
    ShowError(IDS_ERRORTITLE, QtPlatformErrorText(error), [this, panel, full] { ShowEditNew(panel, full, -1); });
}

void QtMainClient::CaptureMenuUndoTarget()
{
    menuUndoTarget_ = CurrentUndoTarget();
}

QWidget* QtMainClient::CurrentUndoTarget() const
{
    if (editMode_)
        return commandLine_;
    auto* box = (LeftActive() ? left_ : right_)->ItemsBox();
    return box->QuickRenaming() ? nullptr : box;
}

std::function<void()> QtMainClient::MenuUndoAction()
{
    return [self = QPointer<QtMainClient>(this), target = menuUndoTarget_]
    {
        if (self && target)
            self->ExecuteUndo(target.data());
    };
}

bool QtMainClient::CanUndo(QWidget* target) const
{
    if (!target)
        return false;
    const bool text = target == commandLine_;
    const auto focus = text ? sally::undo::Focus::Text : (target == left_->ItemsBox() || target == right_->ItemsBox()) ? sally::undo::Focus::Panel
                                                                                                                       : sally::undo::Focus::Other;
    const bool busy = modalRename_ || undoInProgress_ || !operationsQueue_.Empty() || RunningProgressCount() != 0;
    return (text || CurrentPlatformCapabilities().supportsShellFileUndo) &&
           sally::undo::UndoItemEnabled(focus, text && commandLine_->CanUndo(), busy);
}

void QtMainClient::ExecuteUndo(QWidget* target)
{
    if (!CanUndo(target))
        return;
    if (target == commandLine_)
    {
        commandLine_->Undo();
        return;
    }

    undoInProgress_ = true;
    QTimer::singleShot(0, this, &QtMainClient::ExecutePanelUndo);
}

void QtMainClient::ExecutePanelUndo()
{
    if (modalRename_ || !operationsQueue_.Empty() || RunningProgressCount() != 0)
    {
        undoInProgress_ = false;
        return;
    }
    QPointer<QtMainClient> self(this);
    bool confirmed = false;
    const auto decide = [&](bool available, const std::wstring& caption) {
        if (!self)
            return false;
        confirmed = sally::undo::DecideFileUndo(available, caption, Text(IDS_MENU_EDIT_UNDO), Text(IDS_UNDO_NOTHING),
            Text(IDS_UNDO_CONFIRM), [this](bool question, const std::wstring& title, const std::wstring& message) {
                return QtMessageBox::ShellDecision(title, message, question ? QtSystemIcon::Question : QtSystemIcon::Asterisk,
                    QtControls(), window(), question ? QtMessageBoxButtons::YesNo : QtMessageBoxButtons::Ok) == 6  ;
            },
            [&] { return self && !modalRename_ && operationsQueue_.Empty() && RunningProgressCount() == 0; });
        return confirmed;
    };
    const auto error = QtPlatformShellUndo(static_cast<std::uintptr_t>(window()->winId()), decide);
    if (!self)
        return;
    undoInProgress_ = false;
    if (confirmed)
        for (int side = 0; side < 2; side++)
            if (listers_[side] != nullptr)
                RefreshPanel(side);
    if (error != 0 && error != ERROR_CANCELLED && error != 0x800704C7u)
        ShowError(IDS_ERRORTITLE, Text(IDS_UNDO_FAILED));
}

void QtMainClient::PasteShortcut(int panel, const std::wstring& folder)
{
    if (listers_[panel] == nullptr || livePaths_[panel].empty() || archive_[panel] || pluginFs_[panel])
        return;
    const std::vector<std::wstring> paths = ClipboardFiles(QGuiApplication::clipboard()->mimeData(), nullptr);
    if (paths.empty())
        return;
    workDirectories_.Worked(panel);
    CancelPanelsUI();
    MakeLinks(panel, folder.empty() ? livePaths_[panel] : folder, paths);
}

std::vector<QtMenuPopupRow> QtMainClient::NewMenuRows()
{
#ifdef _WIN32
    return ShellNewMenuRows();
#endif
    newTemplates_.clear();
    if (listers_[ActivePanel()] != nullptr)
        newTemplates_ = QtPlatformNewTemplates();
    std::vector<QtMenuPopupRow> rows;
    for (size_t i = 0; i < newTemplates_.size() && CM_NEWMENU_MIN + i <= CM_NEWMENU_MAX; i++)
    {
        QtMenuPopupRow row;
        std::wstring name = PathLeaf(NativePathFlavor(), newTemplates_[i]);
        const size_t dot = name.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0)
            name.resize(dot);
        row.text = name;
        row.id = static_cast<unsigned>(CM_NEWMENU_MIN + i);
        rows.push_back(row);
    }
    if (rows.empty())
    {
        QtMenuPopupRow none;
        none.text = Text(IDS_NEWISNOTAVAILABLE);
        none.unavailable = true;
        rows.push_back(none);
    }
    return rows;
}

std::vector<QtMenuPopupRow> QtMainClient::WindowsTerminalRows()
{
    std::vector<QtMenuPopupRow> rows;
    QtCommandShells& shells = QtPlatformCommandShells();
    shells.Refresh(false);
    const WindowsTerminalCatalog* catalog = shells.WindowsTerminal();
    if (catalog == nullptr)
        return rows;
    QtMenuPopupRow terminal;
    terminal.text = Text(IDS_MENU_CMD_WINDOWS_TERMINAL);
    terminal.id = CM_WT_MENU_ROOT;
    terminal.submenu = true;
    QtMenuPopupRow row;
    row.text = Text(IDS_MENU_CMD_WT_DEFAULT);
    row.id = CM_WT_DEFAULT_PROFILE;
    terminal.children.push_back(row);
    const size_t count = std::min<size_t>(catalog->profiles.size(), CM_WT_PROFILE_MAX - CM_WT_PROFILE_MIN + 1);
    for (size_t i = 0; i < count; i++)
    {
        QtMenuPopupRow profile;
        for (wchar_t ch : catalog->profiles[i].name)
        {
            if (ch < L' ' || ch == 0x7f)
                ch = L' ';
            if (ch == L'&')
                profile.text.push_back(L'&');
            profile.text.push_back(ch);
        }
        profile.id = static_cast<unsigned>(CM_WT_PROFILE_MIN + i);
        terminal.children.push_back(profile);
    }
    if (!catalog->settingsAvailable)
    {
        QtMenuPopupRow unavailable;
        unavailable.text = Text(IDS_MENU_CMD_WT_UNAVAILABLE);
        unavailable.unavailable = true;
        terminal.children.push_back(unavailable);
    }
    QtMenuPopupRow separator;
    separator.separator = true;
    terminal.children.push_back(separator);
    QtMenuPopupRow refresh;
    refresh.text = Text(IDS_MENU_CMD_WT_REFRESH);
    refresh.id = CM_WT_REFRESH_PROFILES;
    terminal.children.push_back(refresh);
    rows.push_back(terminal);
    return rows;
}

void QtMainClient::NewFromTemplate(int panel, size_t index)
{
    if (index >= newTemplates_.size() || listers_[panel] == nullptr || livePaths_[panel].empty())
        return;
    constexpr PathFlavor flavor = NativePathFlavor();
    IFileSystem& fs = QtPlatformFileSystem();
    workDirectories_.Worked(panel);
    const std::wstring source = newTemplates_[index];
    const std::wstring name = PathLeaf(flavor, source);
    const size_t dot = name.find_last_of(L'.');
    const bool split = dot != std::wstring::npos && dot != 0;
    const std::wstring stem = split ? name.substr(0, dot) : name, extension = split ? name.substr(dot) : std::wstring();
    std::wstring target, leaf;
    for (int n = 1; n < 10000 && target.empty(); n++)
    {
        const std::wstring candidate = stem + (n > 1 ? L" (" + std::to_wstring(n) + L")" : std::wstring()) + extension;
        const std::wstring full = PathJoin(flavor, livePaths_[panel], candidate);
        if (fs.GetFileAttributes(full.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            target = full;
            leaf = candidate;
        }
    }
    const FileResult made = target.empty() ? FileResult{false, ERROR_FILE_EXISTS} : fs.CopyFile(source.c_str(), target.c_str(), true);
    if (!made.success)
    {
        ShowError(IDS_ERRORTITLE, QtPlatformErrorText(made.errorCode != 0 ? made.errorCode : ERROR_ACCESS_DENIED));
        return;
    }
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    box->SetNextFocusName(leaf);
    for (int side = 0; side < 2; side++)
        if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], livePaths_[panel]))
            RefreshPanel(side);
    auto rename = [this, panel, leaf] {
        QtPanelItemsBox* b = (panel == 0 ? left_ : right_)->ItemsBox();
        const int caret = b->Caret();
        if (ActivePanel() == panel && caret >= 0 && caret < b->Model().RowCount() && b->Model().Row(caret).name == leaf)
            b->BeginQuickRename(caret);
    };
    if (reading_[panel].active || pending_[panel].active)
        heldCommands_[panel].push_back(rename);
    else
        rename();
}

void QtMainClient::CreateDirTyped(int panel, const std::wstring& typed, std::optional<TreeSubject> tree)
{
    if (!tree && pluginFs_[panel])
    {
        const PluginFsPanel fsPanel = *pluginFs_[panel];
        QtPluginHost* host = PluginHost();
        QTimer::singleShot(0, this, [this, panel, host, fsPanel, typed] {
            std::wstring name = typed;
            bool cancel = false;
            if (host == nullptr || !pluginFs_[panel] || pluginFs_[panel]->fs != fsPanel.fs ||
                host->FsCreateDir(fsPanel.fs, fsPanel.fsName, 2, name, cancel) || cancel)
            {
                modalRename_ = false;
                if (notifier_)
                    notifier_->ResumeNotifications();
                RefreshPanel(panel);
                return;
            }
            ShowCreateDir(panel, name);
        });
        return;
    }
    constexpr PathFlavor flavor = NativePathFlavor();
    auto again = [this, panel, typed, tree] { ShowCreateDir(panel, typed, tree); };
    NewDirectoryPlan plan;
    NewDirectoryFailure failure;
    if (!NewDirectoryPrepare(flavor, typed, tree ? tree->path.c_str() : livePaths_[panel].c_str(), plan, &failure,
                             [](wchar_t drive) { return std::wstring(1, static_cast<wchar_t>(std::towupper(drive))) + L":\\"; }))
    {
        QtMessageBox::Start(Text(IDS_ERRORCREATINGDIR), Text(static_cast<std::uint32_t>(failure.errorTextId)),
                            QtSystemIcon::Exclamation, QtControls(), window(), [again](int) { again(); });
        return;
    }
    auto created = [this, panel, plan, tree] {
        if (tree)
            ReconcileTreeEdit(panel, *tree, plan.fullPath, tree->endpoint);
        else
            (panel == 0 ? left_ : right_)->ItemsBox()->SetNextFocusName(plan.nextFocus);
        EndModalRename();
        for (int side = 0; side < 2; side++)
            if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], plan.parentPath))
                RefreshPanel(side);
    };
    auto leaf = std::make_shared<std::function<void()>>();
    auto stillCurrent = [this, tree, panel] {
        if (!tree || TreeSubjectCurrent(panel, *tree)) return true;
        EndModalRename();
        ShowError(IDS_ERRORCREATINGDIR, Text(IDS_ACTION_UNAVAILABLE));
        return false;
    };
    *leaf = [this, plan, again, created, stillCurrent, self = std::weak_ptr<std::function<void()>>(leaf)]() {
        if (!stillCurrent()) return;
        IFileSystem& fs = QtPlatformFileSystem();
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        DWORD error = ERROR_SUCCESS;
        if (NewDirectoryLeafInvalid(flavor, plan.fullPath))
            error = ERROR_INVALID_NAME;
        else
        {
            const FileResult result = fs.CreateDirectory(plan.fullPath.c_str());
            if (!result.success)
                error = result.errorCode != 0 ? result.errorCode : ERROR_ACCESS_DENIED;
        }
        QGuiApplication::restoreOverrideCursor();
        if (error == ERROR_SUCCESS)
        {
            created();
            return;
        }
        if (error == ERROR_INVALID_NAME)
        {
            ShowError(IDS_ERRORCREATINGDIR, QtPlatformErrorText(error), again);
            return;
        }
        AskRetryCancel(Text(IDS_ERRORCREATINGDIR), QtPlatformErrorText(error), [retry = self.lock(), again](bool retryIt) {
            if (retryIt && retry)
                (*retry)();
            else
                again();
        });
    };
    auto parents = std::make_shared<std::function<void()>>();
    *parents = [this, plan, again, leaf, panel, stillCurrent, self = std::weak_ptr<std::function<void()>>(parents)]() {
        if (!stillCurrent()) return;
        IFileSystem& fs = QtPlatformFileSystem();
        NewDirectoryFailure failure;
        std::wstring firstCreated;
        if (!NewDirectoryEnsureTree(flavor, fs, plan.parentPath, true, &firstCreated, &failure))
        {
            const std::wstring text = failure.errorTextId != 0 ? Text(static_cast<std::uint32_t>(failure.errorTextId))
                                                               : QtPlatformErrorText(failure.errorCode);
            if (failure.errorCode == ERROR_INVALID_NAME)
            {
                ShowError(IDS_ERRORCREATINGDIR, text, again);
                return;
            }
            AskRetryCancel(Text(IDS_ERRORCREATINGDIR), text, [retry = self.lock(), again](bool retryIt) {
                if (retryIt && retry)
                    (*retry)();
                else
                    again();
            });
            return;
        }
        if (!firstCreated.empty())
        {
            std::wstring notify = firstCreated;
            if (NewDirectoryCutParent(flavor, notify))
                for (int side = 0; side < 2; side++)
                    if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], notify))
                        modalRefresh_[side] = true;
        }
        (*leaf)();
    };
    const DWORD parentAttributes = QtPlatformFileSystem().GetFileAttributes(plan.parentPath.c_str());
    const bool parentExists = parentAttributes != INVALID_FILE_ATTRIBUTES && (parentAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (parentExists || !confirmCreateDir_)
    {
        (*parents)();
        return;
    }
    std::wstring question = Text(IDS_CREATEDIRECTORY);
    const size_t at = question.find(L"%s");
    if (at != std::wstring::npos)
        question.replace(at, 2, plan.parentPath);
    QtSallyMessageBoxSpec spec;
    spec.title = Text(IDS_QUESTION);
    spec.text = question;
    spec.type = SallyBoxOkCancel;
    spec.icon = QtSystemIcon::Question;
    spec.checkText = Text(IDS_DONTSHOWAGAINCD);
    spec.hint = true;
    spec.checked = !confirmCreateDir_;
    QtSallyMessageBox::Start(*spec_.catalog, spec, QtControls(), window(),
                             [this, parents, again](int answer, bool checked) {
                                 confirmCreateDir_ = !checked;
                                 if (answer == SallyBoxIdOk)
                                     (*parents)();
                                 else
                                     again();
                             },
                             [this](const QPoint& at, const std::wstring& text) {
                                 if (showHint_)
                                     showHint_(this, at, text);
                             });
}

void QtMainClient::ChangeCase(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    if (modalRename_ || build_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr ||
        QtChangeCaseDialog::Template(*spec_.catalog) == nullptr)
        return;
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    const auto chosen = CaptureOperationItems(panel, CM_CHANGECASE);
    if (!chosen)
        return;
    const std::wstring temporary = chosen->temporary >= 0 ? chosen->names.front() : std::wstring();
    std::vector<PaneChangeCaseItem> items;
    for (size_t i = 0; i < chosen->names.size(); i++)
        items.push_back({chosen->names[i], chosen->isFolder[i]});
    const bool folders = chosen->dirs != 0;
    QWidget* const owner = chosen->tree ? window() : static_cast<QWidget*>(box);
    auto unselectTemporary = [this, panel, temporary]() {
        if (temporary.empty())
            return;
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Model().Row(i).name == temporary)
            {
                box->SetRowSelected(i, false);
                break;
            }
    };
    auto* dialog = new QtChangeCaseDialog(*spec_.catalog, folders, QtControls(), owner);
    dialog->setObjectName("changeCaseDialog");
    const std::wstring folder = chosen->parent;
    dialog->Open([this, dialog, panel, folder, items, tree = chosen->tree, unselectTemporary](int answer) {
        PaneChangeCaseOptions options;
        options.format = dialog->FileNameFormat();
        options.change = dialog->Change();
        options.subDirs = dialog->SubDirs();
        dialog->deleteLater();
        if (answer != 1 || build_)
        {
            unselectTemporary();
            return;
        }
        if (tree && !TreeSubjectCurrent(panel, *tree))
        {
            ShowError(IDS_ERRORTITLE, Text(IDS_ACTION_UNAVAILABLE));
            return;
        }
        auto run = std::make_shared<CopyRun>();
        run->panel = panel;
        run->treeSource = tree.has_value();
        run->move = true;
        run->changeCase = true;
        run->sourceFolder = run->targetFolder = folder;
        BuildPlan(
            [run, folder, items, options](const PaneCopyPlanHooks& hooks) {
                return PaneChangeCasePlan(NativePathFlavor(), QtPlatformFileSystem(), folder, items, options, run->plan, hooks);
            },
            [this, run, panel, unselectTemporary](bool done, bool) {
                unselectTemporary();
                if (!done)
                    return;
                if (!run->plan.empty())
                {
                    StartRun(run);
                    return;
                }
                QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
                for (int i = 0; i < box->Model().RowCount(); i++)
                    if (box->Selected(i))
                        box->SetRowSelected(i, false);
            });
    });
}

namespace
{
std::wstring FormatValues(const std::wstring& format, const std::vector<std::wstring>& values);
}

void QtMainClient::Convert(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    if (modalRename_ || build_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr ||
        QtConvertDialog::Template(*spec_.catalog) == nullptr)
        return;
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    const auto chosen = CaptureOperationItems(panel, CM_CONVERTFILES);
    if (!chosen)
        return;
    const std::wstring temporary = chosen->temporary >= 0 ? chosen->names.front() : std::wstring();
    std::vector<PaneConvertItem> items;
    for (size_t i = 0; i < chosen->names.size(); i++)
        items.push_back({chosen->names[i], chosen->isFolder[i]});
    const bool folders = chosen->dirs != 0;
    QWidget* const owner = chosen->tree ? window() : static_cast<QWidget*>(box);
    auto unselectTemporary = [this, panel, temporary]() {
        if (temporary.empty())
            return;
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Model().Row(i).name == temporary)
            {
                box->SetRowSelected(i, false);
                break;
            }
    };
    auto deselect = [this, panel]() {
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Selected(i))
                box->SetRowSelected(i, false);
    };
    const auto& tables = QtCodeTables(*spec_.catalog);
    QtConvertContext context;
    context.showError = [this](const std::wstring& title, const std::wstring& text) {
        QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), window());
    };
    context.showHint = [this](const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(this, at, text);
    };
    context.openMenu = [this](const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen) {
        if (openMenu_)
            openMenu_(rows, QPoint(button.right() + 1, button.top()), std::move(chosen));
    };
    auto* dialog = new QtConvertDialog(*spec_.catalog, tables, convertHistory_, folders, std::move(context), QtControls(), owner);
    dialog->setObjectName("convertDialog");
    const std::wstring folder = chosen->parent;
    dialog->Open([this, dialog, panel, folder, items, tree = chosen->tree, unselectTemporary, deselect, tablesPtr = &tables](int answer) {
        const std::wstring mask = dialog->Mask();
        const int codeType = dialog->CodeType();
        const int eol = dialog->EolType();
        const bool subDirs = dialog->SubDirs();
        if (answer == 1)
            convertHistory_ = dialog->History();
        dialog->deleteLater();
        if (answer != 1 || build_ || (codeType == 0 && eol == 0))
        {
            unselectTemporary();
            return;
        }
        auto masks = std::make_shared<MaskGroup>();
        int errorPos = 0;
        if (!masks->Prepare(mask, false, errorPos))
        {
            unselectTemporary();
            return;
        }
        if (QtPlatformFileSystem().GetFileAttributes(folder.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            const std::uint32_t error = SalGetLastError();
            unselectTemporary();
            ShowError(IDS_ERRORTITLE, FormatValues(Text(IDS_FILEERRORFORMAT), {folder, QtPlatformErrorText(error)}));
            return;
        }
        if (tree && !TreeSubjectCurrent(panel, *tree))
        {
            ShowError(IDS_ERRORTITLE, Text(IDS_ACTION_UNAVAILABLE));
            return;
        }
        auto run = std::make_shared<CopyRun>();
        run->panel = panel;
        run->treeSource = tree.has_value();
        run->move = true;
        run->convert = true;
        run->sourceFolder = run->targetFolder = folder;
        if (const sally::viewer::ByteTable* table = tablesPtr->Table(codeType))
            run->convertTable = *table;
        run->convertEol = static_cast<PaneConvertEol>(eol);

        const MaskFolds folds = QtPlatformMaskFolds();
        BuildPlan(
            [run, folder, items, subDirs, masks, folds](const PaneCopyPlanHooks& hooks) {
                const PaneConvertBuild built = PaneConvertPlan(
                    NativePathFlavor(), QtPlatformFileSystem(), folder, items, subDirs,
                    [masks, folds](const std::wstring& name) { return masks->Agree(name.c_str(), nullptr, folds); }, run->plan, hooks);

                return built != PaneConvertBuild::Stopped;
            },
            [this, run, unselectTemporary, deselect](bool done, bool) {
                unselectTemporary();
                if (!done)
                    return;
                if (!run->plan.empty())
                {
                    StartRun(run);
                    return;
                }
                QtMessageBox::Start(Text(IDS_INFOTITLE), Text(IDS_NOFILE_MATCHEDMASK), QtSystemIcon::Asterisk, QtControls(), window());
                deselect();
            });
    });
}

void QtMainClient::DriveInfo(int panel)
{
    if (pluginFs_[panel])
    {
        if ((pluginFs_[panel]->services & PaneFsShowInfo) != 0)
            OnPluginFs(panel, [](QtPluginHost& host, const PluginFsPanel& fs) { host.FsShowInfo(fs.fs, fs.fsName); });
        return;
    }
    if (modalRename_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr ||
        QtDriveInfoDialog::Template(*spec_.catalog) == nullptr)
        return;
    CancelPanelsUI();
    constexpr PathFlavor flavor = NativePathFlavor();
    const std::wstring folder = livePaths_[panel];
    IFileSystem& fs = QtPlatformFileSystem();
    if (fs.GetFileAttributes(folder.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        const std::uint32_t error = SalGetLastError();
        ShowError(IDS_ERRORTITLE, FormatValues(Text(IDS_FILEERRORFORMAT), {folder, QtPlatformErrorText(error)}));
        return;
    }
    DriveInfoInput in;
    std::wstring resolvedRoot;
    const bool resolved = fs.QueryVolumePathName(folder.c_str(), resolvedRoot).success && !resolvedRoot.empty();
    if (resolved)
        resolvedRoot = PathTrimTrailingSeparators(flavor, resolvedRoot);
    const std::wstring& lookup = resolved ? resolvedRoot : folder;
    VolumeEntry volume;
    size_t best = 0;
    for (const VolumeEntry& v : QtPlatformVolumes().EnumerateVolumes())
    {
        const std::wstring root = PathTrimTrailingSeparators(flavor, v.path);
        const bool inside = lookup.size() >= root.size() && QtPlatformPathsEqual(lookup.substr(0, root.size()), root) &&
                            (lookup.size() == root.size() || lookup[root.size()] == PathSeparator(flavor) || root.size() <= 1 ||
                             root.back() == PathSeparator(flavor));
        if (inside && root.size() >= best)
        {
            best = root.size();
            volume = v;
        }
    }
    const std::wstring root = resolved ? resolvedRoot : volume.path.empty() ? PathRootTarget(flavor, folder) : volume.path;
    in.root = root;
    in.mountPoint = flavor == PathFlavor::Windows ? std::wstring() : root;
    VolumeCapabilities caps = {};
    if (fs.QueryVolumeCapabilities(root.c_str(), caps).success)
    {
        in.volumeKnown = true;
        in.volumeName = volume.label;
        in.fileSystemName = !caps.fileSystemName.empty() ? caps.fileSystemName : volume.fileSystem;
        in.fileSystemFlags = caps.flags;
        in.maximumComponentLength = 255;
    }
    {
        std::wstring name;
        std::uint32_t serial = 0, maxLength = 0, flags = 0;
        if (QtPlatformVolumeInformation(root, name, serial, maxLength, flags))
        {
            in.volumeKnown = true;
            in.volumeName = name;
            in.serialKnown = true;
            in.serial = serial;
            in.maximumComponentLength = maxLength;
            in.fileSystemFlags = flags;
        }
    }
    DiskGeometry geometry;
    if (fs.QueryDiskGeometry(root.c_str(), geometry).success)
    {
        in.geometryKnown = true;
        in.bytesPerSector = geometry.bytesPerSector;
        in.sectorsPerCluster = geometry.sectorsPerCluster;
    }
    std::uint64_t available = 0, total = 0;
    if (fs.GetDiskFree(root.c_str(), &available, &total).success)
    {
        in.spaceKnown = true;
        in.totalBytes = total;
        in.freeBytes = available;
    }
    else if (in.geometryKnown)
    {
        const std::uint64_t cluster = static_cast<std::uint64_t>(geometry.bytesPerSector) * geometry.sectorsPerCluster;
        in.spaceKnown = true;
        in.totalBytes = cluster * geometry.totalClusters;
        in.freeBytes = cluster * geometry.freeClusters;
    }
    switch (volume.kind)
    {
    case VolumeKind::Removable: in.driveType = 2; break;
    case VolumeKind::Network: in.driveType = 4; break;
    case VolumeKind::Optical: in.driveType = 5; break;
    default: in.driveType = 3; break;
    }
    DriveInfoFormats formats;
    formats.text = [this](std::uint32_t id) { return Text(id); };
    const PaneCellFormats& f = freeSpaceFormats_;
    formats.number = [f](std::uint64_t n) { return PaneGroupedNumber(n, f.thousands); };
    const std::wstring pluralBytes = Text(IDS_PLURAL_X_BYTES);
    formats.size = [f, pluralBytes](std::uint64_t n, int mode) {
        return mode == 2 ? ExpandPluralBytesW(n, PaneGroupedNumber(n, f.thousands), pluralBytes.c_str())
                         : PaneDiskSizeText(n, mode, f.sizeUnits, f.decimal);
    };
    in.caption = QtDriveInfoDialog::Template(*spec_.catalog)->Caption;
    const DriveInfoIds ids = {IDS_INFODLGYES, IDS_INFODLGNO, IDS_INFODLGTYPE1, IDS_INFODLGTYPE2,
                              IDS_INFODLGTYPE3, IDS_INFODLGTYPE4, IDS_INFODLGTYPE5, IDS_INFODLGTYPE6,
                              {IDS_INFODLGFLAG1, IDS_INFODLGFLAG2, IDS_INFODLGFLAG3, IDS_INFODLGFLAG4, IDS_INFODLGFLAG5,
                               IDS_INFODLGFLAG6, IDS_INFODLGFLAG7, IDS_INFODLGFLAG8, IDS_INFODLGFLAG9, IDS_INFODLGFLAG10,
                               IDS_INFODLGFLAG11, IDS_INFODLGFLAG12, IDS_INFODLGFLAG13}};
    DriveInfoTexts texts = DriveInfoMake(in, formats, ids);
    const QImage driveIcon = DriveIconOn(panel, ToQColor(QtControls().Colors().face));
    auto* dialog = new QtDriveInfoDialog(
        *spec_.catalog, texts, driveIcon,
        [root](const std::wstring& label) {
            const FileResult r = QtPlatformFileSystem().SetVolumeLabel(root.c_str(), label.c_str());
            return r.success ? 0u : (r.errorCode != 0 ? static_cast<std::uint32_t>(r.errorCode) : 1u);
        },
        [this](const std::wstring& title, const std::wstring& text) {
            QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), window());
        },
        [](std::uint32_t error) { return QtPlatformErrorText(error); }, QtControls(), window());
    dialog->setObjectName("driveInfoDialog");
    dialog->Open([dialog](int) { dialog->deleteLater(); });
}

void QtMainClient::EmailFiles(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (modalRename_ || build_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr)
        return;
    bool inTree = false;
    const auto tree = TreeItem(panel, CM_EMAILFILES, inTree);
    if (inTree && !tree)
        return;
    if (const std::optional<bool> on = PaneEnablerState(MainMenuEnabler::FilesOnDisk, EnablerFacts()); !inTree && on && !*on)
        return;
    CancelPanelsUI();
    std::vector<int> rows;
    for (int i = 0; !inTree && i < model.RowCount(); i++)
        if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
            rows.push_back(i);
    std::wstring temporary;
    if (!inTree && rows.empty())
    {
        const int caret = box->Caret();
        if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
            return;
        StoreOldSelection(panel);
        rows.push_back(caret);
        temporary = model.Row(caret).name;
        box->SetRowSelected(caret, true);
    }
    else if (!inTree)
        StoreOldSelection(panel);
    auto unselectTemporary = [this, panel, temporary]() {
        if (temporary.empty())
            return;
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Model().Row(i).name == temporary)
            {
                box->SetRowSelected(i, false);
                break;
            }
    };
    if (!QtPlatformMailAvailable())
    {
        ShowError(IDS_ERRORTITLE, Text(IDS_EMAILFILES_MAPIERROR));
        unselectTemporary();
        return;
    }
    std::vector<PaneEmailItem> items;
    for (int row : rows)
        items.push_back({model.Row(row).name, model.Row(row).kind != PaneRowKind::File});
    if (tree)
        items.push_back({tree->names.front(), true});
    auto collect = std::make_shared<PaneEmailCollect>(NativePathFlavor(), QtPlatformFileSystem(), tree ? tree->parent : livePaths_[panel],
                                                      std::move(items));
    auto walk = std::make_shared<std::function<void()>>();
    QPointer<QtMainClient> self(this);
    std::weak_ptr<std::function<void()>> weakWalk = walk;
    *walk = [self, collect, weakWalk, unselectTemporary]() {
        if (self == nullptr)
            return;
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const PaneEmailCollect::Step step = collect->Run();
        QApplication::restoreOverrideCursor();
        if (step == PaneEmailCollect::Step::FolderError)
        {
            QtMessageBox::Start(self->Text(IDS_ERRORTITLE), collect->ErrorPath() + L": " + QtPlatformErrorText(collect->ErrorCode()),
                                QtSystemIcon::Exclamation, QtControls(), self->window(),
                                [self, walk = weakWalk.lock(), unselectTemporary](int answer) {
                                    if (self == nullptr || walk == nullptr)
                                        return;
                                    if (answer == 1)
                                        (*walk)();
                                    else
                                        unselectTemporary();
                                },
                                QtMessageBoxButtons::OkCancel);
            return;
        }
        if (collect->Files().empty())
        {
            QtMessageBox::Start(self->Text(IDS_INFOTITLE), self->Text(IDS_WANTEMAIL_NOFILE), QtSystemIcon::Asterisk, QtControls(),
                                self->window());
            unselectTemporary();
            return;
        }
        auto send = [self, collect]() {
            if (self == nullptr)
                return;
            std::vector<std::wstring> files;
            for (const PaneEmailFile& f : collect->Files())
                files.push_back(f.path);
            QtPlatformSendMail(PaneEmailSubject(NativePathFlavor(), self->Text(IDS_EMAILFILES_SUBJECT), collect->Files()),
                               self->Text(IDS_EMAILFILES_BODY), files, [self](const QtMailFailure& failure) {
                                   QMetaObject::invokeMethod(qApp, [self, failure] {
                                       if (self != nullptr)
                                           self->ShowMailFailure(failure);
                                   }, Qt::QueuedConnection);
                               });
        };
        if (!self->configConfirmations_.sendEmail)
        {
            send();
            unselectTemporary();
            return;
        }
        const int count = static_cast<int>(collect->Files().size());
        const std::wstring files = ExpandPluralCountsW(count, 0, self->Text(IDS_PLURAL_X_FILES).c_str(), self->Text(IDS_PLURAL_X_DIRS).c_str(),
                                                       self->Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
        const PaneCellFormats& sizes = self->freeSpaceFormats_;
        QtSallyMessageBoxSpec spec;
        spec.title = self->Text(IDS_QUESTION);
        spec.text = FormatValues(self->Text(IDS_CONFIRM_EMAIL), {files, PaneDiskSizeText(collect->TotalSize(), 0, sizes.sizeUnits, sizes.decimal)});
        spec.type = SallyBoxYesNo;
        spec.icon = QtSystemIcon::Question;
        spec.escapeEnabled = true;
        spec.checkText = self->Text(IDS_DONTSHOWAGAINSE);
        spec.hint = spec.checkText.find(L'\t') != std::wstring::npos;
        spec.checked = false;
        QtSallyMessageBox::Start(
            *self->spec_.catalog, spec, QtControls(), self->window(),
            [self, send, unselectTemporary](int answer, bool checked) {
                if (self == nullptr)
                    return;
                self->configConfirmations_.sendEmail = !checked;
                if (answer == SallyBoxIdYes)
                    send();
                unselectTemporary();
            },
            [self](const QPoint& at, const std::wstring& text) {
                if (self != nullptr && self->showHint_)
                    self->showHint_(self, at, text);
            });
    };
    (*walk)();
}

void QtMainClient::ChangeAttr(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    if (modalRename_ || build_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr ||
        QtChangeAttrDialog::Template(*spec_.catalog) == nullptr)
        return;
    const bool treeSource = (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree;
    if (!treeSource && pluginFs_[panel] && (!PluginHost() || !(PluginHost()->FsServices(pluginFs_[panel]->fs) & PaneFsChangeAttrs)))
        return;
    const auto items = CaptureOperationItems(panel, CM_CHANGEATTR);
    if (!items) return;
    if (!items->tree && pluginFs_[panel])
    {
        const PluginFsPanel fsPanel = *pluginFs_[panel];
        QtPluginHost* host = PluginHost();
        CancelPanelsUI();
        workDirectories_.Worked(panel);
        host->FsChangeAttributes(fsPanel.fs, fsPanel.fsName, 1, items->files, items->dirs);
        if (items->temporary >= 0)
            box->SetRowSelected(items->temporary, false);
        RefreshPanel(panel);
        return;
    }
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    const std::wstring temporary = items->temporary >= 0 ? items->names.front() : std::wstring();
    const std::wstring& folder = items->parent;
    constexpr PathFlavor flavor = NativePathFlavor();
    IFileSystem& fs = QtPlatformFileSystem();
    QtChangeAttrDialog::Input input;
    const auto& names = items->names;
    input.selectionContainsDirectory = items->dirs != 0;
    input.attr = items->attributes;
    input.attrDiff = items->differing;
    auto local = [](const FILETIME& ft, SYSTEMTIME& st) {
        FILETIME l;
        return SalFileTimeToLocalFileTime(&ft, &l) && SalFileTimeToSystemTime(&l, &st);
    };
    if (names.size() == 1)
    {
        bool obtained = false;
        const std::wstring path = PathJoin(flavor, folder, names.front());
        HANDLE h = fs.CreateFile(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (h != INVALID_HANDLE_VALUE)
        {
            FILETIME c{}, a{}, w{};
            obtained = fs.GetHandleFileTime(h, &c, &a, &w).success && local(c, input.created) && local(a, input.accessed) &&
                       local(w, input.modified);
            fs.CloseFileHandle(h);
        }
        if (!obtained)
        {
            FILETIME listed{static_cast<DWORD>(items->lastWrite), static_cast<DWORD>(items->lastWrite >> 32)};
            if (!local(listed, input.modified))
                SalGetLocalTime(&input.modified);
            input.created = input.accessed = input.modified;
        }
    }
    else
    {
        SalGetLocalTime(&input.modified);
        input.created = input.accessed = input.modified;
    }
    VolumeCapabilities caps = {};
    if (fs.QueryVolumeCapabilities(folder.c_str(), caps).success)
    {
        input.fileBasedCompression = caps.SupportsCompression();
        input.fileBasedEncryption = caps.SupportsEncryption();
    }
    const PaneCellFormats formats = QtPlatformCellFormats(spec_.dirColumnText, spec_.invalidDateText,
                                                          {spec_.datePicture, spec_.timePicture, spec_.amDesignator, spec_.pmDesignator});
    input.formatDate = formats.date;
    input.formatTime = formats.time;
    input.showError = [this](const std::wstring& title, const std::wstring& text) {
        QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), window());
    };
    auto unselectTemporary = [this, panel, temporary]() {
        if (temporary.empty())
            return;
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Model().Row(i).name == temporary)
            {
                box->SetRowSelected(i, false);
                break;
            }
    };
    auto* dialog = new QtChangeAttrDialog(*spec_.catalog, std::move(input), QtControls(), items->tree ? window() : box);
    dialog->setObjectName("changeAttrDialog");
    dialog->Open([this, dialog, panel, folder, names, unselectTemporary, tree = items->tree](int answer) {
        dialog->deleteLater();
        if (answer != 1)
        {
            unselectTemporary();
            return;
        }
        sally::attrs::ChangeAttrsChoice choice;
        if (tree && !TreeSubjectCurrent(panel, *tree))
        {
            ShowError(IDS_ERRORCHANGINGATTRS, Text(IDS_ACTION_UNAVAILABLE));
            return;
        }
        choice.Archive = dialog->Archive;
        choice.ReadOnly = dialog->ReadOnly;
        choice.Hidden = dialog->Hidden;
        choice.System = dialog->System;
        choice.Compressed = dialog->Compressed;
        choice.Encrypted = dialog->Encrypted;
        choice.RecurseSubDirs = dialog->RecurseSubDirs ? TRUE : FALSE;
        const sally::attrs::ChangeAttrsRequest request = sally::attrs::MapChangeAttrsChoice(choice);
        struct Times
        {
            bool modified = false, created = false, accessed = false;
            FILETIME m{}, c{}, a{};
        } times;
        auto utc = [](const SYSTEMTIME& st, FILETIME& ft) {
            FILETIME l;
            return SalSystemTimeToFileTime(&st, &l) && SalLocalFileTimeToFileTime(&l, &ft);
        };
        times.modified = dialog->ChangeTimeModified && utc(dialog->TimeModified, times.m);
        times.created = dialog->ChangeTimeCreated && utc(dialog->TimeCreated, times.c);
        times.accessed = dialog->ChangeTimeAccessed && utc(dialog->TimeAccessed, times.a);
        auto plan = std::make_shared<std::vector<PaneChangeAttrsItem>>();
        PaneChangeAttrsPlan(NativePathFlavor(), QtPlatformFileSystem(), folder, names, request.SubDirs != FALSE, *plan);
        unselectTemporary();
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; !tree && i < box->Model().RowCount(); i++)
            if (box->Selected(i))
                box->SetRowSelected(i, false);
        auto skipAll = std::make_shared<bool>(false);
        auto step = std::make_shared<std::function<void(size_t)>>();
        std::weak_ptr<std::function<void(size_t)>> weak = step;
        const DWORD attrAnd = request.AttrAnd, attrOr = request.AttrOr;
        *step = [this, plan, times, attrAnd, attrOr, request, skipAll, weak, folder](size_t at) {
            IFileSystem& fs = QtPlatformFileSystem();
            constexpr DWORD settable = FILE_ATTRIBUTE_ARCHIVE | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
            for (; at < plan->size(); at++)
            {
                const PaneChangeAttrsItem& item = (*plan)[at];
                const DWORD wanted = (item.attributes & attrAnd) | attrOr;
                DWORD error = ERROR_SUCCESS;
                auto special = [&](bool encrypt, bool enable) {
                    if (error != ERROR_SUCCESS) return;
                    uint32_t code = 0;
                    const bool ok = encrypt ? QtPlatformSetNtfsEncryption(item.path, enable, &code) : QtPlatformSetNtfsCompression(item.path, enable, &code);
                    if (!ok) error = code ? code : ERROR_ACCESS_DENIED;
                };
                const DWORD changed = item.attributes ^ wanted;
                if (request.ChangeEncryption && (changed & FILE_ATTRIBUTE_ENCRYPTED) && !(wanted & FILE_ATTRIBUTE_ENCRYPTED))
                    special(true, false);
                if (request.ChangeCompression && (changed & FILE_ATTRIBUTE_COMPRESSED))
                    special(false, (wanted & FILE_ATTRIBUTE_COMPRESSED) != 0);
                if (request.ChangeEncryption && (changed & FILE_ATTRIBUTE_ENCRYPTED) && (wanted & FILE_ATTRIBUTE_ENCRYPTED))
                    special(true, true);
                if (!error && (wanted & settable) != (item.attributes & settable))
                {
                    const FileResult r = fs.SetFileAttributes(item.path.c_str(), wanted & settable);
                    if (!r.success)
                        error = r.errorCode != 0 ? r.errorCode : ERROR_ACCESS_DENIED;
                }
                if (error == ERROR_SUCCESS && (times.modified || times.created || times.accessed))
                {
                    const bool readOnly = (wanted & FILE_ATTRIBUTE_READONLY) != 0 && !item.folder;
                    if (readOnly)
                        fs.SetFileAttributes(item.path.c_str(), wanted & settable & ~FILE_ATTRIBUTE_READONLY);
                    constexpr DWORD writeAttributes = 0x0100;
                    HANDLE h = fs.CreateFile(item.path.c_str(), writeAttributes, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                             OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
                    if (h == INVALID_HANDLE_VALUE)
                        error = SalGetLastError() != 0 ? SalGetLastError() : ERROR_ACCESS_DENIED;
                    else
                    {
                        const auto result = fs.SetHandleFileTime(h, times.created ? &times.c : nullptr, times.accessed ? &times.a : nullptr,
                                                                 times.modified ? &times.m : nullptr);
                        if (!result.success) error = result.errorCode ? result.errorCode : ERROR_ACCESS_DENIED;
                        fs.CloseFileHandle(h);
                    }
                    if (readOnly)
                        fs.SetFileAttributes(item.path.c_str(), wanted & settable);
                }
                if (error == ERROR_SUCCESS || *skipAll)
                    continue;
                AskSkipSkipAllCancel(Text(IDS_ERRORCHANGINGATTRS), item.path + L"\n" + QtPlatformErrorText(error),
                                     [this, weak, at, skipAll, folder](PaneCountAnswer answer) {
                                         if (answer == PaneCountAnswer::SkipAll)
                                             *skipAll = true;
                                         const auto next = weak.lock();
                                         if (answer != PaneCountAnswer::Cancel && next)
                                             (*next)(at + 1);
                                         else
                                             for (int side = 0; side < 2; side++)
                                                 if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], folder))
                                                     RefreshPanel(side);
                                     });
                return;
            }
            for (int side = 0; side < 2; side++)
                if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], folder))
                    RefreshPanel(side);
        };
        changeAttrHold_ = step;
        (*step)(0);
    });
}

void QtMainClient::DeleteFiles(int panel, bool invert)
{
    if (SwitchingTabs() || LinkedListingUnavailable(panel))
        return;
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    if (modalRename_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr)
        return;
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    const auto items = CaptureOperationItems(panel, CM_DELETEFILES);
    if (!items) return;
    const int temporary = items->temporary, files = items->files, dirs = items->dirs;
    const auto& names = items->names;
    if (!items->tree && pluginFs_[panel])
    {
        const PluginFsPanel fs = *pluginFs_[panel];
        QtPluginHost* host = PluginHost();
        if (host == nullptr)
            return;
        const int sdkPanel = 1;
        auto finish = [this, panel, temporary](bool deleted) {
            QtPanelItemsBox* items = (panel == 0 ? left_ : right_)->ItemsBox();
            if (deleted)
                items->ApplySelection([](bool, const std::wstring&, bool) { return false; });
            else if (temporary >= 0)
                items->SetRowSelected(temporary, false);
            RefreshPanel(panel);
        };
        QTimer::singleShot(0, this, [this, panel, host, fs, sdkPanel, files, dirs, names = names, finish] {
            if (!pluginFs_[panel] || pluginFs_[panel]->fs != fs.fs)
                return;
            bool cancel = false;
            if (host->FsDelete(fs.fs, fs.fsName, sdkPanel, 1, files, dirs, cancel) || cancel)
            {
                finish(!cancel);
                return;
            }
            auto second = [host, fs, sdkPanel, files, dirs, finish] {
                bool cancelled = false;
                const bool deleted = host->FsDelete(fs.fs, fs.fsName, sdkPanel, 2, files, dirs, cancelled);
                finish(deleted && !cancelled);
            };
            if (!confirmFileDirDel_)
            {
                second();
                return;
            }
            const std::wstring what =
                names.size() == 1 ? Text(dirs == 1 ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE)
                                  : ExpandPluralCountsW(files, dirs, Text(IDS_PLURAL_X_FILES).c_str(), Text(IDS_PLURAL_X_DIRS).c_str(),
                                                        Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
            std::wstring question = PaneFormatOne(Text(IDS_CONFIRM_DELETE), what);
            if (names.size() == 1)
                question = PaneFormatOne(question, ShownName(names.front(), dirs == 1));
            QtMessageBox::Start(Text(IDS_CONFIRM_DELETE_TITLE), question, QtSystemIcon::Question, QtControls(), window(),
                                [this, second, finish](int answer) {
                                    if (answer == 6)
                                        QTimer::singleShot(0, this, second);
                                    else
                                        finish(false);
                                },
                                QtMessageBoxButtons::YesNo);
        });
        return;
    }
    if (!items->tree && archive_[panel])
    {
        if (PaneEnablerState(MainMenuEnabler::FilesDelete, EnablerFacts()).value_or(false))
            DeleteFromArchive(panel, names, temporary >= 0);
        else if (temporary >= 0)
            box->SetRowSelected(temporary, false);
        return;
    }
    const auto& folder = items->parent;
    constexpr PathFlavor flavor = NativePathFlavor();
    std::vector<std::wstring> paths;
    for (const std::wstring& name : names)
        paths.push_back(PathJoin(flavor, folder, name));
    auto unselectTemporary = [this, panel, temporary, names]() {
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        if (temporary < 0)
            return;
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Model().Row(i).name == names.front())
                box->SetRowSelected(i, false);
    };
    auto readAgain = [this, folder]() {
        for (int side = 0; side < 2; side++)
        {
            if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], folder))
                RefreshPanel(side);
            TreeFolderChanged(side, folder);
        }
    };
    const int recycle = PaneDeleteRecycleMode(QtPlatformHasRecycleBin(folder), useRecycleBin_, invert, false);
    if (recycle == 1)
    {
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        const std::uint32_t error = QtPlatformRecycle(static_cast<std::uintptr_t>(window()->winId()), paths);
        QGuiApplication::restoreOverrideCursor();
        unselectTemporary();
        readAgain();
        if (error != 0 && error != ERROR_CANCELLED)
            QtMessageBox::Start(Text(IDS_ERRORTITLE), QtPlatformErrorText(error), QtSystemIcon::Exclamation, QtControls(), window());
        return;
    }
    auto deleteThem = [this, panel, folder, names, unselectTemporary, recycle, tree = items->tree]() {
        auto run = std::make_shared<CopyRun>();
        run->panel = panel;
        run->treeSource = tree.has_value();
        run->remove = true;
        run->sourceFolder = run->targetFolder = folder;
        if (recycle == 2)
            run->recycleMasks = recycleMasks_;
        auto questions = std::make_shared<std::vector<PaneDeleteAsk>>(PaneDeleteAsks(
            NativePathFlavor(), QtPlatformFileSystem(), folder, names, configConfirmations_.neDirDel, configConfirmations_.shDirDel));
        auto skipped = std::make_shared<std::vector<std::wstring>>();
        auto build = [this, run, folder, names, skipped, unselectTemporary, tree, panel]() {
            if (tree && !TreeSubjectCurrent(panel, *tree))
            {
                ShowError(IDS_ERRORTITLE, Text(IDS_ACTION_UNAVAILABLE));
                return;
            }
            std::wstring failedPath;
            DWORD error = 0;
            if (!PaneDeletePlan(NativePathFlavor(), QtPlatformFileSystem(), folder, names, run->plan, failedPath, error, skipped.get()))
            {
                unselectTemporary();
                QtMessageBox::Start(Text(IDS_ERRORTITLE), failedPath + L"\n" + QtPlatformErrorText(error), QtSystemIcon::Exclamation,
                                    QtControls(), window());
                return;
            }
            StartRun(run);
        };
        auto ask = std::make_shared<std::function<void(size_t)>>();
        std::weak_ptr<std::function<void(size_t)>> weak = ask;
        QPointer<QtMainClient> self(this);
        *ask = [self, questions, skipped, build, unselectTemporary, weak](size_t at) {
            if (self == nullptr)
                return;
            while (at < questions->size() &&
                   std::any_of(skipped->begin(), skipped->end(), [&](const std::wstring& folder) {
                       return PaneDeleteUnder(NativePathFlavor(), (*questions)[at].path, folder);
                   }))
                at++;
            if (at >= questions->size())
            {
                build();
                return;
            }
            const PaneDeleteAsk& question = (*questions)[at];
            const auto next = weak.lock();
            QtMessageBox::Start(self->Text(IDS_QUESTION),
                                PaneFormatOne(self->Text(question.hidden ? IDS_DELETESHDIR : IDS_NONEMPTYDIRDELCONFIRM), question.path),
                                QtSystemIcon::Question, QtControls(), self->window(),
                                [next, at, skipped, path = question.path, unselectTemporary](int answer) {
                                    if (answer == 7)
                                        skipped->push_back(path);
                                    else if (answer != 6)
                                    {
                                        unselectTemporary();
                                        return;
                                    }
                                    if (next != nullptr && *next)
                                        (*next)(at + 1);
                                },
                                QtMessageBoxButtons::YesNoCancel);
        };
        (*ask)(0);
    };
    if (!confirmFileDirDel_)
    {
        deleteThem();
        return;
    }
    const bool link = names.size() == 1 &&
                      (QtPlatformFileSystem().GetFileAttributes(paths.front().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
                      QtPlatformFileSystem().GetFileAttributes(paths.front().c_str()) != INVALID_FILE_ATTRIBUTES;
    const std::wstring what =
        link ? Text(IDS_QUESTION_SYMLINK)
        : names.size() == 1 ? Text(dirs == 1 ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE)
                           : ExpandPluralCountsW(files, dirs, Text(IDS_PLURAL_X_FILES).c_str(), Text(IDS_PLURAL_X_DIRS).c_str(),
                                                 Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
    const std::wstring question = PaneDeleteQuestion(Text(recycle == 2 && !link ? IDS_CONFIRM_DELETE2 : IDS_CONFIRM_DELETE), what,
                                                     names.size() == 1 ? ShownName(names.front(), dirs == 1) : std::wstring());
    QtMessageBox::Start(Text(IDS_CONFIRM_DELETE_TITLE), question, QtSystemIcon::Question, QtControls(), window(),
                        [deleteThem, unselectTemporary](int answer) {
                            if (answer == 6)
                                deleteThem();
                            else
                                unselectTemporary();
                        },
                        QtMessageBoxButtons::YesNoCancel);
}

void QtMainClient::ViewOrEdit(int panel, bool edit, int alternate, int with)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const int caret = box->Caret();
    if (listers_[panel] == nullptr || livePaths_[panel].empty() || caret < 0 || caret >= box->Model().RowCount() ||
        box->Model().Row(caret).kind != PaneRowKind::File)
        return;
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    const std::wstring& name = box->Model().Row(caret).name;
    if (archive_[panel])
    {
        const PanelArchive shown = *archive_[panel];
        const std::wstring file = name;
        auto current = with < 0 ? std::function<bool()>{} : CaptureWithTarget(panel);
        QTimer::singleShot(0, this, [this, shown, file, alternate, with, edit, current = std::move(current)]
                           {
            if (current && !current())
            {
                ShowError(IDS_ERRORTITLE, Text(IDS_ACTION_STALE));
                return;
            }
            size_t plugin = 0;
            QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
            const std::wstring cache = ArchiveCacheFolder();
            const QPointer<QtMainClient> self(this);
            if (host == nullptr || cache.empty() || !FindArchiver(shown.file, plugin) ||
                !host->UnpackOneFile(plugin, shown.file, *shown.tree, PathJoin(NativePathFlavor(), shown.inner, file), cache) || !self)
                return;
            if (current && !current())
            {
                ShowError(IDS_ERRORTITLE, Text(IDS_ACTION_STALE));
                return;
            }
            if (!edit)
            {
                ViewFile(cache, file, alternate != 0, -1, with);
                return;
            }
            WatchArchiveCopy(shown, cache, file);
            EditFile(cache, file, with); });
        return;
    }
    if (pluginFs_[panel])
    {
        if (edit)
            return;
        const PluginFsPanel open = *pluginFs_[panel];
        const std::wstring file = name;
        QTimer::singleShot(0, this, [this, panel, open, file, alternate, with] {
            QtPluginHost* host = PluginHost();
            if (host != nullptr && pluginFs_[panel] && pluginFs_[panel]->fs == open.fs)
                host->FsViewFile(open.fs, open.fsName, file, alternate != 0, with);
        });
        return;
    }
    fileHistory_.Add(edit ? FileHistoryKind::Edit : FileHistoryKind::View, 0, PathJoin(NativePathFlavor(), livePaths_[panel], name), SameFile);
    if (!edit)
    {
        ViewFile(livePaths_[panel], name, alternate != 0, panel, with);
        return;
    }
    EditFile(livePaths_[panel], name, with);
}

bool QtMainClient::RunExternal(const std::wstring& folder, const std::wstring& name, const std::wstring& command,
                               const std::wstring& arguments, const std::wstring& initDir, bool editor)
{
    UserMenuItemValue item;
    item.command = command;
    item.arguments = arguments;
    item.initDir = initDir;
    sally::usermenu::Run run;
    bool fileNameUsed = false;
    sally::usermenu::Problem problem;
    const sally::usermenu::Environment environment = QtPlatformUserMenuEnvironment();
    if (!sally::usermenu::ExpandRun(environment, item, folder, name, nullptr, true, nullptr, run, fileNameUsed, problem))
    {
        if (problem.kind == sally::usermenu::ProblemKind::ShortName || sally::usermenu::ErrorIsShown(problem.error))
        {
            const sally::usermenu::ProblemMessage message = sally::usermenu::MessageOf(problem);
            QtMessageBox::Start(Text(IDS_ERRORTITLE), PaneFormatOne(Text(message.textId), message.argument),
                                QtSystemIcon::Exclamation, QtControls(), window());
        }
        return false;
    }
    std::uint32_t error = 0;
    std::wstring shown = run.command;
#if !defined(_WIN32)
    std::wstring lower = run.command;
    for (wchar_t& c : lower)
        c = static_cast<wchar_t>(std::towlower(c));
    if (editor && lower == L"notepad.exe")
    {
        if (QtPlatformEdit(folder, name, shown, error))
            return true;
    }
    else
#endif
        if (QtPlatformStartProgram(run.command, run.arguments, run.initDir.empty() ? folder : run.initDir, error))
        return true;
    QtMessageBox::Start(Text(IDS_ERRORTITLE),
                        PaneFormatOne(PaneFormatOne(Text(editor ? IDS_ERROREXECEDIT : IDS_ERROREXECVIEW), shown), QtPlatformErrorText(error)),
                        QtSystemIcon::Exclamation, QtControls(), window());
    return false;
}

void QtMainClient::EditFile(const std::wstring& folder, const std::wstring& name, int with)
{
    const std::vector<sally::viewer::EditorAssociationItem>& editors = QtViewerAssociations().editors;
    const int index = with >= 0 ? with
                                : sally::viewer::ChooseAssociation(editors, name, QtPlatformMaskFolds(),
                                                                   [](const sally::viewer::EditorAssociationItem&) { return true; });
    if (index < 0 || index >= static_cast<int>(editors.size()))
    {
        QtMessageBox::Start(Text(IDS_ERRORTITLE), PaneFormatOne(Text(IDS_CANT_EDIT_FILE), PathJoin(NativePathFlavor(), folder, name)),
                            QtSystemIcon::Exclamation, QtControls(), window());
        return;
    }
    const sally::viewer::EditorAssociationItem item = editors[static_cast<size_t>(index)];
    RunExternal(folder, name, item.command, item.arguments, item.initDir, true);
}

std::vector<commands::FileChoice> QtMainClient::FileChoices() const
{
    using namespace sally::commands;
    const auto& all = QtViewerAssociations();
    std::vector<FileChoice> choices;
    std::set<std::wstring> seen;
    for (const bool edit : {false, true})
    {
        const auto lines = edit ? viewer::EditWithList(all.editors) : viewer::ViewWithList(all.viewers, all.altViewers);
        for (const int index : lines)
        {
            FileChoice choice;
            choice.Handler = static_cast<unsigned>(index);
            choice.Kind = edit ? FileChoiceKind::Edit : FileChoiceKind::View;
            const auto external = [&](const auto& item)
            {
                choice.Id = ExternalFileChoiceId(choice.Kind, item.command, item.arguments, item.initDir);
                choice.Label = PaneFormatOne(Text(edit ? IDS_EDITWITH_EXTERNAL : IDS_VIEWWITH_EXTERNAL), item.command);
            };
            if (edit)
                external(all.editors[index]);
            else
            {
                const auto i = static_cast<size_t>(index);
                const auto& item = i < all.viewers.size() ? all.viewers[i] : all.altViewers[i - all.viewers.size()];
                if (item.type == viewer::AssociationInternal)
                {
                    choice.Id = InternalViewerChoiceId();
                    choice.Label = Text(IDS_VIEWWITH_INTERNAL);
                }
                else if (item.type == viewer::AssociationExternal)
                    external(item);
                else if (item.type < 0)
                {
                    const auto provider = static_cast<size_t>(-static_cast<std::int64_t>(item.type) - 1);
                    const auto* host = PluginHost();
                    if (!host || provider >= host->Plugins().size())
                        continue;
                    const auto& record = host->Plugins()[provider];
                    if (!(record.functions & plugins::FunctionViewer))
                        continue;
                    choice.Id = PluginViewerChoiceId(record.dll);
                    choice.Label = choice.Provider = record.name;
                }
            }
            if (!choice.Id.empty() && !choice.Label.empty() && seen.insert(choice.Id).second)
                choices.push_back(std::move(choice));
        }
    }
    return choices;
}

void QtMainClient::OpenFoundWith(const std::wstring& folder, const std::wstring& name, bool edit, int handler)
{
    if (edit)
        EditFile(folder, name, handler);
    else
        ViewFile(folder, name, false, -1, handler);
}

std::function<bool()> QtMainClient::CaptureWithTarget(int panel) const
{
    const auto* active = panel ? right_ : left_;
    const auto* box = active->ItemsBox();
    const int caret = box->Caret();
    if (caret < 0 || caret >= box->Model().RowCount())
        return []
        { return false; };
    const auto endpoint = Endpoint(panel, active->TabStrip()->tabs.ActiveTab());
    const auto name = box->Model().Row(caret).name;
    const auto path = livePaths_[panel];
    const auto object = archive_[panel] ? archive_[panel]->file : PathJoin(NativePathFlavor(), path, name);
    const auto identity = QtFileObjectKey(object);
    const auto listing = identity ? nullptr : box->Model().GenerationPointer();
    const auto providers = [this]
    {
        std::vector<std::pair<std::shared_ptr<const int>, std::shared_ptr<const int>>> result;
        if (const auto* host = PluginHost())
            for (const auto& record : host->Plugins())
                if (record.functions & plugins::FunctionViewer)
                    result.emplace_back(record.instance, record.connection);
        return result;
    };
    return [this, panel, endpoint, name, path, object, identity, listing, providers, owners = providers(), choices = FileChoices()]
    {
        if (!isVisible() || SwitchingTabs() || ActivePanel() != panel || livePaths_[panel] != path)
            return false;
        const auto* active = panel ? right_ : left_;
        const auto* box = active->ItemsBox();
        const int caret = box->Caret();
        return Endpoint(panel, active->TabStrip()->tabs.ActiveTab()) == endpoint && caret >= 0 && caret < box->Model().RowCount() &&
               box->Model().Row(caret).name == name && (!listing || box->Model().GenerationPointer() == listing) &&
               QtFileObjectKey(object) == identity && providers() == owners && FileChoices() == choices;
    };
}

std::vector<QtMenuPopupRow> QtMainClient::WithRows(bool edit, std::vector<commands::FileChoice>& choices) const
{
    std::vector<QtMenuPopupRow> rows;
    const unsigned first = edit ? CM_EDITWITH_MIN : CM_VIEWWITH_MIN;
    const unsigned last = edit ? CM_EDITWITH_MAX : CM_VIEWWITH_MAX;
    for (const auto& choice : FileChoices())
    {
        if ((choice.Kind == commands::FileChoiceKind::Edit) != edit)
            continue;
        if (choices.size() > last - first)
            break;
        QtMenuPopupRow row;
        row.id = first + static_cast<unsigned>(choices.size());
        choices.push_back(choice);
        row.text = commands::FileChoiceMenuText(choice.Label);
        if (choiceShortcut_)
        {
            const auto hint = choiceShortcut_(commands::FileChoiceActionId(choice.Id, commands::FileChoiceScope::MainPanel));
            if (!hint.empty())
                row.text += L"\t" + hint;
        }
        rows.push_back(row);
    }
    if (rows.empty())
    {
        QtMenuPopupRow empty;
        empty.text = Text(edit ? IDS_EDITWITH_EMPTY : IDS_VIEWWITH_EMPTY);
        empty.unavailable = true;
        rows.push_back(empty);
    }
    if (rows.size() > 1 || !rows.front().unavailable)
        AssignHotKeys(rows);
    return rows;
}

void QtMainClient::ViewEditWith(int panel, bool edit)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const int caret = box->Caret();
    if (!openMenu_ || listers_[panel] == nullptr || livePaths_[panel].empty() || caret < 0 || caret >= box->Model().RowCount() ||
        box->Model().Row(caret).kind != PaneRowKind::File)
        return;
    std::vector<commands::FileChoice> choices;
    const auto rows = WithRows(edit, choices);
    QPointer<QtMainClient> self(this);
    openMenu_(rows, box->ContextMenuPoint(), [self, panel, edit, choices = std::move(choices), current = CaptureWithTarget(panel)](unsigned id)
              {
        const unsigned first = edit ? CM_EDITWITH_MIN : CM_VIEWWITH_MIN;
        if (!self || id < first || id - first >= choices.size())
            return;
        if (!current())
        {
            self->ShowError(IDS_ERRORTITLE, self->Text(IDS_ACTION_STALE));
            return;
        }
        self->ViewOrEdit(panel, edit, 0, static_cast<int>(choices[id - first].Handler)); });
}

bool QtMainClient::ViewFile(const std::wstring& folder, const std::wstring& name, bool alternate, int panel, int with)
{
    if (!alternate && with < 0)
        if (QtPluginHost* host = PluginHost(); host != nullptr && host->ViewInPluginViewer(PathJoin(NativePathFlavor(), folder, name)))
            return true;
    const sally::viewer::ConfigAssociations& all = QtViewerAssociations();
    sally::viewer::ViewerAssociationItem viewer;
    if (with >= 0)
    {
        const int count = static_cast<int>(all.viewers.size());
        if (with < count)
            viewer = all.viewers[static_cast<size_t>(with)];
        else if (with - count < static_cast<int>(all.altViewers.size()))
            viewer = all.altViewers[static_cast<size_t>(with - count)];
        else
            return false;
    }
    else
    {
        const std::vector<sally::viewer::ViewerAssociationItem>& list = alternate ? all.altViewers : all.viewers;
        const int index = sally::viewer::ChooseAssociation(list, name, QtPlatformMaskFolds(),
                                                           [](const sally::viewer::ViewerAssociationItem& a) { return a.type >= 0; });
        if (index < 0)
        {
            QtMessageBox::Start(Text(IDS_ERRORTITLE),
                                PaneFormatOne(Text(alternate ? IDS_CANT_VIEW_FILE_ALT : IDS_CANT_VIEW_FILE), PathJoin(NativePathFlavor(), folder, name)),
                                QtSystemIcon::Exclamation, QtControls(), window());
            return false;
        }
        viewer = list[static_cast<size_t>(index)];
    }
    if (viewer.type != sally::viewer::AssociationInternal)
    {
        if (viewer.type < 0 && with >= 0)
        {
            auto* host = PluginHost();
            const auto provider = static_cast<size_t>(-static_cast<std::int64_t>(viewer.type) - 1);
            return host && host->ViewInPluginViewer(PathJoin(NativePathFlavor(), folder, name), provider);
        }
        if (viewer.type == sally::viewer::AssociationExternal)
            RunExternal(folder, name, viewer.command, viewer.arguments, viewer.initDir, false);
        return true;
    }
    OpenInternalViewer(PathJoin(NativePathFlavor(), folder, name), panel);
    return true;
}

void QtMainClient::OpenInternalViewer(const std::wstring& path, int panel, const std::wstring& wholeCaption,
                                      const std::wstring& temporary)
{
    const sally::viewer::ConfigViewerValues& config = QtViewerConfiguration();
    QtViewerContext context;
    const sally::viewer::ViewerFont font = config.useCustomFont ? config.font : sally::viewer::DefaultViewerFont();
    context.font.face = font.face;
    context.font.pixelSize = font.height < 0 ? -font.height : std::max(1, font.height);
    context.font.weight = font.weight;
    context.font.italic = font.italic != 0;
    context.font.fixedPitch = true;
    const std::array<SalRgb, 4> colors = QtViewerColors(config, QtControls().Colors());
    context.text = colors[sally::viewer::ViewerFgNormal];
    context.background = colors[sally::viewer::ViewerBkNormal];
    context.selectedText = colors[sally::viewer::ViewerFgSelected];
    context.selectedBackground = colors[sally::viewer::ViewerBkSelected];
    {
        QPointer<QtMainClient> self(this);
        context.configure = [self] {
            if (self != nullptr && self->openConfiguration_)
                self->openConfiguration_(3);
        };
    }
    context.catalog = spec_.catalog;
    context.menuBar = [this](const std::vector<std::wstring>& labels, const std::vector<std::vector<QtMenuPopupRow>>& rows,
                             QWidget* parent) { return menuBarMaker_ ? menuBarMaker_(labels, rows, parent) : nullptr; };
    context.title = Text(IDS_VIEWERTITLE);
    context.longLine = Text(IDS_VIEWER_BINFILE);
    context.folds = QtPlatformMaskFolds();
    context.wheelScrollLines = std::max(1, QGuiApplication::styleHints()->wheelScrollLines());
    context.envFont = envFont_;
    context.waitFace = dark_ ? DialogDarkBackground : QtControls().Colors().systemFace;
    context.waitInk = dark_ ? DialogDarkText : QtControls().Colors().windowText;
    context.thousands = freeSpaceFormats_.thousands;
#ifdef _WIN32
    context.codePage = SalGetACP();
    context.oemCodePage = SalGetOEMCP();
#else
    const unsigned langId = spec_.catalog != nullptr && spec_.catalog->LangId() != 0 ? spec_.catalog->LangId() : 0x0409;
    context.codePage = sally::text::WindowsAnsiCodePageForLanguage(langId);
    context.oemCodePage = sally::text::WindowsOemCodePageForLanguage(langId);
#endif
    if (panel == 0 || panel == 1)
    {
        const unsigned source = listingSource_[panel];
        QPointer<QtMainClient> self(this);
        context.otherFile = [self, panel, source](sally::viewer::OtherFileStep step, const std::wstring& current, int& lastIndex,
                                                  std::wstring& path) {
            if (self == nullptr || self->listingSource_[panel] != source || self->listers_[panel] == nullptr)
                return false;
            const std::wstring folder = PathParent(NativePathFlavor(), current).value_or(std::wstring());
            if (!QtPlatformPathsEqual(folder, self->livePaths_[panel]))
                return false;
            QtPanelItemsBox* box = (panel == 0 ? self->left_ : self->right_)->ItemsBox();
            const QtPaneModel& model = box->Model();
            std::vector<sally::viewer::OtherFile> files;
            for (int i = 0; i < model.RowCount(); i++)
                if (model.Row(i).kind == PaneRowKind::File)
                    files.push_back({model.Row(i).name, box->Selected(i)});
            const std::wstring masks = sally::viewer::InternalViewerMasks(QtViewerAssociations().viewers);
            MaskGroup group;
            int error = 0;
            if (!group.Prepare(masks, false, error))
                return false;
            const int index = sally::viewer::OtherFileIndex(
                files, PathLeaf(NativePathFlavor(), current), lastIndex, step, group, QtPlatformMaskFolds(),
                [](const std::wstring& a, const std::wstring& b) { return QtPlatformPathsEqual(a, b); });
            if (index < 0)
                return false;
            lastIndex = index;
            path = PathJoin(NativePathFlavor(), self->livePaths_[panel], files[static_cast<size_t>(index)].name);
            return true;
        };
    }
    {
        QPointer<QtMainClient> self(this);
        context.pathChanged = [self](const std::wstring& folder) {
            if (self == nullptr)
                return;
            for (int p = 0; p < 2; p++)
                if (self->listers_[p] != nullptr && QtPlatformPathsEqual(self->livePaths_[p], folder))
                    self->NoteChange(p);
        };
    }
    context.wholeCaption = wholeCaption;
    context.temporary = temporary;
    auto* view = new QtViewerWindow(std::move(context), window());
    view->setObjectName("viewer");
    QWidget* main = window();
    bool maximized = main->isMaximized();
    if (config.savePosition && config.placement)
    {
        const sally::viewer::ViewerPlacement& p = *config.placement;
        view->setGeometry(QRect(p.left, p.top, std::max(1, p.right - p.left), std::max(1, p.bottom - p.top)));
        maximized = p.show == 3;
    }
    else
        view->setGeometry(main->isMaximized() || main->isMinimized() ? main->normalGeometry() : main->geometry());
    view->OpenFile(path);
    if (maximized)
        view->showMaximized();
    else
        view->show();
    view->activateWindow();
    view->setFocus(Qt::ActiveWindowFocusReason);
}

void QtMainClient::CopyFiles(int panel, const std::wstring& typed, bool move, const PaneCopyOptions* criteria)
{
    if (SwitchingTabs() || LinkedListingUnavailable(panel))
        return;
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    const int other = 1 - panel;
    if (modalRename_ || spec_.catalog == nullptr || QtCopyMoveDialog::Template(*spec_.catalog) == nullptr)
        return;
    const bool targetReadable = !LinkedListingUnavailable(other);
    const bool treeSource = (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree;
    const bool fromArchive = !treeSource && archive_[panel].has_value();
    if (fromArchive && move)
        return;
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    auto sourceFolder = livePaths_[panel];
    std::wstring treePath;
    std::vector<int> rows;
    bool temporary = false;
    int files = 0, dirs = 0;
    std::vector<std::wstring> names;
    if (treeSource)
    {
        const auto subject = TreeActionSubject(panel, move ? CM_MOVEFILES : CM_COPYFILES);
        if (!subject)
            return;
        treePath = subject->path;
        sourceFolder = subject->parent;
        names.push_back(subject->name);
        dirs = 1;
    }
    else
    {
        StoreOldSelection(panel);
        for (int i = 0; i < model.RowCount(); i++)
            if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
                rows.push_back(i);
        if (rows.empty())
        {
            const int caret = box->Caret();
            if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
                return;
            rows.push_back(caret);
            temporary = true;
            box->SetRowSelected(caret, true);
        }
        for (int row : rows)
        {
            (model.Row(row).kind == PaneRowKind::File ? files : dirs)++;
            names.push_back(model.Row(row).name);
        }
    }
    if (!treeSource && pluginFs_[panel])
    {
        const PluginFsPanel fsPanel = *pluginFs_[panel];
        QtPluginHost* host = PluginHost();
        const std::uint32_t needed = move ? PaneFsMoveFrom : PaneFsCopyFrom;
        if (host != nullptr && (host->FsServices(fsPanel.fs) & needed) != 0)
        {
            std::wstring targetPath = !typed.empty() ? typed : targetReadable ? livePaths_[other] : std::wstring();
            const unsigned source = listingSource_[panel];
            const std::wstring temporaryName = temporary ? names.front() : std::wstring();
            QTimer::singleShot(0, this, [this, panel, other, fsPanel, move, files, dirs, source, targetPath, temporaryName, names]() mutable {
                if (!pluginFs_[panel] || pluginFs_[panel]->fs != fsPanel.fs || listingSource_[panel] != source)
                    return;
                QtPluginHost* current = PluginHost();
                if (current == nullptr)
                    return;
                bool opMask = false, cancelOrHandle = false, completed = false;
                WithPluginSource(panel, [&] {
                    completed = current->FsCopyOrMoveFromFs(fsPanel.fs, !move, 1, fsPanel.fsName, 1, files, dirs, targetPath, opMask, cancelOrHandle);
                });
                if (listingSource_[panel] == source)
                {
                    auto* items = (panel == 0 ? left_ : right_)->ItemsBox();
                    for (int row = 0; row < items->Model().RowCount(); ++row)
                    {
                        const auto& name = items->Model().Row(row).name;
                        if ((!temporaryName.empty() && name == temporaryName) ||
                            (completed && !cancelOrHandle && std::find(names.begin(), names.end(), name) != names.end()))
                            items->SetRowSelected(row, false);
                    }
                }
                RefreshPanel(panel);
                RefreshPanel(other);
            });
        }
        else if (temporary)
        {
            box->SetRowSelected(rows.front(), false);
        }
        return;
    }
    const std::wstring what =
        names.size() == 1 ? Text(dirs == 1 ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE)
                          : ExpandPluralCountsW(files, dirs, Text(IDS_PLURAL_X_FILES).c_str(), Text(IDS_PLURAL_X_DIRS).c_str(),
                                                Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
    const std::wstring subject = PaneFormatOne(Text(fromArchive ? IDS_COPYFROMARCHIVETO : move ? IDS_MOVETO : IDS_COPYTO), what);
    std::wstring target;
    if (!fromArchive)
    {
        struct
        {
            std::optional<tabs::PanelLocation> Location;
        } choice{SuggestedDestination(panel, L"copy-move", tabs::AllDestinationKinds, [this](const tabs::PanelLocation& location) {
            if (location.Kind != tabs::LocationKind::Archive)
                return true;
            size_t plugin = 0;
            auto* host = archiverHost_ ? archiverHost_() : nullptr;
            return host && FindArchiver(location.Primary, plugin) && host->ArchiverEdits(plugin, location.Primary);
        })};
        if (choice.Location)
        {
            if (choice.Location->Kind == tabs::LocationKind::Disk)
                target = PathJoin(NativePathFlavor(), choice.Location->Primary, L"*.*");
            else if (choice.Location->Kind == tabs::LocationKind::Archive)
                target = PathJoin(NativePathFlavor(), choice.Location->Primary, choice.Location->Secondary) + PathSeparator(NativePathFlavor());
            else
            {
                const auto& location = *choice.Location;
                target = location.Primary + L":" + location.Secondary;
                if (auto* host = PluginHost(); host && pluginFs_[other] && !LinkedListingUnavailable(other))
                {
                    const auto fs = *pluginFs_[other];
                    if (QtPlatformPathsEqual(fs.fsName, location.Primary) && fs.userPart == location.Secondary)
                    {
                        bool cancelled = false;
                        if (!host->FsCopyOrMoveFromDiskToFs(fs.fs, !move, 1, fs.fsName, {}, {}, files, dirs, target, cancelled))
                            target.clear();
                        else if (const auto sep = target.find(L':'); sep != std::wstring::npos)
                        {
                            auto part = target.substr(sep + 1);
                            if (host->FsConvertUserPath(fs.fs, fs.fsName, fs.fsNameIndex, part, false))
                                target.replace(sep + 1, std::wstring::npos, part);
                            else
                                target.clear();
                        }
                    }
                }
            }
        }
    }
    else if (targetReadable && !livePaths_[other].empty() && fromArchive)
    {
        if (!archive_[other])
        {
            target = livePaths_[other];
            workDirectories_.Worked(other);
        }
    }
    if (!typed.empty())
        target = typed;
    modalRename_ = true;
    if (notifier_)
        notifier_->SuspendNotifications();
    QtCopyMoveOptionsContext context;
    if (criteria != nullptr)
        context.options = *criteria;
    else if (copyMoveOptions_)
        context.options = *copyMoveOptions_;
    VolumeCapabilities caps{};
    if (QtPlatformFileSystem().QueryVolumeCapabilities(livePaths_[panel].c_str(), caps).success)
    {
        context.havePermissions = caps.SupportsACLs();
        context.supportsADS = caps.SupportsADS();
    }
    const bool havePermissions = context.havePermissions;
    context.lastUsedSpeedLimit = lastUsedSpeedLimit_;
    context.folds = QtPlatformMaskFolds();
    context.openMenu = [this](const std::vector<std::wstring>& texts, const QRect& button, bool keyboard,
                              std::function<void(unsigned)> chosen) {
        if (!openDropMenu_)
        {
            chosen(0);
            return;
        }
        std::vector<QtMenuPopupRow> rows(texts.size());
        for (size_t i = 0; i < texts.size(); i++)
        {
            rows[i].text = texts[i];
            rows[i].id = static_cast<unsigned>(i + 1);
        }
        openDropMenu_(rows, button, keyboard, std::move(chosen));
    };
    context.setDefaults = [this](const PaneCopyOptions* defaults) {
        if (defaults != nullptr)
            copyMoveOptions_ = *defaults;
        else
            copyMoveOptions_.reset();
    };
    context.showError = [this](const std::wstring& title, const std::wstring& text) {
        QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), window());
    };
    context.showHint = [this](const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(this, at, text);
    };
    {
        const PaneCellFormats formats = QtPlatformCellFormats(spec_.dirColumnText, spec_.invalidDateText,
                                                              {spec_.datePicture, spec_.timePicture, spec_.amDesignator, spec_.pmDesignator});
        context.formatDate = formats.date;
        context.formatTime = formats.time;
    }
    const std::wstring caption = Text(fromArchive ? IDS_UNPACKCOPY : move ? IDS_MOVE : IDS_COPY);
    context.openDirectoryMenu = [this](const QRect& button, bool keyboard, std::function<void(unsigned)> chosen) {
        OpenDirectoryMenu(button, keyboard, std::move(chosen));
    };
    context.directoryCommand = [this, caption](unsigned command, const std::wstring& text, std::wstring& path) {
        return DirectoryMenuPath(command, caption, text, path);
    };
    auto owner = std::make_shared<QPointer<QWidget>>();
#if !defined(_WIN32)
    context.browse = [this, caption, owner](const std::wstring& text, std::function<void(const std::wstring&)> chosen) {
        BrowseFolder(*owner != nullptr ? owner->data() : static_cast<QWidget*>(this), caption, text, std::move(chosen));
    };
#endif
    auto* dialog = new QtCopyMoveDialog(*spec_.catalog, caption, subject,
                                        names.size() == 1 ? ShownName(names.front(), dirs == 1) : std::wstring(), target, copyHistory_, std::move(context),
                                        QtControls(), treeSource ? window() : box);
    dialog->setObjectName(move ? "moveDialog" : "copyDialog");
    *owner = dialog;
    {
        bool file = false;
        for (int i = 0; names.size() == 1 && i < box->Model().RowCount(); i++)
            file = file || (box->Model().Row(i).name == names.front() && box->Model().Row(i).kind == PaneRowKind::File);
        SuggestPaths(*dialog, panel, !treeSource && !archive_[panel] && !pluginFs_[panel] && file, false, true);
    }
    const auto sourceTab = Endpoint(panel, (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab());
    const auto sourcePath = livePaths_[panel];
    const auto destinationOwner = (other ? right_ : left_)->TabStrip()->tabs.DestinationSession();
    dialog->Open([this, dialog, panel, names, temporary, move, havePermissions, sourceTab, sourcePath, sourceFolder, treePath,
                  generation = listingSource_[panel], destinationOwner](int answer) {
        const std::wstring value = dialog->Value();
        PaneCopyOptions options = dialog->Options();
        lastUsedSpeedLimit_ = dialog->LastUsedSpeedLimit();
        if (!havePermissions)
            options.copySecurity = false;
        dialog->deleteLater();
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        const auto sameSource = [this, panel, sourceTab, sourcePath, generation, treePath] {
            const auto* owner = panel ? right_ : left_;
            const auto& active = owner->TabStrip()->tabs.ActiveTab();
            return sourceTab == Endpoint(panel, active) && (treePath.empty() ? (generation == listingSource_[panel] && sourcePath == livePaths_[panel]) :
                   (active.Role == tabs::TabRole::Tree && owner->TreePane() && owner->TreePane()->Shows(active) &&
                    owner->TreePane()->ActionPath(false) == treePath));
        };
        if (temporary && sameSource())
            for (int i = 0; i < box->Model().RowCount(); i++)
                if (box->Model().Row(i).name == names.front())
                    box->SetRowSelected(i, false);
        EndModalRename();
        if (!sameSource())
        {
            if (answer == 1)
                ShowError(move ? IDS_ERRORMOVE : IDS_ERRORCOPY, Text(IDS_ACTION_UNAVAILABLE));
            return;
        }
        if (answer == 1)
            QTimer::singleShot(0, this, [this, panel, names, value, move, options, sourceFolder, treePath, destinationOwner, sameSource] {
                if (!sameSource()) { ShowError(move ? IDS_ERRORMOVE : IDS_ERRORCOPY, Text(IDS_ACTION_UNAVAILABLE)); return; }
                if (listers_[panel] != nullptr && treePath.empty() && archive_[panel])
                    CopyOutOfArchive(panel, names, value);
                else if (listers_[panel] != nullptr && !livePaths_[panel].empty())
                    CopyTyped(panel, sourceFolder, names, value, move, options, !treePath.empty(), destinationOwner);
            });
    });
    dialog->CaretAtStart();
}

void QtMainClient::CopyTyped(int panel, const std::wstring& source, const std::vector<std::wstring>& names, const std::wstring& typed, bool move,
                             const PaneCopyOptions& criteria, bool treeSource, tabs::PanelTabSet::DestinationIdentity destinationOwner)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    const auto origin = Endpoint(panel, (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab());
    auto again = [this, panel, typed, move, criteria, origin, source, names, treeSource] {
        auto* owner = panel ? right_ : left_;
        const auto& active = owner->TabStrip()->tabs.ActiveTab();
        if (Endpoint(panel, active) != origin || (treeSource && (active.Role != tabs::TabRole::Tree || !owner->TreePane() ||
            owner->TreePane()->ActionPath(false) != PathJoin(NativePathFlavor(), source, names.front()))))
        {
            ShowError(move ? IDS_ERRORMOVE : IDS_ERRORCOPY, Text(IDS_ACTION_UNAVAILABLE));
            return;
        }
        CopyFiles(panel, typed, move, &criteria);
    };
    if (const auto sep = typed.find(L':'); sep != std::wstring::npos && sep > 1)
    {
        const auto fsName = typed.substr(0, sep);
        auto* host = PluginHost();
        size_t plugin = 0;
        int index = 0;
        if (host && host->FindFsName(fsName, plugin, index))
        {
            const auto& other = pluginFs_[1 - panel];
            const bool cached = other && other->owner == host->Plugins()[plugin].instance;
            const auto fs = cached ? other->fs : host->OpenFs(plugin, fsName, index);
            auto part = typed.substr(sep + 1);
            const auto currentName = cached ? other->fsName : fsName;
            bool handled = false, cancelled = false;
            if (fs && host->FsConvertUserPath(fs, fsName, index, part, true))
            {
                std::wstring target = fsName + L":" + part;
                int dirs = 0;
                for (const auto& name : names)
                    dirs += QtPlatformFileSystem().DirectoryExists(PathJoin(flavor, source, name).c_str()) ? 1 : 0;
                handled = host->FsCopyOrMoveFromDiskToFs(fs, !move, 2, currentName, source, names, static_cast<int>(names.size()) - dirs,
                                                        dirs, target, cancelled);
            }
            if (!cached && fs)
                host->FsClose(fs);
            if (!handled && !cancelled)
                ShowError(move ? IDS_ERRORMOVE : IDS_ERRORCOPY, Text(IDS_ACTION_UNAVAILABLE));
            else if (!handled)
                again();
            else if (!cancelled)
            {
                RefreshPanel(panel);
                RefreshPanel(1 - panel);
            }
            return;
        }
    }
    if (archiverHost_ && (treeSource || !archive_[panel]))
    {
        std::wstring full = ArchiveTypedPath(typed, source);
        bool backslashAtEnd = !full.empty() && IsPathSeparator(flavor, full.back());
        size_t plugin = 0;
        if (!backslashAtEnd && FindArchiver(full, plugin))
        {
            const DWORD a = QtPlatformFileSystem().GetFileAttributes(full.c_str());
            QtPluginHost* host = archiverHost_();
            if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0 && host != nullptr && host->ArchiverEdits(plugin, full))
            {
                full += PathSeparator(flavor);
                backslashAtEnd = true;
            }
        }
        if (const std::optional<sally::archives::ArchivePathSplit> split = SplitArchive(PathTrimTrailingSeparators(flavor, full)))
        {
            if (!split->inner.empty() && !backslashAtEnd)
            {
                QtMessageBox::Start(Text(move ? IDS_ERRORMOVE : IDS_ERRORCOPY), Text(IDS_MOVECOPY_OPMASKSNOTSUP), QtSystemIcon::Exclamation,
                                    QtControls(), window(), [again](int) { again(); });
                return;
            }
            CopyIntoArchive(panel, names, split->archive, split->inner, move, criteria.IsDirty(), source,
                            treeSource ? PackSource::Tree : PackSource::Panel, destinationOwner);
            return;
        }
    }
    auto kind = [](const std::wstring& path) {
        const DWORD a = QtPlatformFileSystem().GetFileAttributes(path.c_str());
        return a == INVALID_FILE_ATTRIBUTES ? 0 : (a & FILE_ATTRIBUTE_DIRECTORY) != 0 ? 2 : 1;
    };
    const PaneCopyTarget target = PaneCopyResolveTarget(
        flavor, typed, source, names, kind, [](wchar_t d) { return std::wstring(1, static_cast<wchar_t>(std::towupper(d))) + L":\\"; },
        QtPlatformCaseOnlyRename);
    if (target.errorTextId != 0)
    {
        const std::wstring text = PaneFormatOne(PaneFormatOne(Text(IDS_PATHERRORFORMAT), typed), Text(static_cast<std::uint32_t>(target.errorTextId)));
        QtMessageBox::Start(Text(move ? IDS_ERRORMOVE : IDS_ERRORCOPY), text, QtSystemIcon::Exclamation, QtControls(), window(),
                            [again](int) { again(); });
        return;
    }
    bool intoItself = false;
    for (const std::wstring& name : names)
    {
        const std::wstring item = PathJoin(flavor, source, name);
        const std::wstring folder = PathTrimTrailingSeparators(flavor, target.folder);
        if (folder.size() > item.size() && QtPlatformPathsEqual(folder.substr(0, item.size()), item) &&
            folder[item.size()] == PathSeparator(flavor))
            intoItself = true;
        if (QtPlatformPathsEqual(folder, item))
            intoItself = true;
        if (treeSource && !target.renameInPlace &&
            QtDirectoryTargetInsideSource(item, PathJoin(flavor, folder, PaneCopyTargetName(name, target.mask))))
            intoItself = true;
    }
    if (target.copyToItself || (target.renameInPlace && !move) || intoItself)
    {
        const bool dir = names.size() == 1 && (QtPlatformFileSystem().GetFileAttributes(PathJoin(flavor, source, names.front()).c_str()) &
                                               FILE_ATTRIBUTE_DIRECTORY) != 0;
        const std::uint32_t textId = move ? (dir || intoItself ? IDS_CANNOTMOVEDIRTOITSELF : IDS_CANNOTMOVEFILETOITSELF)
                                          : IDS_CANNOTCOPYFILETOITSELF;
        QtMessageBox::Start(Text(IDS_ERRORTITLE), Text(textId), QtSystemIcon::Exclamation, QtControls(), window());
        return;
    }
    auto run = std::make_shared<CopyRun>();
    run->panel = panel;
    run->treeSource = treeSource;
    run->destinationOwner = std::move(destinationOwner);
    run->move = move;
    run->targetFolder = target.folder;
    run->sourceFolder = source;
    if (!treeSource)
        run->nextFocus = target.nextFocus;
    run->typedTarget = typed;
    {
        int files = 0, dirs = 0;
        for (const std::wstring& name : names)
            ((QtPlatformFileSystem().GetFileAttributes(PathJoin(flavor, source, name).c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0 &&
                     QtPlatformFileSystem().GetFileAttributes(PathJoin(flavor, source, name).c_str()) != INVALID_FILE_ATTRIBUTES
                 ? dirs
                 : files)++;
        const std::wstring what =
            names.size() == 1 ? Text(dirs == 1 ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE)
                              : ExpandPluralCountsW(files, dirs, Text(IDS_PLURAL_X_FILES).c_str(), Text(IDS_PLURAL_X_DIRS).c_str(),
                                                    Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
        run->queueSubject = PaneFormatOne(Text(move ? IDS_MOVEDLGTITLE : IDS_COPYDLGTITLE), what);
        if (names.size() == 1)
            run->queueSubject = PaneFormatOne(run->queueSubject, names.front());
    }
    if (criteria.IsDirty())
    {
        run->options = criteria;
        int errorPos = 0;
        run->filter.Prepare(run->options, QtPlatformMaskFolds(), errorPos);
    }
    auto start = [this, run, names, target, source]() {
        auto failure = std::make_shared<std::pair<std::wstring, DWORD>>();
        auto planned = [this, run, failure](bool planned) {
            const std::wstring& failedPath = failure->first;
            const DWORD error = failure->second;
            if (!planned)
            {
                QtMessageBox::Start(Text(run->move ? IDS_ERRORMOVE : IDS_ERRORCOPY),
                                    PaneFormatOne(PaneFormatOne(Text(IDS_PATHERRORFORMAT), failedPath), QtPlatformErrorText(error)),
                                    QtSystemIcon::Exclamation, QtControls(), window());
                return;
            }
            const PaneSelfOperation self = PaneFindSelfOperation(
                run->plan, [](const std::wstring& a, const std::wstring& b) { return QtPlatformPathsEqual(a, b); }, run->move);
            if (self != PaneSelfOperation::None)
            {
                QtMessageBox::Start(Text(IDS_ERRORTITLE),
                                    Text(self == PaneSelfOperation::CopyFileToItself   ? IDS_CANNOTCOPYFILETOITSELF
                                         : self == PaneSelfOperation::MoveDirToItself ? IDS_CANNOTMOVEDIRTOITSELF
                                                                                      : IDS_CANNOTMOVEFILETOITSELF),
                                    QtSystemIcon::Exclamation, QtControls(), window());
                return;
            }
            AskBeforeRun(run, 0);
        };
        if (run->move && target.renameInPlace)
        {
            std::wstring& failedPath = failure->first;
            DWORD& error = failure->second;
            const std::wstring from = PathJoin(NativePathFlavor(), source, names.front());
            const DWORD attributes = QtPlatformFileSystem().GetFileAttributes(from.c_str());
            const bool found = attributes != INVALID_FILE_ATTRIBUTES;
            if (found)
                run->plan.push_back({PaneCopyStep::Move, from, PathJoin(NativePathFlavor(), target.folder, target.mask), 0, attributes});
            else
            {
                failedPath = from;
                error = SalGetLastError();
            }
            planned(found);
            return;
        }
        const bool sameVolume = run->move && SameVolume(source, target.folder);
        BuildPlan(
            [run, names, target, source, sameVolume, failure](const PaneCopyPlanHooks& hooks) {
                return run->move ? PaneMoveTreePlan(NativePathFlavor(), QtPlatformFileSystem(), source, names, target.folder, target.mask,
                                                    sameVolume, run->plan, failure->first, failure->second, run->options, run->filter,
                                                    hooks)
                                 : PaneCopyPlan(NativePathFlavor(), QtPlatformFileSystem(), source, names, target.folder, target.mask,
                                                run->plan, failure->first, failure->second, run->options, run->filter, hooks);
            },
            [planned, failure](bool done, bool cancelled) {
                if (!cancelled && (done || !failure->first.empty()))
                    planned(done);
            });
    };
    auto createThen = [this, target, again, start, move]() {
        if (target.createFrom.empty())
        {
            start();
            return;
        }
        auto make = [this, target, start]() {
            NewDirectoryFailure failure;
            if (!NewDirectoryEnsureTree(NativePathFlavor(), QtPlatformFileSystem(), target.folder, false, nullptr, &failure))
            {
                QtMessageBox::Start(Text(IDS_ERRORCOPY), PaneFormatOne(Text(IDS_CREATEDIRFAILED), failure.path), QtSystemIcon::Exclamation,
                                    QtControls(), window());
                return;
            }
            start();
        };
        if (!confirmCreatePath_)
        {
            make();
            return;
        }
        QtSallyMessageBoxSpec spec;
        spec.title = Text(move ? IDS_MOVE : IDS_COPY);
        spec.text = PaneFormatOne(Text(IDS_MOVECOPY_CREATEPATH), target.folder);
        spec.type = SallyBoxYesNo;
        spec.escapeEnabled = true;
        spec.icon = QtSystemIcon::Question;
        spec.checkText = Text(IDS_MOVECOPY_CREATEPATH_CNFRM);
        spec.hint = true;
        QtSallyMessageBox::Start(*spec_.catalog, spec, QtControls(), window(),
                                 [this, make, again](int answer, bool checked) {
                                     confirmCreatePath_ = !checked;
                                     if (answer == SallyBoxIdYes)
                                         make();
                                     else
                                         again();
                                 },
                                 [this](const QPoint& at, const std::wstring& text) {
                                     if (showHint_)
                                         showHint_(this, at, text);
                                 });
    };
    if (target.askNonsense)
    {
        QtMessageBox::Start(Text(move ? IDS_MOVE : IDS_COPY), Text(IDS_MOVECOPY_NONSENSE), QtSystemIcon::Question, QtControls(), window(),
                            [createThen, again](int answer) {
                                if (answer == 6)
                                    createThen();
                                else
                                    again();
                            },
                            QtMessageBoxButtons::YesNo);
        return;
    }
    createThen();
}

namespace
{
template <class Work>
std::uint32_t StartWorker(std::thread& thread, Work&& work)
{
    try
    {
        thread = std::thread(std::forward<Work>(work));
        return 0;
    }
    catch (const std::system_error&)
    {
        return ERROR_NO_SYSTEM_RESOURCES;
    }
    catch (const std::bad_alloc&)
    {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
}
}

struct QtMainClient::CopyBuild
{
    std::thread thread;
    std::atomic<bool> cancel{false}, hold{false};
    QPointer<QtWaitWindow> wait;
    bool asking = false;
    bool waitDue = false;
    std::mutex lock;
    std::condition_variable answered;
    std::optional<int> answer;
    std::optional<PaneLinkChoice> linkAll;
    bool listSkipAll = false;

    ~CopyBuild()
    {
        {
            std::lock_guard<std::mutex> held(lock);
            cancel = true;
        }
        answered.notify_all();
        hold = false;
        if (thread.joinable())
            thread.join();
        if (wait)
        {
            wait->close();
            delete wait.data();
        }
    }
};

void QtMainClient::BuildPlan(std::function<bool(const PaneCopyPlanHooks&)> plan, std::function<void(bool, bool)> built)
{
    build_ = std::make_shared<CopyBuild>();
    window()->setProperty("operationBusy", true);
    std::weak_ptr<CopyBuild> weak = build_;
    QTimer::singleShot(1000, this, [this, weak] {
        if (const auto job = weak.lock())
        {
            job->waitDue = true;
            ShowBuildWait();
        }
    });
    CopyBuild* const building = build_.get();
    const std::uint32_t failed = StartWorker(building->thread, [this, building, weak, plan = std::move(plan), built]() {
        PaneCopyPlanHooks hooks;
        hooks.stop = [building]() {
            while (building->hold.load() && !building->cancel.load())
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return building->cancel.load();
        };
        hooks.followLink = [this, building, weak](const std::wstring& link) {
            if (building->linkAll)
                return *building->linkAll;
            {
                std::lock_guard<std::mutex> held(building->lock);
                building->answer.reset();
            }
            QMetaObject::invokeMethod(this, [this, weak, link]() { AskFollowLink(weak.lock(), link); }, Qt::QueuedConnection);
            std::unique_lock<std::mutex> held(building->lock);
            building->answered.wait(held, [building] { return building->answer.has_value() || building->cancel.load(); });
            switch (building->answer.value_or(2))
            {
            case IDB_ALL:
                building->linkAll = PaneLinkChoice::Follow;
                [[fallthrough]];
            case 6: return PaneLinkChoice::Follow;
            case IDB_SKIPALL:
                building->linkAll = PaneLinkChoice::Clone;
                [[fallthrough]];
            case IDB_SKIP: return PaneLinkChoice::Clone;
            default: return PaneLinkChoice::Cancel;
            }
        };
        hooks.listError = [this, building, weak](const std::wstring& folder, DWORD error) {
            if (building->listSkipAll)
                return true;
            {
                std::lock_guard<std::mutex> held(building->lock);
                building->answer.reset();
            }
            QMetaObject::invokeMethod(this, [this, weak, folder, error]() { AskListError(weak.lock(), folder, error); }, Qt::QueuedConnection);
            std::unique_lock<std::mutex> held(building->lock);
            building->answered.wait(held, [building] { return building->answer.has_value() || building->cancel.load(); });
            const auto answer = static_cast<PaneCountAnswer>(building->answer.value_or(static_cast<int>(PaneCountAnswer::Cancel)));
            building->listSkipAll = answer == PaneCountAnswer::SkipAll;
            return answer != PaneCountAnswer::Cancel;
        };
        const bool done = plan(hooks);
        QMetaObject::invokeMethod(
            this,
            [this, weak, done, built]() {
                const auto job = weak.lock();
                if (!job || job != build_)
                    return;
                const bool cancelled = job->cancel.load();
                build_.reset();
                window()->setProperty("operationBusy", false);
                built(done && !cancelled, cancelled);
            },
            Qt::QueuedConnection);
    });
    if (failed != 0)
    {
        build_.reset();
        window()->setProperty("operationBusy", false);
        built(false, true);
        ShowOperationNotStarted(failed);
    }
}

void QtMainClient::AskFollowLink(std::shared_ptr<CopyBuild> job, const std::wstring& link)
{
    if (!job || job != build_)
        return;
    job->asking = true;
    window()->setProperty("operationBusy", false);
    if (job->wait)
        job->wait->hide();
    std::wstring target, details;
    const QtLinkTarget kind = QtPlatformLinkTarget(link, target);
    if (kind == QtLinkTarget::MountPoint)
        details = Text(IDS_VOLMOUNTPOINT);
    else if (kind == QtLinkTarget::NotLink)
        details = Text(IDS_UNABLETORESOLVELINK);
    else
    {
        details = PaneFormatOne(Text(kind == QtLinkTarget::Junction ? IDS_INFODLGTYPE9 : IDS_INFODLGTYPE10), target);
        if (!details.empty() && details.front() == L'(')
            details.erase(0, 1);
        if (!details.empty() && details.back() == L')')
            details.pop_back();
    }
    std::weak_ptr<CopyBuild> weak = job;
    auto* dialog = new QtFileErrorDialog(QtFileErrorDialog::LinkTarget{}, *spec_.catalog, link, details, PathSeparator(NativePathFlavor()),
                                         QtControls(), window());
    dialog->setObjectName("linkTargetDialog");
    dialog->Open([this, dialog, weak](int id) {
        dialog->deleteLater();
        const auto j = weak.lock();
        if (!j)
            return;
        j->asking = false;
        window()->setProperty("operationBusy", true);
        ShowBuildWait();
        {
            std::lock_guard<std::mutex> held(j->lock);
            j->answer = id;
        }
        j->answered.notify_all();
    });
}

void QtMainClient::AskListError(std::shared_ptr<CopyBuild> job, const std::wstring& folder, DWORD error)
{
    if (!job || job != build_)
        return;
    job->asking = true;
    window()->setProperty("operationBusy", false);
    if (job->wait)
        job->wait->hide();
    std::weak_ptr<CopyBuild> weak = job;
    AskSkipSkipAllCancel(Text(IDS_ERRORTITLE), FormatValues(Text(IDS_CANNOTREADDIR), {folder, QtPlatformErrorText(error)}),
                         [this, weak](PaneCountAnswer answer) {
                             const auto j = weak.lock();
                             if (!j)
                                 return;
                             j->asking = false;
                             window()->setProperty("operationBusy", true);
                             ShowBuildWait();
                             {
                                 std::lock_guard<std::mutex> held(j->lock);
                                 j->answer = static_cast<int>(answer);
                             }
                             j->answered.notify_all();
                         });
}

void QtMainClient::ShowBuildWait()
{
    const auto job = build_;
    if (!job || !job->waitDue || job->asking)
        return;
    if (!job->wait)
    {
        const QtControlColors& c = QtControls().Colors();
        const SalRgb face = dark_ ? DialogDarkBackground : c.systemFace;
        const SalRgb ink = dark_ ? DialogDarkText : c.windowText;
        job->wait = new QtWaitWindow(Text(IDS_ANALYSINGDIRTREEESC), envFont_, QColor(face.R, face.G, face.B),
                                     QColor(ink.R, ink.G, ink.B), this, [this] { AskCancelBuild(); });
    }
    job->wait->show();
}

void QtMainClient::AskCancelBuild()
{
    const auto job = build_;
    if (!job || job->asking)
        return;
    job->asking = true;
    job->hold = true;
    window()->setProperty("operationBusy", false);
    if (job->wait)
        job->wait->hide();
    std::weak_ptr<CopyBuild> weak = job;
    QtMessageBox::Start(Text(IDS_QUESTION), Text(IDS_CANCELOPERATION), QtSystemIcon::Question, QtControls(), window(),
                        [this, weak](int answer) {
                            const auto j = weak.lock();
                            if (!j)
                                return;
                            j->asking = false;
                            window()->setProperty("operationBusy", true);
                            if (answer == 6)
                                j->cancel = true;
                            else
                                ShowBuildWait();
                            j->hold = false;
                        },
                        QtMessageBoxButtons::YesNo);
}

void QtMainClient::AskBeforeRun(std::shared_ptr<CopyRun> run, size_t from)
{
    IFileSystem& fs = QtPlatformFileSystem();
    if (from == 0)
    {
        VolumeCapabilities caps{};
        if (fs.QueryVolumeCapabilities(run->targetFolder.c_str(), caps).success)
        {
            run->volume.fat32 = PaneFileSystemIsFat32(caps.fileSystemName);
            run->volume.sambaShare = PaneFileSystemIsSambaShare(caps.fileSystemName, caps.flags);
            std::uint64_t free = 0;
            if (caps.bytesPerCluster != 0 && fs.GetDiskFree(run->targetFolder.c_str(), &free, nullptr).success)
            {
                run->volume.bytesPerCluster = caps.bytesPerCluster;
                run->volume.freeSpace = free;
            }
        }
    }
    const size_t at = run->volume.fat32 ? PaneNextTooBigForFat32(run->plan, from) : run->plan.size();
    if (at < run->plan.size())
    {
        if (run->skipAllTooBig)
        {
            run->LeaveBehind(run->plan[at].source);
            PaneSkipPlanFile(NativePathFlavor(), run->plan, at);
            AskBeforeRun(run, at);
            return;
        }
        AskSkipSkipAllCancel(Text(IDS_ERRORTITLE), PaneFormatOne(Text(IDS_FILEISTOOBIGFORFAT32), run->Shown(run->plan[at].source)),
                             [this, run, at](PaneCountAnswer answer) {
                                 if (answer == PaneCountAnswer::Cancel)
                                 {
                                     if (run->ended)
                                         run->ended(false);
                                     return;
                                 }
                                 if (answer == PaneCountAnswer::SkipAll)
                                     run->skipAllTooBig = true;
                                 run->LeaveBehind(run->plan[at].source);
                                 PaneSkipPlanFile(NativePathFlavor(), run->plan, at);
                                 AskBeforeRun(run, at);
                             });
        return;
    }
    std::uint64_t required = 0;
    if (!run->ended && !run->plan.empty() && PaneCopyNeedsMoreSpace(run->plan, run->volume, required))
    {
        std::wstring text = Text(IDS_NOTENOUGHSPACE);
        text = PaneFormatOne(text, NumberToStr(CQuadWord().SetUI64(required)));
        text = PaneFormatOne(text, NumberToStr(CQuadWord().SetUI64(run->volume.freeSpace)));
        QtMessageBox::Start(Text(run->move ? IDS_MOVE : IDS_COPY), text, QtSystemIcon::Question, QtControls(), window(),
                            [this, run](int answer) {
                                if (answer == 6)
                                    StartRun(run);
                            },
                            QtMessageBoxButtons::YesNo);
        return;
    }
    StartRun(run);
}

bool QtMainClient::MoveUnpacked(const std::wstring& source, const std::wstring& target, const std::wstring& shown,
                                const std::wstring& shownAs)
{
    if (build_ || spec_.catalog == nullptr)
        return false;
    constexpr PathFlavor flavor = NativePathFlavor();
    IFileSystem& fs = QtPlatformFileSystem();
    const std::wstring from = PathTrimTrailingSeparators(flavor, source), to = PathTrimTrailingSeparators(flavor, target);
    const DWORD attributes = fs.GetFileAttributes(from.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        ShowError(IDS_ERRORTITLE, FormatValues(Text(IDS_FILEERRORFORMAT), {from, QtPlatformErrorText(SalGetLastError())}));
        return false;
    }
    auto names = std::make_shared<std::vector<std::wstring>>();
    DWORD error = ERROR_SUCCESS;
    if (!PaneReadFolder(flavor, fs, from, *names, error))
        return false;
    if (names->empty())
        return true;

    auto run = std::make_shared<CopyRun>();
    run->panel = LeftActive() ? 0 : 1;
    run->move = true;
    run->sourceFolder = from;
    run->targetFolder = run->typedTarget = to;
    run->shown = shown;
    run->shownAs = shownAs;
    QEventLoop loop;
    bool ended = false, moved = false;
    run->ended = [&loop, &ended, &moved](bool done) {
        ended = true;
        moved = done;
        loop.quit();
    };
    connect(this, &QObject::destroyed, &loop, &QEventLoop::quit);
    auto failure = std::make_shared<std::pair<std::wstring, DWORD>>();
    BuildPlan(
        [this, run, names, from, to, failure](const PaneCopyPlanHooks& hooks) {
            return PaneMoveTreePlan(NativePathFlavor(), QtPlatformFileSystem(), from, *names, to, L"*.*", SameVolume(from, to), run->plan,
                                    failure->first, failure->second, run->options, run->filter, hooks);
        },
        [this, run, failure](bool done, bool cancelled) {
            if (done)
            {
                AskBeforeRun(run, 0);
                return;
            }
            if (!cancelled && !failure->first.empty())
                ShowError(IDS_ERRORMOVE, FormatValues(Text(IDS_FILEERRORFORMAT),
                                                      {run->Shown(failure->first), QtPlatformErrorText(failure->second)}));
            run->ended(false);
        });
    const QPointer<QtMainClient> self(this);
    if (!ended)
        loop.exec();
    run->ended = nullptr;
    if (self && !ended)
        run->cancelled = true;
    return moved;
}

void QtMainClient::StartRun(std::shared_ptr<CopyRun> run)
{
    QtPanelItemsBox* box = (run->panel == 0 ? left_ : right_)->ItemsBox();
    for (int i = 0; !run->treeSource && !run->ended && i < box->Model().RowCount(); i++)
        if (box->Selected(i))
            box->SetRowSelected(i, false);
    if (!run->remove && !run->sourceFolder.empty())
        run->clearReadonlyMask = ClearReadonlyMaskFor(run->sourceFolder);
    IFileSystem& fs = QtPlatformFileSystem();
    for (PaneCopyItem& item : run->plan)
    {
        const bool folder = item.step == PaneCopyStep::Move && (fs.GetFileAttributes(item.source.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (item.step == PaneCopyStep::Move && !folder)
        {
            FileInfo info;
            if (fs.GetFileInfo(item.source.c_str(), info).success)
                item.size = info.size;
        }
        run->totalSize += PaneCopyWeight(item, folder);
        if (item.step == PaneCopyStep::CopyFile || item.step == PaneCopyStep::MoveCopy)
            run->totalFileSize += item.size;
    }
    QtProgressDialog::Callbacks callbacks;
    std::weak_ptr<CopyRun> weakRun = run;
    callbacks.status = [weakRun]() {
        ProgressStatusInput in;
        const auto r = weakRun.lock();
        if (!r)
            return in;
        std::lock_guard<std::mutex> hold(r->status->lock);
        const DWORD now = OperationClock();
        in.transferredFileSize = r->status->transferred;
        in.totalFileSize = r->totalFileSize;
        in.copy = !r->move;
        in.transferSpeed = r->status->transfer.Speed(now);
        in.progressSpeed = r->status->progress.Speed(now);
        in.progressSize = r->totalDone + r->status->fileDone;
        in.totalSize = r->totalSize;
        in.useSpeedLimit = r->status->useSpeedLimit != FALSE;
        in.speedLimit = r->status->speedLimit;
        return in;
    };
    callbacks.paused = [weakRun](bool paused) {
        if (const auto r = weakRun.lock())
        {
            r->paused = paused;
            if (r->job)
                r->job->paused = paused;
            if (!paused)
            {
                std::lock_guard<std::mutex> hold(r->status->lock);
                r->status->InitSpeedMeters(OperationClock());
            }
        }
    };
    const bool queued = !run->remove && !run->changeCase && !run->convert && !run->ended;
    callbacks.menu = [this, queued](const QRect& global, bool keyboard, bool paused, std::function<void(unsigned)> chosen) {
        if (!openDropMenu_)
        {
            chosen(0);
            return;
        }
        std::vector<QtMenuPopupRow> rows(2);
        rows[0].text = Text(paused ? IDS_PROGDLGRESUME : IDS_PROGDLGPAUSE);
        rows[0].id = 1;
        rows[1].text = Text(IDS_PROGDLGSETSPLIM);
        rows[1].id = 2;
        if (queued)
        {
            QtMenuPopupRow wait;
            wait.text = Text(IDS_PROGDLGAUTOPAUSE);
            wait.id = 3;
            wait.unavailable = operationsQueue_.Count() <= 1;
            rows.push_back(wait);
        }
        openDropMenu_(rows, global, keyboard, std::move(chosen));
    };
    callbacks.speedLimit = [this, weakRun](std::function<void()> done) {
        const auto r = weakRun.lock();
        if (!r || !r->progress || spec_.catalog == nullptr || QtSpeedLimitDialog::Template(*spec_.catalog) == nullptr)
        {
            done();
            return;
        }
        BOOL use;
        DWORD limit;
        {
            std::lock_guard<std::mutex> hold(r->status->lock);
            use = r->status->useSpeedLimit;
            limit = r->status->speedLimit;
        }
        if (!use && limit == 1)
            limit = lastUsedSpeedLimit_;
        QWidget* owner = r->progress;
        auto* dialog = new QtSpeedLimitDialog(*spec_.catalog, use != FALSE, limit, QtControls(), owner,
                                              [this, owner](const std::wstring& title, const std::wstring& text) {
                                                  QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), owner);
                                              });
        dialog->setObjectName("speedLimitDialog");
        dialog->Open([this, dialog, weakRun, done](int result) {
            dialog->deleteLater();
            if (const auto run = weakRun.lock(); run && result == 1)
            {
                if (dialog->UseSpeedLimit())
                    lastUsedSpeedLimit_ = dialog->SpeedLimit();
                std::lock_guard<std::mutex> hold(run->status->lock);
                run->status->useSpeedLimit = dialog->UseSpeedLimit() ? TRUE : FALSE;
                run->status->speedLimit = dialog->SpeedLimit();
                if (run->job)
                    run->job->limitBufferSize = run->status->LimitBufferSize(static_cast<int>(PaneFileCopyBuffer));
            }
            done();
        });
    };
    callbacks.autoPause = [this, weakRun]() {
        const auto r = weakRun.lock();
        if (!r)
            return;
        if (r->progress)
            r->progress->SetAutoPaused();
        if (const std::optional<const void*> next = operationsQueue_.AutoPause(r.get()))
            ResumeQueued(*next);
    };
    callbacks.queuePaused = [this, weakRun](bool paused) {
        if (const auto r = weakRun.lock(); r && operationsQueue_.Contains(r.get()))
            operationsQueue_.SetPaused(r.get(), paused ? SalQueuedState::ManuallyPaused : SalQueuedState::Running);
    };
    callbacks.minimized = [weakRun](bool minimized) {
        if (const auto r = weakRun.lock())
        {
            r->background = minimized;
            if (r->job)
                r->job->SetBackground(minimized);
        }
    };
    callbacks.cancelled = [weakRun]() {
        if (const auto r = weakRun.lock())
        {
            r->cancelled = true;
            if (r->job)
                r->job->cancel = true;
        }
    };
    const PaneCellFormats sizes = freeSpaceFormats_;
    callbacks.size = [sizes](std::uint64_t size) { return PaneDiskSizeText(size, 4, sizes.sizeUnits, sizes.decimal); };
    const bool showStatus = !run->move || !SameVolume(run->sourceFolder, run->targetFolder);
    run->progress = new QtProgressDialog(*spec_.catalog,
                                         Text(run->convert      ? IDS_CONVERTTITLE
                                              : run->changeCase ? IDS_CHANGECASE
                                              : run->remove     ? IDS_DELETE
                                              : run->move       ? IDS_MOVE
                                                                : IDS_COPY),
                                         PathSeparator(NativePathFlavor()), QtControls(), window(), std::move(callbacks),
                                         showStatus && !run->remove && !run->changeCase && !run->convert);
    run->progress->setObjectName("progressDialog");
    if (run->ended)
        run->progress->setWindowModality(Qt::ApplicationModal);
    run->progress->SetQueueSubject(run->queueSubject);
    copyRuns_.erase(std::remove_if(copyRuns_.begin(), copyRuns_.end(), [](const std::weak_ptr<CopyRun>& w) { return w.expired(); }),
                    copyRuns_.end());
    copyRuns_.push_back(run);
    run->owner = run->progress;
    {
        std::lock_guard<std::mutex> hold(run->status->lock);
        run->status->transfer.JustConnected(OperationClock());
        run->status->progress.JustConnected(OperationClock());
        if (run->options.useSpeedLimit)
        {
            run->status->useSpeedLimit = TRUE;
            run->status->speedLimit = run->options.speedLimit;
        }
    }
    if (queued)
    {
        bool startPaused = false;
        operationsQueue_.Add(run.get(), run->options.startOnIdle, startPaused);
        if (startPaused)
            run->progress->StartAutoPaused(run->sourceFolder, run->typedTarget);
    }
    run->progress->Show();
    if (run->progress->Paused())
        QTimer::singleShot(0, run->progress, [p = run->progress] {
            if (p)
                p->showMinimized();
        });
    CopyStep(run);
}

int QtMainClient::RunningProgressCount() const
{
    int count = 0;
    for (const auto& weak : copyRuns_)
        if (const auto run = weak.lock(); run && run->progress)
            ++count;
    return count;
}

bool QtMainClient::ConfirmClose(std::function<void()> closeAgain)
{
    for (int panel = 0; panel < 2; ++panel)
        if (TabBusy(panel))
        {
            heldCommands_[panel].push_back(std::move(closeAgain));
            return false;
        }
    auto running = [this]
    { return RunningProgressCount(); };
    if (running() == 0 || spec_.catalog == nullptr || QtExitingDialog::Template(*spec_.catalog) == nullptr)
        return true;
    if (exiting_)
        return false;
    QtExitingDialog::Callbacks callbacks;
    callbacks.running = running;
    callbacks.cancelAll = [this]() {
        for (const std::weak_ptr<CopyRun>& w : copyRuns_)
            if (const auto r = w.lock(); r && r->progress)
            {
                r->cancelled = true;
                r->noBeep = true;
                if (r->job)
                    r->job->cancel = true;
                for (QWidget* child : r->progress->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
                    if (auto* question = dynamic_cast<QtDialogHost*>(child); question != nullptr && question->isVisible())
                        question->Command(2);
                if (r->paused || r->progress->Paused())
                    r->progress->SetPaused(false);
            }
    };
    callbacks.focusNext = [this]() {
        std::vector<QtProgressDialog*> windows;
        for (const std::weak_ptr<CopyRun>& w : copyRuns_)
            if (const auto r = w.lock(); r && r->progress)
                windows.push_back(r->progress);
        if (windows.empty())
            return;
        QtProgressDialog* next = windows[static_cast<size_t>(nextFocusedOperation_++) % windows.size()];
        next->showNormal();
        next->raise();
        next->activateWindow();
    };
    exiting_ = new QtExitingDialog(*spec_.catalog, QtControls(), window(), std::move(callbacks));
    exiting_->setObjectName("exitingDialog");
    QPointer<QtExitingDialog> dialog = exiting_;
    exiting_->Open([this, dialog, closeAgain](int result) {
        if (dialog)
            dialog->deleteLater();
        exiting_ = nullptr;
        if (result == 1)
            QTimer::singleShot(0, this, closeAgain);
    });
    exiting_->Start();
    return false;
}

void QtMainClient::ResumeQueued(const void* id)
{
    for (const std::weak_ptr<CopyRun>& w : copyRuns_)
        if (const auto r = w.lock(); r && r.get() == id && r->progress)
        {
            r->progress->SetPaused(false);
            return;
        }
}

std::optional<tabs::PanelLocation> QtMainClient::SuggestedDestination(int source, const std::wstring& family, unsigned supported,
                                                                      const std::function<bool(const tabs::PanelLocation&)>& eligible)
{
    const int other = 1 - source;
    CaptureTab(other);
    auto& opposite = (other ? right_ : left_)->TabStrip()->tabs;
    opposite.SeedOrdinaryRecency();
    tabs::PanelTabPairs pairs(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
    const auto mate = pairs.Mate(pairs.Handle(source, pairs.Panel(source).Active()));
    const auto* peer = pairs.Resolve(mate);
    const auto* tree = IsTreePanel(source) ? (source ? right_ : left_)->TreePane() : nullptr;
    const std::wstring place = tree != nullptr ? tree->ActionPath() : livePaths_[source];
    const auto excluded = peer && peer->Kind == tabs::LocationKind::Disk && QtPlatformPathsEqual(place, peer->Primary) ? peer->Id : 0;
    return tabs::ResolveDestination(opposite, static_cast<tabs::DestinationPolicy>(tabs::NormalizeDestinationPolicy(spec_.tabPreferences.destinationPolicy)),
                                    spec_.tabPreferences.fixedFolder, family, supported, eligible, excluded,
                                    [&](std::uint32_t id) {
                                        const auto* state = tabLinks_.Find(Endpoint(other, opposite.At(opposite.IndexOf(id))));
                                        return !state || !state->HasFailedListing();
                                    })
        .Location;
}

tabs::PanelTabSet::DestinationIdentity QtMainClient::DestinationOwner(int source) const
{
    return (source ? left_ : right_)->TabStrip()->tabs.DestinationSession();
}

void QtMainClient::TreeFolderChanged(int panel, const std::wstring& folder)
{
    auto* owner = panel == 0 ? left_ : right_;
    auto* view = owner->TreePane();
    if (view == nullptr || view->isHidden() || folder.empty())
        return;
    if (view->Shows(owner->TabStrip()->tabs.ActiveTab()) && PathAtOrInside(NativePathFlavor(), view->CursorPath(), folder))
        view->Refresh();
    else
        view->FolderChanged(folder);
}

bool QtMainClient::IsTreePanel(int panel) const
{
    return (panel == 0 ? left_ : right_)->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree;
}

std::uint64_t QtMainClient::PanelFingerprint(int panel) const
{
    const QtPanel* owner = panel == 0 ? left_ : right_;
    std::uint64_t print = 1469598103934665603ull;
    const auto add = [&print](const std::wstring& text) {
        for (const wchar_t c : text)
            print = (print ^ static_cast<std::uint64_t>(c)) * 1099511628211ull;
        print = (print ^ 0x10000u) * 1099511628211ull;
    };
    add(std::to_wstring(owner->TabStrip()->tabs.ActiveTab().Id));
    if (IsTreePanel(panel))
    {
        add(owner->TreePane() != nullptr ? owner->TreePane()->ActionPath() : std::wstring());
        return print;
    }
    add(archive_[panel] ? archive_[panel]->file + L'|' + archive_[panel]->inner
                        : pluginFs_[panel] ? pluginFs_[panel]->fsName + L':' + pluginFs_[panel]->userPart : livePaths_[panel]);
    const auto* box = owner->ItemsBox();
    for (int i = 0; i < box->Model().RowCount(); i++)
        if (i == box->Caret() || box->Selected(i))
            add((box->Selected(i) ? L"+" : L" ") + box->Model().Row(i).name);
    return print;
}

bool QtMainClient::WithPluginSource(int panel, const std::function<void()>& run)
{
    if (panel < 0 || panel > 1 || SwitchingTabs() || LinkedListingUnavailable(panel))
        return false;
    const int before = std::exchange(pluginSource_, panel);
    const QPointer<QtMainClient> self(this);
    run();
    if (self)
        pluginSource_ = before;
    return true;
}

void QtMainClient::RecordCopyDestination(const tabs::PanelTabSet::DestinationIdentity& owner, const tabs::PanelLocation& location)
{
    RecordDestination(owner, L"copy-move", location);
}

void QtMainClient::RecordDestination(const tabs::PanelTabSet::DestinationIdentity& owner, const std::wstring& family,
                                     const tabs::PanelLocation& location)
{
    for (auto* panel : {left_, right_})
    {
        auto& set = panel->TabStrip()->tabs;
        if (owner && set.DestinationSession() == owner)
            set.RecordSuccessfulDestination(family, location);
    }
}

void QtMainClient::CopyStep(std::shared_ptr<CopyRun> run)
{
    IFileSystem& fs = QtPlatformFileSystem();
    auto finish = [this, run]() {
        if (run->destinationOwner && !run->incomplete && !run->cancelled && !run->plan.empty() && run->next == run->plan.size())
            RecordCopyDestination(run->destinationOwner, {tabs::LocationKind::Disk, run->targetFolder, {}});
        QTimer::singleShot(0, this, [run]() {
            run->copyHold.reset();
            run->pollHold.reset();
        });
        if (operationsQueue_.Contains(run.get()))
        {
            if (const std::optional<const void*> next = operationsQueue_.Ended(run.get(), false))
                QTimer::singleShot(0, this, [this, id = *next] { ResumeQueued(id); });
        }
        if (run->progress)
        {
            const bool wasActive = run->progress->isActiveWindow();
            if (ProgressEndBeeps(minBeepWhenDone_, wasActive, run->noBeep))
                Beep();
            run->progress->Finish();
            if (QWindow* handle = run->progress->windowHandle())
                handle->destroy();
            run->progress->deleteLater();
            run->progress = nullptr;
            if (wasActive && window()->isVisible() &&
                std::none_of(copyRuns_.begin(), copyRuns_.end(), [&run](const std::weak_ptr<CopyRun>& w) {
                    const auto r = w.lock();
                    return r && r != run && r->progress;
                }))
                QTimer::singleShot(0, this, [this] {
                    if (QApplication::activeModalWidget() == nullptr)
                        window()->activateWindow();
                });
            const bool others = std::any_of(copyRuns_.begin(), copyRuns_.end(), [&run](const std::weak_ptr<CopyRun>& w) {
                const auto r = w.lock();
                return r && r != run && r->progress;
            });
            if (!window()->isVisible() && !others)
                QTimer::singleShot(0, qApp, [] { QCoreApplication::quit(); });
        }
        const PathFlavor flavor = NativePathFlavor();
        for (int side = 0; side < 2; side++)
        {
            if (auto* view = (side ? right_ : left_)->TreePane(); view && !view->isHidden())
            {
                if (!run->remove)
                    view->FolderChanged(run->targetFolder);
                if (run->move || run->remove)
                    TreeFolderChanged(side, run->sourceFolder);
            }
            if (listers_[side] != nullptr &&
                (PathAtOrInside(flavor, livePaths_[side], run->targetFolder) || PathAtOrInside(flavor, livePaths_[side], run->sourceFolder)))
                RefreshPanel(side);
        }
        if (const auto ended = std::exchange(run->ended, nullptr))
            ended(!run->cancelled && run->next >= run->plan.size());
        if (!run->nextFocus.empty())
        {
            (run->panel == 0 ? left_ : right_)->ItemsBox()->SetNextFocusName(run->nextFocus);
            RefreshPanel(run->panel);
        }
    };
    if (run->next >= run->plan.size() || run->cancelled)
    {
        finish();
        return;
    }
    if (run->paused)
    {
        QTimer::singleShot(100, this, [this, run] { CopyStep(run); });
        return;
    }
    const PaneCopyItem item = run->plan[run->next];
    const bool itemFolder = item.step == PaneCopyStep::Move && (fs.GetFileAttributes(item.source.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0;
    auto advance = [this, run, item, itemFolder]() {
        const std::uint64_t weight = PaneCopyWeight(item, itemFolder);
        {
            std::lock_guard<std::mutex> hold(run->status->lock);
            const std::uint64_t data =
                item.step == PaneCopyStep::CopyFile || item.step == PaneCopyStep::MoveCopy ? run->status->fileDone : 0;
            if (item.step == PaneCopyStep::Move && !itemFolder)
                run->status->Add(item.size, true, 6500);
            if (weight > data)
                run->status->Add(weight - data, false, 6500);
            run->status->fileDone = 0;
        }
        run->totalDone += weight;
        if (run->progress)
            run->progress->SetProgress(1000, ProgressPermille(run->totalDone, run->totalSize));
        run->next++;
        QTimer::singleShot(0, this, [this, run] { CopyStep(run); });
    };
    auto skipItem = [this, run]() {
        run->LeaveBehind(run->plan[run->next].source);
        IFileSystem& fs = QtPlatformFileSystem();
        auto skipOne = [&]() {
            const PaneCopyItem& i = run->plan[run->next];
            run->totalDone += PaneCopyWeight(i, i.step == PaneCopyStep::Move &&
                                                    (fs.GetFileAttributes(i.source.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0);
            run->next++;
        };
        const PaneCopyItem skipped = run->plan[run->next];
        skipOne();
        if (skipped.step == PaneCopyStep::CreateFolder)
        {
            const std::wstring inside = PathJoin(NativePathFlavor(), skipped.target, L"");
            while (run->next < run->plan.size() &&
                   (run->plan[run->next].target.compare(0, inside.size(), inside) == 0 ||
                    (run->plan[run->next].step == PaneCopyStep::CopyDirTime && run->plan[run->next].target == skipped.target) ||
                    (run->plan[run->next].step == PaneCopyStep::DeleteFolder && run->plan[run->next].source == skipped.source)))
                skipOne();
        }
        if (skipped.step == PaneCopyStep::CreateLink && run->next < run->plan.size() && run->plan[run->next].source == skipped.source &&
            (run->plan[run->next].step == PaneCopyStep::DeleteFile || run->plan[run->next].step == PaneCopyStep::DeleteFolder))
            skipOne();
        {
            std::lock_guard<std::mutex> hold(run->status->lock);
            run->status->fileDone = 0;
        }
        QTimer::singleShot(0, this, [this, run] { CopyStep(run); });
    };
    auto fileError = [this, run, finish, skipItem](std::uint32_t captionId, const std::wstring& path, const std::wstring& error,
                                         bool* skipAllOfKind, std::function<QtFileErrorDialog*(QWidget*)> make = {},
                                         std::function<bool(bool skip)> leaving = {}, bool alwaysAsk = false) {
        auto skip = [skipItem, finish, leaving] {
            if (!leaving || leaving(true))
                skipItem();
            else
                finish();
        };
        if (*skipAllOfKind && !alwaysAsk)
        {
            skip();
            return;
        }
        QWidget* owner = run->owner != nullptr ? run->owner : window();
        auto* dialog = make ? make(owner)
                            : new QtFileErrorDialog(*spec_.catalog, Text(captionId), path, error, PathSeparator(NativePathFlavor()),
                                                    QtControls(), owner);
        dialog->setObjectName("fileErrorDialog");
        if (run->progress)
            run->progress->SetAsking(true);
        dialog->Open([this, dialog, run, finish, skip, skipAllOfKind, leaving](int answer) {
            dialog->deleteLater();
            if (run->progress)
                run->progress->SetAsking(false);
            switch (answer)
            {
            case 4:
                CopyStep(run);
                break;
            case IDB_SKIP:
                skip();
                break;
            case IDB_SKIPALL:
                *skipAllOfKind = true;
                skip();
                break;
            default:
                if (leaving)
                    leaving(false);
                finish();
                break;
            }
        });
    };
    if (run->progress)
    {
        switch (item.step)
        {
        case PaneCopyStep::CopyFile: run->progress->SetOperation(Text(IDS_COPYING), run->Shown(item.source), Text(IDS_COPYINGPREP), item.target); break;
        case PaneCopyStep::CreateFolder: run->progress->SetOperation(Text(IDS_CREATINGDIR), item.target, std::wstring(), std::wstring()); break;
        case PaneCopyStep::Move:
        case PaneCopyStep::MoveCopy: run->progress->SetOperation(Text(IDS_MOVING), run->Shown(item.source), Text(IDS_MOVINGPREP), item.target); break;
        case PaneCopyStep::DeleteFile:
        case PaneCopyStep::DeleteFolder: run->progress->SetOperation(Text(IDS_DELETING), run->Shown(item.source), std::wstring(), std::wstring()); break;
        case PaneCopyStep::CopyDirTime: break;
        case PaneCopyStep::CreateLink: run->progress->SetOperation(Text(IDS_COPYING), item.source, Text(IDS_COPYINGPREP), item.target); break;
        case PaneCopyStep::Convert: run->progress->SetOperation(Text(IDS_CONVERTING), item.source, std::wstring(), std::wstring()); break;
        }
        run->progress->SetProgress(0, ProgressPermille(run->totalDone, run->totalSize));
    }
    if (item.step == PaneCopyStep::Convert)
    {
        PaneConvertHooks hooks;
        hooks.cancelled = [run] { return run->cancelled; };
#if !defined(_WIN32)
        hooks.keepMode = [](const std::wstring& source, const std::wstring& temp) {
            QFile::setPermissions(QString::fromStdWString(temp), QFile::permissions(QString::fromStdWString(source)));
        };
#endif
        const std::shared_ptr<PaneConvertReplacement> pending = std::move(run->convertPending);
        run->convertPending.reset();
        const PaneConvertResult r = pending ? PaneConvertReplace(pending)
                                            : PaneConvertFile(NativePathFlavor(), fs, item.source, run->convertTable, run->convertEol, hooks);
        const std::wstring text = QtPlatformErrorText(r.error);
        switch (r.stage)
        {
        case PaneConvertStage::Done: advance(); return;
        case PaneConvertStage::Cancelled: finish(); return;
        case PaneConvertStage::Move:
            run->convertPending = r.replacement;
            fileError(0, r.path, text, &run->skipAllMove, [this, r, item, text](QWidget* owner) {
                return new QtFileErrorDialog(*spec_.catalog, false, r.path, item.source, text, PathSeparator(NativePathFlavor()),
                                             QtControls(), owner);
            }, [this, run, r](bool skip) {
                run->convertPending.reset();
                const bool goOn = r.replacement->Stop(skip);
                for (const auto& [left, error] : r.replacement->Retained())
                    ShowError(IDS_ERROROVERWRITINGFILE, left + L"\n\n" + QtPlatformErrorText(error));
                return goOn;
            }, r.replacement->Recovery());
            return;
        case PaneConvertStage::InvalidName:
        case PaneConvertStage::Open: fileError(IDS_ERROROPENINGFILE, r.path, text, &run->skipAllOpenIn); return;
        case PaneConvertStage::CreateTemp: fileError(IDS_ERRORCREATINGTMPFILE, r.path, text, &run->skipAllOpenOut); return;
        case PaneConvertStage::Read: fileError(IDS_ERRORREADINGFILE, r.path, text, &run->skipAllRead); return;
        case PaneConvertStage::Write: fileError(IDS_ERRORWRITINGFILE, r.path, text, &run->skipAllWrite); return;
        }
        return;
    }
    if (item.step == PaneCopyStep::CopyDirTime)
    {
        if (run->createdFolders.count(item.target) == 0)
        {
            advance();
            return;
        }
        if (run->progress)
            run->progress->SetOperation(Text(IDS_CHANGINGATTRS), item.target, std::wstring(), std::wstring());
        const DWORD attr = fs.GetFileAttributes(item.target.c_str());
        const bool lift = attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY) != 0;
        if (lift)
            fs.SetFileAttributes(item.target.c_str(), attr & ~FILE_ATTRIBUTE_READONLY);
        DWORD error = NO_ERROR;
        bool set = false;
        const HANDLE folder = fs.CreateFile(item.target.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                            FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (folder != INVALID_HANDLE_VALUE)
        {
            const FILETIME modified = SalToFileTime(item.time);
            const FileResult result = fs.SetHandleFileTime(folder, nullptr, nullptr, &modified);
            set = result.success;
            if (!set)
                error = result.errorCode;
            fs.CloseFileHandle(folder);
        }
        else
            error = SalGetLastError();
        if (lift)
            fs.SetFileAttributes(item.target.c_str(), attr);
        if (set || run->ignoreAllDirTime)
        {
            if (!set) run->incomplete = true;
            advance();
            return;
        }
        auto* dialog = new QtFileErrorDialog(QtFileErrorDialog::DirTime{}, *spec_.catalog, item.target,
                                             error != NO_ERROR ? QtPlatformErrorText(error) : Text(IDS_VIEWER_UNKNOWNERR),
                                             PathSeparator(NativePathFlavor()), QtControls(), run->owner != nullptr ? run->owner : window());
        dialog->setObjectName("dirTimeErrorDialog");
        if (run->progress)
            run->progress->SetAsking(true);
        dialog->Open([this, dialog, run, advance](int answer) {
            dialog->deleteLater();
            if (run->progress)
                run->progress->SetAsking(false);
            switch (answer)
            {
            case IDB_IGNOREALL:
                run->ignoreAllDirTime = true;
                [[fallthrough]];
            case IDB_IGNORE: run->incomplete = true; advance(); break;
            default:
                run->cancelled = true;
                CopyStep(run);
                break;
            }
        });
        return;
    }
    if (run->move && (item.step == PaneCopyStep::DeleteFile || item.step == PaneCopyStep::DeleteFolder) && run->left.Keeps(item.source))
    {
        advance();
        return;
    }
    if (item.step == PaneCopyStep::DeleteFile || item.step == PaneCopyStep::DeleteFolder)
    {
        const bool file = item.step == PaneCopyStep::DeleteFile;
        auto remove = [this, run, item, file, fileError, advance]() {
            IFileSystem& fs = QtPlatformFileSystem();
            if ((item.attributes & FILE_ATTRIBUTE_READONLY) != 0)
                fs.SetFileAttributes(item.source.c_str(), item.attributes & ~FILE_ATTRIBUTE_READONLY);
            const std::wstring leaf = item.source.substr(item.source.find_last_of(PathSeparator(NativePathFlavor())) + 1);
            if (file && run->recycleMasks != nullptr && ConfigRecycleFile(*run->recycleMasks, leaf, QtPlatformMaskFolds()))
            {
                const std::uint32_t error = QtPlatformRecycle(static_cast<std::uintptr_t>(window()->winId()), {item.source});
                if (error == 0)
                {
                    advance();
                    return;
                }
                fileError(IDS_ERRORDELETINGFILE, item.source, QtPlatformErrorText(error), &run->skipAllDelete);
                return;
            }
            std::vector<int> released;
            if (run->treeSource && !file && notifier_)
                for (int side : {0, 1})
                    if (automaticRefresh_[side] && QtPlatformPathsEqual(livePaths_[side], item.source))
                    {
                        notifier_->RemoveWatch(&listers_[side]);
                        released.push_back(side);
                    }
            const FileResult removed = file ? fs.DeleteFile(item.source.c_str()) : fs.RemoveDirectory(item.source.c_str());
            if (!removed.success)
                for (int side : released) Watch(side, true);
            if (removed.success)
            {
                advance();
                return;
            }
            fileError(file ? IDS_ERRORDELETINGFILE : IDS_ERRORDELETINGDIR, item.source, QtPlatformErrorText(removed.errorCode),
                      &run->skipAllDelete);
        };
        if (file && (item.attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0 && !run->deleteHiddenAll && confirmSHFileDel_)
        {
            if (run->skipAllHidden)
            {
                run->incomplete = true;
                advance();
                return;
            }
            auto* dialog = new QtFileErrorDialog(QtFileErrorDialog::SystemOrHidden{}, *spec_.catalog, Text(IDS_CONFIRMSHFILEDELETE),
                                                 item.source, Text(IDS_DELETESHFILE), PathSeparator(NativePathFlavor()), QtControls(),
                                                 run->owner != nullptr ? run->owner : window());
            dialog->setObjectName("systemOrHiddenDialog");
            if (run->progress)
                run->progress->SetAsking(true);
            dialog->Open([this, dialog, run, remove, advance](int answer) {
                dialog->deleteLater();
                if (run->progress)
                    run->progress->SetAsking(false);
                switch (answer)
                {
                case IDB_ALL:
                    run->deleteHiddenAll = true;
                    [[fallthrough]];
                case 6:
                    remove();
                    break;
                case IDB_SKIPALL:
                    run->skipAllHidden = true;
                    [[fallthrough]];
                case IDB_SKIP:
                    run->incomplete = true;
                    advance();
                    break;
                default:
                    run->cancelled = true;
                    CopyStep(run);
                    break;
                }
            });
            return;
        }
        remove();
        return;
    }
    auto moveError = [this, run, item, fileError, itemFolder](DWORD error) {
        const std::wstring text = QtPlatformErrorText(error);
        fileError(0, item.source, text, &run->skipAllMove, [this, item, itemFolder, text](QWidget* owner) {
            return new QtFileErrorDialog(*spec_.catalog, itemFolder, item.source, item.target, text, PathSeparator(NativePathFlavor()),
                                         QtControls(), owner);
        });
    };
    if (item.step == PaneCopyStep::Move)
    {
        auto expand = [this, run, item](bool sameVolume) {
            std::vector<PaneCopyItem> sub;
            std::wstring failedPath;
            DWORD error = 0;
            const PathFlavor flavor = NativePathFlavor();
            const std::optional<std::wstring> sourceParent = PathParent(flavor, item.source);
            const std::optional<std::wstring> targetParent = PathParent(flavor, item.target);
            if (!sourceParent || !targetParent ||
                !PaneMoveTreePlan(flavor, QtPlatformFileSystem(), *sourceParent, {PathLeaf(flavor, item.source)}, *targetParent,
                                  PathLeaf(flavor, item.target), sameVolume, sub, failedPath, error, run->options, run->filter) ||
                (sub.size() == 1 && sub.front().step == PaneCopyStep::Move))
                return false;
            for (const PaneCopyItem& added : sub)
                if (added.step == PaneCopyStep::MoveCopy)
                    run->totalFileSize += added.size;
            run->plan.erase(run->plan.begin() + static_cast<std::ptrdiff_t>(run->next));
            run->plan.insert(run->plan.begin() + static_cast<std::ptrdiff_t>(run->next), sub.begin(), sub.end());
            QTimer::singleShot(0, this, [this, run] { CopyStep(run); });
            return true;
        };
        auto moveIt = [this, run, item, moveError, advance, expand]() {
            IFileSystem& fs = QtPlatformFileSystem();
            const FileResult moved = fs.MoveFile(item.source.c_str(), item.target.c_str());
            if (moved.success)
            {
                advance();
                return;
            }
            const bool folder = (fs.GetFileAttributes(item.source.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (folder && moved.errorCode == ERROR_NOT_SAME_DEVICE && expand(false))
                return;
            moveError(moved.errorCode);
        };
        const DWORD targetAttributes = fs.GetFileAttributes(item.target.c_str());
        if (targetAttributes == INVALID_FILE_ATTRIBUTES || QtPlatformPathsEqual(item.source, item.target) ||
            QtPlatformCaseOnlyRename(item.source, item.target))
        {
            moveIt();
            return;
        }
        const bool sourceFolder = (fs.GetFileAttributes(item.source.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (sourceFolder && (targetAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            if (!expand(true))
                moveError(ERROR_ACCESS_DENIED);
            return;
        }
        if (sourceFolder || (targetAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            moveError(ERROR_ALREADY_EXISTS);
            return;
        }
        auto replace = [this, item, moveIt]() {
            IFileSystem& fs = QtPlatformFileSystem();
            const DWORD a = fs.GetFileAttributes(item.target.c_str());
            if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY) != 0)
                fs.SetFileAttributes(item.target.c_str(), a & ~FILE_ATTRIBUTE_READONLY);
            fs.DeleteFile(item.target.c_str());
            moveIt();
        };
        if (run->overwriteAll || (!confirmFileOver_ && !run->options.overwriteOlder))
        {
            replace();
            return;
        }
        if (run->skipAll)
        {
            run->LeaveBehind(item.source);
            advance();
            return;
        }
        if (run->options.overwriteOlder)
        {
            FileInfo source{}, existing{};
            if (fs.GetFileInfo(item.source.c_str(), source).success && fs.GetFileInfo(item.target.c_str(), existing).success)
            {
                if (PaneSourceIsNewer(source.lastWriteTime, existing.lastWriteTime))
                    replace();
                else
                {
                    run->LeaveBehind(item.source);
                    advance();
                }
                return;
            }
        }
        std::wstring targetInfo, sourceInfo;
        OverwriteInfo(item.target, targetInfo);
        OverwriteInfo(item.source, sourceInfo);
        auto* dialog = new QtOverwriteDialog(*spec_.catalog, run->Shown(item.target), targetInfo, run->Shown(item.source), sourceInfo,
                                             PathSeparator(NativePathFlavor()), QtControls(),
                                             run->owner != nullptr ? run->owner : window(), true);
        dialog->setObjectName("overwriteDialog");
        dialog->Open([this, dialog, run, item, replace, advance](int answer) {
            dialog->deleteLater();
            switch (answer)
            {
            case 6:
                replace();
                break;
            case IDB_ALL:
                run->overwriteAll = true;
                replace();
                break;
            case IDB_SKIP:
                run->LeaveBehind(item.source);
                advance();
                break;
            case IDB_SKIPALL:
                run->skipAll = true;
                run->LeaveBehind(item.source);
                advance();
                break;
            default:
                run->cancelled = true;
                run->next = run->plan.size();
                CopyStep(run);
                break;
            }
        });
        return;
    }
    const auto volumeHasStreams = [&fs, run](const std::wstring& path) {
        const std::wstring folder = PathParent(NativePathFlavor(), path).value_or(path);
        const auto known = run->volumeStreams.find(folder);
        if (known != run->volumeStreams.end())
            return known->second;
        VolumeCapabilities caps{};
        return run->volumeStreams[folder] = fs.QueryVolumeCapabilities(folder.c_str(), caps).success && caps.SupportsADS();
    };
    std::function<void()> folderMade;
    if (item.step == PaneCopyStep::CreateFolder)
    {
        const DWORD a = fs.GetFileAttributes(item.target.c_str());
        if (a != INVALID_FILE_ATTRIBUTES)
        {
            if ((a & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                fileError(IDS_ERRORCREATINGDIR, item.target, Text(IDS_NAMEALREADYUSED), &run->skipAllDirExists);
                return;
            }
            if (!configConfirmations_.dirOver || run->dirOverwriteAll)
            {
                advance();
                return;
            }
            if (run->skipAllDirOver)
            {
                skipItem();
                return;
            }
            std::wstring targetInfo, sourceInfo;
            DirOverwriteInfo(item.target, targetInfo);
            DirOverwriteInfo(item.source, sourceInfo);
            QWidget* owner = run->owner != nullptr ? run->owner : window();
            auto* dialog = new QtOverwriteDialog(*spec_.catalog, run->Shown(item.target), targetInfo, run->Shown(item.source), sourceInfo,
                                                 PathSeparator(NativePathFlavor()), QtControls(), owner, true, true);
            dialog->setObjectName("overwriteDialog");
            if (run->progress)
                run->progress->SetAsking(true);
            dialog->Open([dialog, run, advance, skipItem, finish](int id) {
                dialog->deleteLater();
                if (run->progress)
                    run->progress->SetAsking(false);
                switch (id)
                {
                case IDB_ALL:
                    run->dirOverwriteAll = true;
                    [[fallthrough]];
                case 6: advance(); break;
                case IDB_SKIPALL:
                    run->skipAllDirOver = true;
                    [[fallthrough]];
                case IDB_SKIP: skipItem(); break;
                default: finish(); break;
                }
            });
            return;
        }
        const FileResult made = fs.CreateDirectory(item.target.c_str());
        if (!made.success)
        {
            fileError(IDS_ERRORCREATINGDIR, item.target, QtPlatformErrorText(made.errorCode), &run->skipAllDirCreate);
            return;
        }
        folderMade = [&fs, run, item, advance] {
            if (!item.source.empty())
            {
                const DWORD srcAttrs = fs.GetFileAttributes(item.source.c_str());
                if (srcAttrs != INVALID_FILE_ATTRIBUTES)
                {
                    const DWORD attrs = srcAttrs & run->clearReadonlyMask &
                                        (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE);
                    if (attrs != 0)
                        fs.SetFileAttributes(item.target.c_str(), attrs);
                }
            }
            run->createdFolders.insert(item.target);
            advance();
        };
        if (item.source.empty() || run->options.ignoreADS || !volumeHasStreams(item.source) ||
            !PaneFileCopy::FolderHasStreams(fs, item.source, item.source.compare(0, 2, L"\\\\") == 0))
        {
            folderMade();
            return;
        }
    }
    if (item.step == PaneCopyStep::CreateLink)
    {
        const FileResult made = QtPlatformCloneLink(item.source, item.target);
        if (!made.success)
        {
            fileError(IDS_ERRORCREATINGDIR, item.source, QtPlatformErrorText(made.errorCode), &run->skipAllDirCreate);
            return;
        }
        advance();
        return;
    }
    auto copier = std::make_shared<PaneFileCopy>(fs, run->disk, item.source, item.target, item.size, item.attributes,
                                                 run->clearReadonlyMask);
    copier->SetOptions(run->options.overwriteOlder, run->options.copyAttrs);
    if (!run->options.ignoreADS && volumeHasStreams(item.source))
        copier->SetStreams(true, volumeHasStreams(item.target), item.source.compare(0, 2, L"\\\\") == 0);
    if (folderMade)
        copier->SetFolder();
    std::uint64_t transferredAtStart;
    {
        std::lock_guard<std::mutex> hold(run->status->lock);
        run->status->fileDone = 0;
        transferredAtStart = run->status->transferred;
    }
    auto skipped = [this, run, item, transferredAtStart, skipItem, folder = static_cast<bool>(folderMade)]() {
        if (folder)
        {
            skipItem();
            return;
        }
        run->LeaveBehind(item.source);
        {
            std::lock_guard<std::mutex> hold(run->status->lock);
            run->status->transferred = transferredAtStart + item.size;
            run->status->fileDone = 0;
        }
        run->totalDone += PaneCopyWeight(item, false);
        if (run->progress)
            run->progress->SetProgress(0, ProgressPermille(run->totalDone, run->totalSize));
        run->next++;
        QTimer::singleShot(0, this, [this, run] { CopyStep(run); });
    };
    auto go = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> weakGo = go;
    *go = [this, run, item, copier, advance, skipped, weakGo, transferredAtStart, folderMade]() {
        const auto again = weakGo.lock();
        if (!again)
            return;
        auto answer = [this, run, copier, advance, skipped, again](PaneFileCopyAnswer a, bool shown) {
            if (a == PaneFileCopyAnswer::Ignore)
                run->incomplete = true;
            copier->Answer(a, shown);
            switch (copier->state())
            {
            case PaneFileCopy::State::Skipped: skipped(); break;
            case PaneFileCopy::State::Cancelled:
                run->cancelled = true;
                CopyStep(run);
                break;
            default: (*again)(); break;
            }
        };
        auto job = std::make_shared<FileCopyJob>();
        job->status = run->status;
        job->paused = run->paused;
        job->background = run->background;
        job->transferredAtStart = transferredAtStart;
        run->job = job;
        {
            std::lock_guard<std::mutex> hold(run->status->lock);
            job->limitBufferSize = run->status->LimitBufferSize(static_cast<int>(PaneFileCopyBuffer));
        }
        copier->SetBlockLimit([j = job.get()]() { return static_cast<std::uint32_t>(j->limitBufferSize.load()); });
        auto poll = std::make_shared<std::function<void()>>();
        std::weak_ptr<std::function<void()>> weakPoll = poll;
        *poll = [this, run, job, item, copier, advance, skipped, answer, weakPoll, again, folderMade]() {
            std::uint64_t done;
            {
                std::lock_guard<std::mutex> hold(run->status->lock);
                done = run->status->fileDone;
            }
            if (run->progress)
                run->progress->SetProgress(ProgressPermille(done, PaneCopyWeight(item, false)),
                                           ProgressPermille(run->totalDone + done, run->totalSize));
            if (!job->done)
            {
                if (const auto next = weakPoll.lock())
                    QTimer::singleShot(100, [weakNext = std::weak_ptr<std::function<void()>>(next)] {
                        if (const auto n = weakNext.lock())
                            (*n)();
                    });
                return;
            }
            if (job->handled)
                return;
            job->handled = true;
            job->thread.join();
            run->job.reset();
            QTimer::singleShot(0, this, [run, weakPoll]() {
                const auto self = weakPoll.lock();
                if (self && run->pollHold == self)
                    run->pollHold.reset();
            });
            switch (job->state)
            {
            case PaneFileCopy::State::Done:
                if (folderMade)
                    folderMade();
                else if (item.step == PaneCopyStep::MoveCopy)
                    RemoveMovedSource(run, item, advance);
                else
                    advance();
                return;
            case PaneFileCopy::State::Skipped: skipped(); return;
            case PaneFileCopy::State::Cancelled:
                run->cancelled = true;
                CopyStep(run);
                return;
            default: break;
            }
            if (run->cancelled)
            {
                answer(PaneFileCopyAnswer::Cancel, false);
                return;
            }
            AskFileCopy(run, *copier, answer);
        };
        run->pollHold = poll;
        const std::uint32_t failed = StartWorker(job->thread, [this, job, copier, weakPoll]() {
            job->Started();
            job->state = copier->Run(job.get());
            {
                std::lock_guard<std::mutex> hold(job->threadLock);
                job->threadId = 0;
            }
            job->done = true;
            QMetaObject::invokeMethod(this, [weakPoll] {
                if (const auto p = weakPoll.lock())
                    (*p)();
            }, Qt::QueuedConnection);
        });
        if (failed != 0)
        {
            run->job.reset();
            run->pollHold.reset();
            run->cancelled = true;
            CopyStep(run);
            ShowOperationNotStarted(failed);
            return;
        }
        (*poll)();
    };
    run->copyHold = go;
    (*go)();
}

void QtMainClient::Beep()
{
    QApplication::beep();
    setProperty("beeps", property("beeps").toInt() + 1);
}

DWORD QtMainClient::ClearReadonlyMaskFor(const std::wstring& sourceFolder) const
{
    IFileSystem& fs = QtPlatformFileSystem();
    std::wstring root;
    if (!fs.QueryVolumePathName(sourceFolder.c_str(), root).success)
        return 0xFFFFFFFF;
    auto fileSystem = [&fs, &root](std::wstring& name) {
        VolumeInformation info;
        if (!fs.QueryVolumeInformation(root.c_str(), VolumeInfoFileSystem, info).success)
            return false;
        name = info.fileSystemName;
        return true;
    };
#ifdef _WIN32
    return OperationClearReadonlyMask(configGeneral_.clearReadOnly, fs.QueryDriveType(root.c_str()), fileSystem);
#else
    std::wstring name;
    return fileSystem(name) ? OperationClearReadonlyMaskWithoutDriveTypes(configGeneral_.clearReadOnly, name) : 0xFFFFFFFF;
#endif
}

bool QtMainClient::SameVolume(const std::wstring& a, const std::wstring& b) const
{
    IFileSystem& fs = QtPlatformFileSystem();
    std::wstring from, to;
    return fs.QueryVolumePathName(a.c_str(), from).success && fs.QueryVolumePathName(b.c_str(), to).success &&
           QtPlatformPathsEqual(from, to);
}

void QtMainClient::RemoveMovedSource(std::shared_ptr<CopyRun> run, const PaneCopyItem& item, std::function<void()> done)
{
    IFileSystem& fs = QtPlatformFileSystem();
    const DWORD a = fs.GetFileAttributes(item.source.c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY) != 0)
        fs.SetFileAttributes(item.source.c_str(), a & ~FILE_ATTRIBUTE_READONLY);
    const FileResult removed = fs.DeleteFile(item.source.c_str());
    if (removed.success || run->skipAllDelete)
    {
        if (!removed.success) run->LeaveBehind(item.source);
        done();
        return;
    }
    if (run->cancelled)
    {
        CopyStep(run);
        return;
    }
    auto* dialog = new QtFileErrorDialog(*spec_.catalog, Text(IDS_ERRORDELETINGFILE), item.source, QtPlatformErrorText(removed.errorCode),
                                         PathSeparator(NativePathFlavor()), QtControls(), run->owner != nullptr ? run->owner : window());
    dialog->setObjectName("fileErrorDialog");
    if (run->progress)
        run->progress->SetAsking(true);
    dialog->Open([this, dialog, run, item, done](int id) {
        dialog->deleteLater();
        if (run->progress)
            run->progress->SetAsking(false);
        switch (id)
        {
        case 4: RemoveMovedSource(run, item, done); break;
        case IDB_SKIPALL:
            run->skipAllDelete = true;
            [[fallthrough]];
        case IDB_SKIP: run->LeaveBehind(item.source); done(); break;
        default:
            run->cancelled = true;
            CopyStep(run);
            break;
        }
    });
}

void QtMainClient::AskFileCopy(std::shared_ptr<CopyRun> run, PaneFileCopy& copier,
                               std::function<void(PaneFileCopyAnswer, bool)> answer)
{
    const std::wstring path = copier.askedPath();
    const std::wstring error = QtPlatformErrorText(copier.error());
    const wchar_t separator = PathSeparator(NativePathFlavor());
    QWidget* owner = run->owner != nullptr ? run->owner : window();
    auto show = [this, run, answer](QtFileErrorDialog* dialog, bool* all, bool* skipAll, bool* ignoreAll) {
        if (run->progress)
            run->progress->SetAsking(true);
        dialog->Open([this, dialog, run, answer, all, skipAll, ignoreAll](int id) {
            dialog->deleteLater();
            if (run->progress)
                run->progress->SetAsking(false);
            switch (id)
            {
            case IDB_ALL:
                if (all != nullptr)
                    *all = true;
                [[fallthrough]];
            case 4:
            case 6:
                answer(PaneFileCopyAnswer::Retry, true);
                break;
            case IDB_SKIPALL:
                if (skipAll != nullptr)
                    *skipAll = true;
                [[fallthrough]];
            case IDB_SKIP: answer(PaneFileCopyAnswer::Skip, true); break;
            case IDB_IGNOREALL:
                if (ignoreAll != nullptr)
                    *ignoreAll = true;
                [[fallthrough]];
            case IDB_IGNORE: answer(PaneFileCopyAnswer::Ignore, true); break;
            default: answer(PaneFileCopyAnswer::Cancel, true); break;
            }
        });
    };
    auto fileError = [&](std::uint32_t captionId, bool* skipAll) {
        if (*skipAll)
        {
            answer(PaneFileCopyAnswer::Skip, false);
            return;
        }
        auto* dialog = new QtFileErrorDialog(*spec_.catalog, Text(captionId), path, error, separator, QtControls(), owner);
        dialog->setObjectName("fileErrorDialog");
        show(dialog, nullptr, skipAll, nullptr);
    };
    auto timeError = [&](std::uint32_t captionId, bool* skipAll, bool* ignoreAll) {
        if (*skipAll)
        {
            answer(PaneFileCopyAnswer::Skip, false);
            return;
        }
        if (*ignoreAll)
        {
            answer(PaneFileCopyAnswer::Ignore, false);
            return;
        }
        auto* dialog = new QtFileErrorDialog(QtFileErrorDialog::Ignorable{}, *spec_.catalog, Text(captionId), path, error, separator,
                                             QtControls(), owner);
        dialog->setObjectName("fileErrorDialog");
        show(dialog, nullptr, skipAll, ignoreAll);
    };
    switch (copier.asked())
    {
    case PaneFileCopyAsk::Overwrite:
    {
        if (run->overwriteAll || (!confirmFileOver_ && !run->options.overwriteOlder))
        {
            answer(PaneFileCopyAnswer::Retry, false);
            return;
        }
        if (run->skipAll)
        {
            answer(PaneFileCopyAnswer::Skip, false);
            return;
        }
        if (run->options.overwriteOlder)
        {
            switch (copier.OverwriteOlderAnswer())
            {
            case PaneFileCopy::OlderAnswer::Overwrite: answer(PaneFileCopyAnswer::Retry, true); return;
            case PaneFileCopy::OlderAnswer::Skip: answer(PaneFileCopyAnswer::Skip, true); return;
            case PaneFileCopy::OlderAnswer::Ask: break;
            }
        }
        std::wstring targetInfo, sourceInfo;
        OverwriteInfo(path, targetInfo);
        OverwriteInfo(run->plan[run->next].source, sourceInfo);
        auto* dialog = new QtOverwriteDialog(*spec_.catalog, run->Shown(path), targetInfo, run->Shown(run->plan[run->next].source), sourceInfo, separator,
                                             QtControls(), owner, true);
        dialog->setObjectName("overwriteDialog");
        if (run->progress)
            run->progress->SetAsking(true);
        dialog->Open([this, dialog, run, answer](int id) {
            dialog->deleteLater();
            if (run->progress)
                run->progress->SetAsking(false);
            switch (id)
            {
            case IDB_ALL:
                run->overwriteAll = true;
                [[fallthrough]];
            case 6: answer(PaneFileCopyAnswer::Retry, true); break;
            case IDB_SKIPALL:
                run->skipAll = true;
                [[fallthrough]];
            case IDB_SKIP: answer(PaneFileCopyAnswer::Skip, true); break;
            default: answer(PaneFileCopyAnswer::Cancel, true); break;
            }
        });
        return;
    }
    case PaneFileCopyAsk::OverwriteHiddenOrSystem:
    {
        if (run->overwriteHiddenAll || !confirmSHFileOver_)
        {
            answer(PaneFileCopyAnswer::Retry, false);
            return;
        }
        if (run->skipAllHidden)
        {
            answer(PaneFileCopyAnswer::Skip, false);
            return;
        }
        auto* dialog = new QtFileErrorDialog(QtFileErrorDialog::SystemOrHidden{}, *spec_.catalog, Text(IDS_CONFIRMFILEOVERWRITING), path,
                                             Text(IDS_WANTOVERWRITESHFILE), separator, QtControls(), owner);
        dialog->setObjectName("systemOrHiddenDialog");
        show(dialog, &run->overwriteHiddenAll, &run->skipAllHidden, nullptr);
        return;
    }
    case PaneFileCopyAsk::OpenSource: fileError(IDS_ERROROPENINGFILE, &run->skipAllOpenIn); return;
    case PaneFileCopyAsk::OpenTarget: fileError(IDS_ERROROPENINGFILE, &run->skipAllOpenOut); return;
    case PaneFileCopyAsk::DeleteTarget: fileError(IDS_ERRORDELETINGFILE, &run->skipAllOpenOut); return;
    case PaneFileCopyAsk::Read: fileError(IDS_ERRORREADINGFILE, &run->skipAllRead); return;
    case PaneFileCopyAsk::Write: fileError(IDS_ERRORWRITINGFILE, &run->skipAllWrite); return;
    case PaneFileCopyAsk::GetFileTime: timeError(IDS_ERRORGETTINGFILETIME, &run->skipAllGetTime, &run->ignoreAllGetTime); return;
    case PaneFileCopyAsk::ListStreams: timeError(IDS_ERRORREADINGADS, &run->skipAllStreamLists, &run->ignoreAllStreamLists); return;
    case PaneFileCopyAsk::ReadStream: fileError(IDS_ERRORREADINGADS, &run->skipAllStreamRead); return;
    case PaneFileCopyAsk::WriteStream: fileError(IDS_ERRORWRITINGADS, &run->skipAllStreamWrite); return;
    case PaneFileCopyAsk::StreamsLost:
    {
        if (run->streamsLostAll || run->skipAllStreamsLost)
        {
            answer(run->streamsLostAll ? PaneFileCopyAnswer::Retry : PaneFileCopyAnswer::Skip, false);
            return;
        }
        auto* dialog = new QtFileErrorDialog(QtFileErrorDialog::StreamsLost{true, run->move}, *spec_.catalog, path, copier.lostStreams(),
                                             separator, QtControls(), owner);
        dialog->setObjectName("streamsLostDialog");
        show(dialog, &run->streamsLostAll, &run->skipAllStreamsLost, nullptr);
        return;
    }
    case PaneFileCopyAsk::SetFileTime: timeError(IDS_ERRORSETTINGFILETIME, &run->skipAllSetTime, &run->ignoreAllSetTime); return;
    case PaneFileCopyAsk::None: break;
    }
    answer(PaneFileCopyAnswer::Cancel, false);
}

void QtMainClient::AskRetryCancel(const std::wstring& title, const std::wstring& text, std::function<void(bool)> answered)
{
    QtSallyMessageBoxSpec spec;
    spec.title = title;
    spec.text = text;
    spec.type = SallyBoxRetryCancel;
    spec.icon = QtSystemIcon::Exclamation;
    QtSallyMessageBox::Start(*spec_.catalog, spec, QtControls(), window(),
                             [answered](int answer, bool) { answered(answer == SallyBoxIdRetry); });
}

void QtMainClient::AskSkipSkipAllCancel(const std::wstring& title, const std::wstring& text,
                                        std::function<void(PaneCountAnswer)> answered)
{
    QtSallyMessageBoxSpec spec;
    spec.title = title;
    spec.text = text;
    spec.type = SallyBoxYesNoCancel;
    spec.icon = QtSystemIcon::Exclamation;
    spec.defaultButton = 2;
    spec.aliases = std::to_wstring(SallyBoxIdYes) + L"\t" + Text(IDS_MSGBOXBTN_SKIP) + L"\t" + std::to_wstring(SallyBoxIdNo) + L"\t" +
                   Text(IDS_MSGBOXBTN_SKIPALL);
    QtSallyMessageBox::Start(*spec_.catalog, spec, QtControls(), window(), [answered](int answer, bool) {
        answered(answer == SallyBoxIdYes ? PaneCountAnswer::Skip
                                         : answer == SallyBoxIdNo ? PaneCountAnswer::SkipAll : PaneCountAnswer::Cancel);
    });
}

struct QtMainClient::FolderCount
{
    PaneFileSystemEnumerator enumerator;
    PaneCountSizeWalk walk;
    std::thread thread;
    std::atomic<bool> cancel{false}, hold{false};
    std::function<void(const PaneCountSizeWalk*)> counted;
    QPointer<QtWaitWindow> wait;
    bool asking = false;
    bool waitDue = false;

    FolderCount(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder, std::vector<PaneCountItem> items,
                PaneCountOptions options)
        : enumerator(flavor, fs), walk(flavor, enumerator, folder, std::move(items), std::move(options))
    {
    }
    ~FolderCount()
    {
        cancel = true;
        hold = false;
        if (thread.joinable())
            thread.join();
        if (wait)
        {
            wait->close();
            delete wait.data();
        }
    }
};

void QtMainClient::CountFolderSize(int panel, const std::wstring& name, std::function<void(std::optional<std::uint64_t>)> counted)
{
    if (archive_[panel] || pluginFs_[panel])
    {
        counted(archive_[panel] ? std::optional<std::uint64_t>(ArchiveSizesOf(panel, {name}).size) : std::nullopt);
        return;
    }
    CountItems(panel, {PaneCountItem{name, true, 0, FILE_ATTRIBUTE_DIRECTORY}}, PaneCountOptions(),
               [counted](const PaneCountSizeWalk* walk) {
                   counted(walk != nullptr ? std::optional<std::uint64_t>(walk->Total()) : std::nullopt);
               });
}

void QtMainClient::CountItems(int panel, std::vector<PaneCountItem> items, PaneCountOptions options,
                              std::function<void(const PaneCountSizeWalk*)> counted, std::wstring folder)
{
    if (count_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr)
    {
        counted(nullptr);
        return;
    }
    if (folder.empty())
        folder = livePaths_[panel];
    workDirectories_.Worked(panel);
    options.reparseTag = [](const std::wstring& path) -> std::uint32_t {
        std::vector<BYTE> data;
        std::uint32_t tag = 0;
        if (QtPlatformFileSystem().GetReparseData(path.c_str(), data).success && data.size() >= sizeof(tag))
            std::memcpy(&tag, data.data(), sizeof(tag));
        return tag;
    };
    for (PaneCountItem& item : items)
        if (item.isFolder && item.attributes == FILE_ATTRIBUTE_DIRECTORY)
            if (const DWORD attributes = QtPlatformFileSystem().GetFileAttributes(PathJoin(NativePathFlavor(), folder, item.name).c_str());
                attributes != INVALID_FILE_ATTRIBUTES)
                item.attributes = attributes;
    count_ = std::make_shared<FolderCount>(NativePathFlavor(), QtPlatformFileSystem(), folder, std::move(items),
                                           std::move(options));
    count_->counted = std::move(counted);
    window()->setProperty("operationBusy", true);
    std::weak_ptr<FolderCount> weak = count_;
    QTimer::singleShot(1000, this, [this, weak] {
        if (const auto job = weak.lock())
        {
            job->waitDue = true;
            ShowCountWait(job);
        }
    });
    RunCount();
}

void QtMainClient::OccupiedSpace(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (modalRename_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr ||
        QtSizeResultsDialog::Template(*spec_.catalog) == nullptr || pluginFs_[panel])
        return;
    CancelPanelsUI();
    bool inTree = false;
    const auto tree = TreeItem(panel, CM_OCCUPIEDSPACE, inTree);
    if (inTree && !tree)
        return;
    if (!inTree)
        StoreOldSelection(panel);
    std::vector<int> rows;
    for (int i = 0; !inTree && i < model.RowCount(); i++)
        if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
            rows.push_back(i);
    std::wstring temporary;
    if (!inTree && rows.empty())
    {
        const int caret = box->Caret();
        if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
            return;
        rows.push_back(caret);
        temporary = model.Row(caret).name;
        box->SetRowSelected(caret, true);
    }
    std::vector<PaneCountItem> items;
    std::vector<std::wstring> folders;
    for (int row : rows)
    {
        const PaneRowValue& r = model.Row(row);
        const bool folder = r.kind != PaneRowKind::File;
        items.push_back({r.name, folder, r.size, r.attributes});
        if (folder)
            folders.push_back(r.name);
    }
    if (tree)
        items.push_back({tree->names.front(), true, 0, tree->attributes});
    const std::wstring source = tree ? tree->parent : livePaths_[panel];
    IFileSystem& fs = QtPlatformFileSystem();
    PaneCountOptions options;
    VolumeCapabilities caps = {};
    if (fs.QueryVolumeCapabilities(source.c_str(), caps).success)
        options.bytesPerCluster = caps.bytesPerCluster;
    options.compressedSize = [](const std::wstring& path, std::uint64_t& compressed) {
        return QtPlatformFileSystem().GetCompressedSize(path.c_str(), &compressed);
    };
    const std::wstring otherPath = livePaths_[1 - panel];
    const auto unselect = [this, panel, temporary] {
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        if (!temporary.empty())
        {
            const QtPaneModel& rows = box->Model();
            for (int i = 0; i < rows.RowCount(); i++)
                if (rows.Row(i).name == temporary)
                {
                    box->SetRowSelected(i, false);
                    break;
                }
        }
    };
    const auto show = [this, otherPath](QtSizeResultsDialog::Results results) {
        std::uint32_t cluster = 2048;
        VolumeCapabilities caps = {};
        if (!otherPath.empty() && QtPlatformFileSystem().QueryVolumeCapabilities(otherPath.c_str(), caps).success &&
            caps.bytesPerCluster != 0)
            cluster = caps.bytesPerCluster;
        QtSizeResultsDialog::Formats formats;
        formats.thousands = freeSpaceFormats_.thousands;
        formats.decimal = freeSpaceFormats_.decimal;
        formats.units = freeSpaceFormats_.sizeUnits;
        formats.pluralBytes = Text(IDS_PLURAL_X_BYTES);
        auto* dialog = new QtSizeResultsDialog(*spec_.catalog, std::move(results), std::move(formats), cluster, QtControls(), window());
        dialog->setObjectName("sizeResultsDialog");
        dialog->Open([dialog](int) { dialog->deleteLater(); });
    };
    if (archive_[panel] && !inTree)
    {
        std::vector<std::wstring> names;
        for (const PaneCountItem& item : items)
            names.push_back(item.name);
        sally::archives::ArchiveSizes sizes = ArchiveSizesOf(panel, names);
        WriteFolderSizes(panel, sizes.folders, sizes.dirs > 1);
        unselect();
        QtSizeResultsDialog::Results results;
        results.size = sizes.size;
        results.files = sizes.files;
        results.dirs = sizes.dirs;
        results.sizes = std::move(sizes.sizes);
        show(std::move(results));
        return;
    }
    CountItems(panel, std::move(items), std::move(options), [this, panel, folders, unselect, show, inTree](const PaneCountSizeWalk* walk) {
        if (walk != nullptr && !inTree)
            WriteCountedSizes(panel, *walk, folders.size() > 1);
        unselect();
        if (walk == nullptr)
            return;
        QtSizeResultsDialog::Results results;
        results.size = walk->Total();
        results.occupied = walk->Occupied();
        results.compressed = walk->Compressed();
        results.files = walk->Files();
        results.dirs = walk->Folders();
        results.sizes = walk->Sizes();
        show(std::move(results));
    }, source);
}

sally::archives::ArchiveSizes QtMainClient::ArchiveSizesOf(int panel, const std::vector<std::wstring>& names) const
{
    const auto& archive = archive_[panel];
    const sally::archives::ArchiveNode* folder = archive && archive->tree ? archive->tree->Find(archive->inner) : nullptr;
    return folder != nullptr ? sally::archives::ArchiveSelectionSizes(*folder, names, archive->tree->CaseSensitive())
                             : sally::archives::ArchiveSizes();
}

void QtMainClient::WriteCountedSizes(int panel, const PaneCountSizeWalk& walk, bool resort)
{
    std::vector<std::pair<std::wstring, std::uint64_t>> sizes;
    for (size_t i = 0; i < walk.Items().size() && i < walk.PerItemTotals().size(); i++)
        if (walk.Items()[i].isFolder)
            sizes.emplace_back(walk.Items()[i].name, walk.PerItemTotals()[i]);
    WriteFolderSizes(panel, sizes, resort);
}

void QtMainClient::WriteFolderSizes(int panel, const std::vector<std::pair<std::wstring, std::uint64_t>>& sizes, bool resort)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    box->SetFolderSizes(sizes);
    if (resort && box->Sort().type == stSize)
        box->SetSort(box->Sort());
}

void QtMainClient::CalculateDirSizes(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (modalRename_ || listers_[panel] == nullptr || livePaths_[panel].empty() || pluginFs_[panel])
        return;
    CancelPanelsUI();
    std::vector<PaneCountItem> items;
    for (int i = 0; i < model.RowCount(); i++)
    {
        const PaneRowValue& r = model.Row(i);
        if (r.kind == PaneRowKind::Dir)
            items.push_back({r.name, true, 0, r.attributes});
    }
    if (items.empty())
        return;
    if (archive_[panel])
    {
        std::vector<std::wstring> names;
        for (const PaneCountItem& item : items)
            names.push_back(item.name);
        WriteFolderSizes(panel, ArchiveSizesOf(panel, names).folders, true);
        return;
    }
    PaneCountOptions options;
    VolumeCapabilities caps = {};
    if (QtPlatformFileSystem().QueryVolumeCapabilities(livePaths_[panel].c_str(), caps).success)
        options.bytesPerCluster = caps.bytesPerCluster;
    CountItems(panel, std::move(items), std::move(options), [this, panel](const PaneCountSizeWalk* walk) {
        if (walk != nullptr)
            WriteCountedSizes(panel, *walk, true);
    });
}

void QtMainClient::ShowCountWait(const std::shared_ptr<FolderCount>& job)
{
    if (!job->waitDue || job->asking)
        return;
    if (!job->wait)
    {
        const QtControlColors& c = QtControls().Colors();
        const SalRgb face = dark_ ? DialogDarkBackground : c.systemFace;
        const SalRgb ink = dark_ ? DialogDarkText : c.windowText;
        job->wait = new QtWaitWindow(Text(IDS_ANALYSINGDIRTREEESC), envFont_, QColor(face.R, face.G, face.B),
                                     QColor(ink.R, ink.G, ink.B), this, [this] { AskCancelCount(); });
    }
    job->wait->show();
}

void QtMainClient::RunCount()
{
    const auto job = count_;
    if (!job)
        return;
    if (job->thread.joinable())
        job->thread.join();
    std::weak_ptr<FolderCount> weak = job;
    FolderCount* const counting = job.get();
    const std::uint32_t failed = StartWorker(job->thread, [this, counting, weak]() {
        const PaneCountSizeWalk::State state = counting->walk.Run([counting]() {
            while (counting->hold.load() && !counting->cancel.load())
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return counting->cancel.load();
        });
        QMetaObject::invokeMethod(this, [this, weak, state]() { CountStep(weak.lock(), state); }, Qt::QueuedConnection);
    });
    if (failed != 0)
    {
        CountStep(job, PaneCountSizeWalk::State::Cancelled);
        ShowOperationNotStarted(failed);
    }
}

void QtMainClient::CountStep(std::shared_ptr<FolderCount> job, PaneCountSizeWalk::State state)
{
    if (!job || job != count_)
        return;
    if (job->thread.joinable())
        job->thread.join();
    if (state == PaneCountSizeWalk::State::Ask)
    {
        job->asking = true;
        window()->setProperty("operationBusy", false);
        if (job->wait)
            job->wait->hide();
        std::weak_ptr<FolderCount> weak = job;
        if (job->walk.AskingCompressed())
        {
            QtMessageBox::Start(Text(IDS_ERRORTITLE), job->walk.FailedFolder() + L": " + QtPlatformErrorText(job->walk.FailedError()),
                                QtSystemIcon::Question, QtControls(), window(),
                                [this, weak](int answer) {
                                    const auto j = weak.lock();
                                    if (!j || j != count_)
                                        return;
                                    j->asking = false;
                                    window()->setProperty("operationBusy", true);
                                    j->walk.AnswerCompressed(answer == 6);
                                    ShowCountWait(j);
                                    RunCount();
                                },
                                QtMessageBoxButtons::YesNo);
            return;
        }
        const std::wstring text =
            FormatPathError(Text(IDS_CANNOTREADDIR), job->walk.FailedFolder(), QtPlatformErrorText(job->walk.FailedError()));
        AskSkipSkipAllCancel(Text(IDS_ERRORTITLE), text, [this, weak](PaneCountAnswer answer) {
            const auto j = weak.lock();
            if (!j || j != count_)
                return;
            j->asking = false;
            j->walk.Answer(answer);
            if (answer == PaneCountAnswer::Cancel)
            {
                CountStep(j, PaneCountSizeWalk::State::Cancelled);
                return;
            }
            window()->setProperty("operationBusy", true);
            ShowCountWait(j);
            RunCount();
        });
        return;
    }
    const auto counted = job->counted;
    count_.reset();
    window()->setProperty("operationBusy", false);
    if (counted)
        counted(state == PaneCountSizeWalk::State::Done ? &job->walk : nullptr);
}

void QtMainClient::AskCancelCount()
{
    const auto job = count_;
    if (!job || job->asking)
        return;
    job->asking = true;
    job->hold = true;
    window()->setProperty("operationBusy", false);
    if (job->wait)
        job->wait->hide();
    std::weak_ptr<FolderCount> weak = job;
    QtMessageBox::Start(Text(IDS_QUESTION), Text(IDS_CANCELOPERATION), QtSystemIcon::Question, QtControls(), window(),
                        [this, weak](int answer) {
                            const auto j = weak.lock();
                            if (!j)
                                return;
                            j->asking = false;
                            window()->setProperty("operationBusy", true);
                            if (answer == 6)
                                j->cancel = true;
                            else
                                ShowCountWait(j);
                            j->hold = false;
                        },
                        QtMessageBoxButtons::YesNo);
}

void QtMainClient::SelectUnselect(bool select)
{
    CancelPanelsUI();
    if (spec_.catalog == nullptr || QtSelectMaskDialog::Template(*spec_.catalog, select) == nullptr)
        return;
    QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
    const CLanguageCatalog& catalog = *spec_.catalog;
    const QtControlPainter& painter = QtControls();
    QtSelectMaskContext context;
    context.history = &selectHistory_;
    const MaskFolds folds = QtPlatformMaskFolds();
    context.equalNoCase = [folds](const std::wstring& a, const std::wstring& b) {
        return folds.compareNoCase(a.c_str(), b.c_str()) == 0;
    };
    const QtControlPainter* painterPtr = &painter;
    const CLanguageCatalog* catalogPtr = &catalog;
    context.showError = [this, painterPtr](const std::wstring& title, const std::wstring& text) {
        QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, *painterPtr, window());
    };
    context.showHint = [this](const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(this, at, text);
    };
    auto* dialog = new QtSelectMaskDialog(catalog, select, selectionMask_, std::move(context), painter, box);
    dialog->setObjectName(QStringLiteral("selectMask"));
    dialog->Open([this, dialog, box, select, folds, catalogPtr, painterPtr](int result) {
        dialog->deleteLater();
        if (result != 1)
            return;
        MaskGroup mask;
        int errorPos = 0;
        if (!mask.Prepare(selectionMask_, false, errorPos))
            return;
        if (!box->SelectByMask(select, mask, folds))
        {
            auto text = [catalogPtr](std::uint32_t id) {
                const std::wstring* s = catalogPtr->FindStringPointer(id);
                return s != nullptr ? *s : std::wstring();
            };
            QtMessageBox::Start(text(IDS_INFOTITLE), text(IDS_NOMATCHESFOUND), QtSystemIcon::Asterisk, *painterPtr, window());
        }
    });
}

bool QtMainClient::PanelCanTakeFocus(bool leftPanel) const
{
    return PanelCanBeFocused((leftPanel ? split_.leftWidth : split_.rightWidth) - 2);
}

std::wstring QtMainClient::PanelPath(bool leftPanel) const
{
    const std::wstring& live = livePaths_[leftPanel ? 0 : 1];
    if (!live.empty())
        return live;
    return spec_.directoryLine.textAssigned ? spec_.directoryLine.text : std::wstring();
}

void QtMainClient::ChangePanel(bool force)
{
    CancelPanelsUI();
    const bool left = LeftActive();
    const PaneChangeDecision decision =
        PaneChangeIntent(force, PanelCanTakeFocus(!left), IsSplitPanelZoomed(splitPosition_, true),
                         IsSplitPanelZoomed(splitPosition_, false), editMode_);
    if (decision.splitPosition >= 0)
    {
        splitPosition_ = decision.splitPosition;
        LayoutWindows();
    }
    if (!decision.change)
        return;
    panes_ = panes_.Activated(left ? panes_.Last() : panes_.First());
    Activated();
}

void QtMainClient::ReplayPanelChanges()
{
    if (queuedPanelChanges_ == 0)
        return;
    if (SwitchingTabs() || QApplication::activeModalWidget())
    {
        QTimer::singleShot(10, this, [this] { ReplayPanelChanges(); });
        return;
    }
    const int changes = std::exchange(queuedPanelChanges_, 0);
    if (count_ || build_ || editMode_)
        return;
    for (int i = 0; i < changes; ++i)
        ChangePanel();
}

void QtMainClient::FocusPanel(bool leftPanel)
{
    CancelPanelsUI();
    LeaveEditMode();
    if (PaneFocusGoesToOther(window()->isMinimized(), PanelCanTakeFocus(leftPanel)))
        leftPanel = !leftPanel;
    if (leftPanel == LeftActive())
        return;
    panes_ = panes_.Activated(leftPanel ? panes_.First() : panes_.Last());
    Activated();
}

void QtMainClient::Activated()
{
    if (!editMode_ && !QApplication::activeModalWidget())
    {
        auto* current = (LeftActive() ? left_ : right_)->TreePane();
        auto* other = (LeftActive() ? right_ : left_)->TreePane();
        auto* error = (LeftActive() ? left_ : right_)->SyncErrorPane();
        if (error && !error->isHidden())
            error->FocusAction();
        else if (current && !current->isHidden())
            current->setFocus(Qt::OtherFocusReason);
        else if ((other && other->hasFocus()) || (LeftActive() ? right_ : left_)->isAncestorOf(QApplication::focusWidget()))
            window()->setFocus(Qt::OtherFocusReason);
    }
    UpdateDirectoryLines();
    if (commandLine_ != nullptr)
        SyncCommandLine();
    if (panelsChanged_)
        panelsChanged_();
    if (historyChanged_)
        historyChanged_();    if (panelActivated_)
        panelActivated_(LeftActive());
}

void QtMainClient::PluginForgetPath(int panel)
{
    PathHistoryEntry shown;
    shown.path = livePaths_[panel];
    history_[panel].RemoveCurrent(shown, [](const PathHistoryEntry& a, const PathHistoryEntry& b) {
        return QtPlatformPathsEqual(a.path, b.path);
    });
    if (historyChanged_)
        historyChanged_();
}

void QtMainClient::SkipOneActivateRefresh()
{
    skipActivateRefresh_ = true;
    QTimer::singleShot(500, this, [this] { skipActivateRefresh_ = false; });
}

void QtMainClient::RememberWhereLeft(int panel)
{
    PathHistoryEntry* current = history_[panel].Current();
    if (current == nullptr || !QtPlatformPathsEqual(current->path, livePaths_[panel]))
        return;
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    const int caret = box->Caret();
    if (caret < 0 || caret >= model.RowCount())
        return;
    current->top = box->TopIndex();
    current->focusName = model.Row(caret).name;
}

void QtMainClient::HistoryGo(int panel, bool forward, int index)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr || pending_[panel].active || failureBox_[panel])
        return;
    CancelPanelsUI();
    history_[panel].Execute(index, forward, [this, panel](PathHistoryEntry& entry) {
        PathChange change;
        change.focusName = entry.focusName;
        change.top = entry.top;
        change.fromHistory = true;
        change.silentCut = true;
        topIndexMemory_[panel]->Clear();
        ChangePath(panel, entry.path, change);
        return true;
    });
    if (historyChanged_)
        historyChanged_();
}

std::vector<std::wstring> QtMainClient::HistoryList(int panel, bool forward) const
{
    std::vector<std::wstring> paths;
    for (int i : history_[panel].BackForwardList(forward))
        paths.push_back(history_[panel].At(i).path);
    return paths;
}

void QtMainClient::PanelsBehaviour()
{
    for (QtPanel* panel : {left_, right_})
    {
        panel->ItemsBox()->SetPrimaryContextMenu(configPanels_.primaryContextMenu);
        panel->ItemsBox()->SetDragDelay(configPanels_.useDragDropMinTime, configPanels_.dragDropMinTime);
        panel->ItemsBox()->SetIncludeDirs(configPanels_.includeDirs);
        panel->ItemsBox()->SetNameFormat(configPanels_.fileNameFormat);
        panel->ItemsBox()->SetRedirectAvailable([this] { return !spec_.runPolicies.noRun && (!commandLine_ || commandLine_->isEnabled()); });
        if (configPanels_.quickSearchEnterAlt)
            panel->ItemsBox()->SetRedirectTyping([this](const std::wstring& typed) {
                EditLine();
                if (commandLine_ != nullptr)
                    commandLine_->Insert(typed);
            });
        else
            panel->ItemsBox()->SetRedirectTyping({});
    }
}

void QtMainClient::PanelsSortOptions(PaneSortOptions& sort) const
{
    sort.collation.UsesLocale = configPanels_.sortUsesLocale ? TRUE : FALSE;
    sort.collation.DetectNumbers = configPanels_.sortDetectNumbers ? TRUE : FALSE;
    sort.newerOnTop = configPanels_.sortNewerOnTop;
    sort.dirsByName = configPanels_.sortDirsByName;
}

void QtMainClient::ApplyConfigGeneral(const ConfigGeneralValues& general)
{
    configGeneral_ = general;
    spec_.commandLine.closeShell = general.closeShell;
    minBeepWhenDone_ = general.minBeepWhenDone;
    spec_.quickRenameSelectAll = general.quickRenameSelectAll;
    left_->ItemsBox()->SetQuickRenameSelectAll(general.quickRenameSelectAll);
    right_->ItemsBox()->SetQuickRenameSelectAll(general.quickRenameSelectAll);
}

void QtMainClient::ApplyConfigHistory(const ConfigHistoryValues& history)
{
    configHistory_ = history;
    spec_.commandLine.enableHistory = history.enableCmdLineHistory;
    if (commandLine_ != nullptr)
        commandLine_->SetHistory(history.enableCmdLineHistory ? commandHistory_ : std::vector<std::wstring>());
}

ConfigConfirmationsValues QtMainClient::ConfigConfirmations() const
{
    ConfigConfirmationsValues v = configConfirmations_;
    v.fileDirDel = confirmFileDirDel_;
    v.fileOver = confirmFileOver_;
    v.shFileDel = confirmSHFileDel_;
    v.shFileOver = confirmSHFileOver_;
    v.createPath = confirmCreatePath_;
    v.createDir = confirmCreateDir_;
    if (findKept_ != nullptr)
    {
        v.closeFind = findKept_->confirmCloseFind;
        v.stopFind = findKept_->confirmStopFind;
    }
    return v;
}

void QtMainClient::ApplyConfigConfirmations(const ConfigConfirmationsValues& confirmations)
{
    configConfirmations_ = confirmations;
    confirmFileDirDel_ = confirmations.fileDirDel;
    confirmFileOver_ = confirmations.fileOver;
    confirmSHFileDel_ = confirmations.shFileDel;
    confirmSHFileOver_ = confirmations.shFileOver;
    confirmCreatePath_ = confirmations.createPath;
    confirmCreateDir_ = confirmations.createDir;
    if (findKept_ != nullptr)
    {
        findKept_->confirmCloseFind = confirmations.closeFind;
        findKept_->confirmStopFind = confirmations.stopFind;
    }
}

void QtMainClient::ApplyConfigRecycle(const ConfigRecycleValues& recycle)
{
    configRecycle_ = recycle;
    useRecycleBin_ = recycle.useRecycleBin;
    auto masks = std::make_shared<MaskGroup>();
    int errorPos = 0;
    if (!masks->Prepare(recycle.masks, false, errorPos))
        masks = std::make_shared<MaskGroup>();
    recycleMasks_ = masks;
}

bool QtMainClient::VolumeGone(int panel) const
{
    if (listedVolume_[panel] == 0 || livePaths_[panel].empty())
        return false;
    std::optional<std::wstring> at = livePaths_[panel];
    while (at)
    {
        std::uint64_t volume = 0;
        if (QtPlatformVolumeId(*at, volume))
            return volume != listedVolume_[panel];
        at = PathParent(NativePathFlavor(), *at);
    }
    return true;
}

void QtMainClient::ChangeToRescuePath(int panel)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    const std::wstring rescue = RescuePath();
    listedVolume_[panel] = 0;
    const bool valid = flavor == PathFlavor::Windows
                           ? rescue.size() >= 2 && ((rescue[0] == L'\\' && rescue[1] == L'\\') || rescue[1] == L':')
                           : !rescue.empty() && rescue[0] == L'/';
    topIndexMemory_[panel]->Clear();
    if (valid)
    {
        PathChange quiet;
        quiet.silentCut = true;
        ChangePath(panel, rescue, quiet);
        return;
    }
    ShowError(IDS_ERRORCHANGINGDIR, Text(IDS_INVALIDESCAPEPATH), [this, panel] {
        const std::wstring root = QtPlatformFixedDriveRoot();
        PathChange quiet;
        quiet.silentCut = true;
        ChangePath(panel, root, quiet);
        if (openConfiguration_)
            openConfiguration_(6);
    });
}

std::wstring QtMainClient::RescuePath() const
{
    std::wstring documents;
    if (!QtPlatformDocuments(documents))
        documents.clear();
    return ConfigDrivesRescuePath(configDrives_, documents);
}

void QtMainClient::ClearHistory(std::function<void()> done)
{
    const std::wstring rescue = RescuePath();
    bool reported = false;
    if (!rescue.empty())
    {
        FileInfo info;
        if (!QtPlatformFileSystem().GetFileInfo(rescue.c_str(), info).success)
        {
            CancelPanelsUI();
            ShowError(IDS_ERRORCHANGINGDIR, FormatPathError(Text(IDS_PATHERRORFORMAT), rescue, Text(IDS_PATHNOTFOUND)), done);
            reported = true;
            std::wstring parent = rescue;
            while (true)
            {
                const std::size_t cut = parent.find_last_of(L"/\\");
                if (cut == std::wstring::npos || cut == 0)
                {
                    parent = cut == 0 ? parent.substr(0, 1) : std::wstring();
                    break;
                }
                parent.resize(cut);
                if (parent.size() == 2 && parent[1] == L':')
                    parent.push_back(L'\\');
                if (QtPlatformFileSystem().GetFileInfo(parent.c_str(), info).success)
                    break;
            }
            for (int panel = 0; panel < 2; panel++)
                if (listers_[panel] != nullptr && !parent.empty())
                    GoToHotPath(panel, parent);
        }
        else
        {
            for (int panel = 0; panel < 2; panel++)
                if (listers_[panel] != nullptr)
                    GoToHotPath(panel, rescue);
        }
    }
    fileHistory_.Clear();
    workDirectories_.Clear();
    selectHistory_.clear();
    copyHistory_.clear();
    createDirHistory_.clear();
    editNewHistory_.clear();
    quickRenameHistory_.clear();
    changeDirHistory_.clear();
    filterHistory_.clear();
    commandHistory_.clear();
    if (commandLine_ != nullptr)
        commandLine_->SetHistory({});
    if (findKept_ != nullptr)
    {
        findKept_->namedHistory.clear();
        findKept_->lookInHistory.clear();
        findKept_->grepHistory.clear();
    }
    if (QtPluginHost* plugins = PluginHost())
        plugins->ClearHistory();
    storedSelection_.Clear();
    for (int panel = 0; panel < 2; panel++)
    {
        history_[panel].Clear();
        tabHistories_[panel].clear();
        oldSelection_[panel].Clear();
        if (topIndexMemory_[panel] != nullptr)
            topIndexMemory_[panel]->Clear();
    }
    volumeFolders_.Clear();
    UpdateWorkingDirectoryArrows();
    if (historyChanged_)
        historyChanged_();
    if (!reported && done)
        done();
}

void QtMainClient::ApplySingleClick(bool on)
{
    left_->ItemsBox()->SetSingleClick(on);
    right_->ItemsBox()->SetSingleClick(on);
}

std::wstring QtMainClient::ShownName(const std::wstring& name, bool isDir) const
{
    return AlterFileNameW(name.c_str(), configPanels_.fileNameFormat, 0, isDir);
}

void QtMainClient::ApplyInfoLineContent(const std::wstring& content)
{
    left_->ItemsBox()->SetInfoLineContent(content);
    right_->ItemsBox()->SetInfoLineContent(content);
}

void QtMainClient::ApplyConfigPanels(const ConfigPanelsValues& panels)
{
    configPanels_ = panels;
    PanelsBehaviour();
    for (int panel = 0; panel < 2; panel++)
    {
        PaneSortOptions sort = (panel == 0 ? left_ : right_)->ItemsBox()->Sort();
        PanelsSortOptions(sort);
        SetPanelSort(panel, sort);
        if (listers_[panel] != nullptr)
        {
            PaneFilterOptions filter = listers_[panel]->Options().filter;
            filter.hideHiddenAndSystem = panels.hideHiddenSystem;
            listers_[panel]->SetFilterOptions(filter);
        }
        RefreshPanel(panel);
    }
}

bool QtMainClient::SwapPanels()
{
    if (TreeDragProtected())
        return false;
    const bool activeLeftAfter = PaneSwapActiveLeft(LeftActive(), splitPosition_);
    for (int panel = 0; panel < 2; panel++)
        if (listers_[panel] == nullptr || livePaths_[panel].empty() || pending_[panel].active || failureBox_[panel])
            return false;
    CancelPanelsUI();
    CaptureTab(0);
    CaptureTab(1);
    left_->HideTreePane();
    right_->HideTreePane();
    deferredTreeFollow_[0] = deferredTreeFollow_[1] = {};
    struct Side
    {
        std::wstring path;
        PathChange change;
        int view = 0;
        PaneSortOptions sort;
        PanelLines lines;
    } sides[2];
    for (int panel = 0; panel < 2; panel++)
    {
        QtPanel* owner = panel == 0 ? left_ : right_;
        QtPanelItemsBox* box = owner->ItemsBox();
        Side& side = sides[panel];
        side.path = livePaths_[panel];
        const QtPaneModel& model = box->Model();
        if (box->Caret() >= 0 && box->Caret() < model.RowCount())
            side.change.focusName = model.Row(box->Caret()).name;
        side.change.top = box->TopIndex();
        side.change.fromHistory = true;
        side.change.swapped = true;
        side.change.selection = box->SelectedNames();
        side.view = box->ViewTemplate();
        side.sort = box->Sort();
        side.lines = owner->Lines();
    }
    std::swap(filters_[0], filters_[1]);
    std::swap(hiddenNames_[0], hiddenNames_[1]);
    std::swap(oldSelection_[0], oldSelection_[1]);
    std::swap(history_[0], history_[1]);
    std::swap(left_->TabStrip()->tabs, right_->TabStrip()->tabs);
    std::swap(linkContainers_[0], linkContainers_[1]);
    std::swap(activationDemand_[0], activationDemand_[1]);
    std::swap(tabHistories_[0], tabHistories_[1]);
    std::swap(topIndexMemory_[0], topIndexMemory_[1]);
    for (int panel = 0; panel < 2; panel++)
    {
        const Side& from = sides[1 - panel];
        QtPanel* owner = panel == 0 ? left_ : right_;
        owner->SetLines(from.lines);
        owner->ItemsBox()->SetViewTemplate(from.view);
        SetPanelSort(panel, from.sort);
        PaneFilterOptions filter = listers_[panel]->Options().filter;
        filter.mask = PaneFilterMask(filters_[panel]);
        listers_[panel]->SetFilterOptions(filter);
        listers_[panel]->SetFilesOnly(!owner->TabStrip()->tabs.ActiveTab().ShowFolders);
        ApplyHiddenNames(panel);
        ChangePath(panel, from.path, from.change);
        PresentTree(panel);
        RefreshLinkedAvailability(panel);
    }
    FocusPanel(activeLeftAfter);
    if (auto* error = (activeLeftAfter ? left_ : right_)->SyncErrorPane(); error && !error->isHidden() && window()->isActiveWindow())
        error->FocusAction();
    LayoutWindows();
    if (historyChanged_)
        historyChanged_();
    return true;
}

void QtMainClient::ChangePathToOtherPanelPath(int panel)
{
    if (listers_[panel] == nullptr || livePaths_[1 - panel].empty())
        return;
    topIndexMemory_[panel]->Clear();
    ChangePath(panel, livePaths_[1 - panel], PathChange());
}

bool QtMainClient::eventFilter(QObject* watched, QEvent* event)
{
    const bool switching = SwitchingTabs();
    if (count_ || build_ || ConnectingShare() || switching)
    {
        auto* widget = qobject_cast<QWidget*>(watched);
        if (!widget && event->type() == QEvent::Shortcut)
            widget = qobject_cast<QWidget*>(watched->parent());
        switch (event->type())
        {
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::ShortcutOverride:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel:
        case QEvent::Drop:
        case QEvent::Shortcut:
            if (widget != nullptr && widget->window() == window())
            {
                auto& read = pending_[ActivePanel()];
                if (switching && !count_ && !build_ && !ConnectingShare() && !editMode_ && read.active && read.change.finishTab &&
                    event->type() == QEvent::KeyPress)
                    if (const auto command = TabKeyCommand(*static_cast<QKeyEvent*>(event)))
                        read.change.queuedTabCommand = command;
                if (switching && !count_ && !build_ && !ConnectingShare() && !editMode_ && event->type() == QEvent::KeyPress)
                {
                    const auto* key = static_cast<QKeyEvent*>(event);
                    if ((key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) &&
                        !(key->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) && queuedPanelChanges_++ == 0)
                        QTimer::singleShot(0, this, [this] { ReplayPanelChanges(); });
                }
                if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
                {
                    if (count_)
                        AskCancelCount();
                    else if (build_)
                        AskCancelBuild();
#if !defined(_WIN32)
                    else if (share_)
                        CancelShare();
#endif
                    else
                        for (int panel = 0; panel < 2; ++panel)
                            if (TabBusy(panel) && reading_[panel].active && !reading_[panel].asking)
                                AskStopReading(panel);
                }
                return true;
            }
            break;
        default:
            break;
        }
    }
    if (event->type() == QEvent::MouseButtonPress)
    {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        auto* widget = qobject_cast<QWidget*>(watched);
        if ((mouse->button() == Qt::BackButton || mouse->button() == Qt::ForwardButton) && widget != nullptr &&
            widget->window() == window())
        {
            const bool forward = mouse->button() == Qt::ForwardButton;
            const int active = LeftActive() ? 0 : 1;
            if (!pending_[active].active && !failureBox_[active])
                HistoryGo(active, forward, forward ? 1 : 2);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void QtMainClient::PanelText(const std::wstring& text)
{
    const int active = LeftActive() ? 0 : 1;
    if (pending_[active].active || failureBox_[active])
        return;
    auto* panel = active == 0 ? left_ : right_;
    if (LinkedListingUnavailable(active))
        return;
    if (TreeActive())
    {
        if (auto* tree = panel->TreePane())
            tree->InputText(QString::fromStdWString(text));
        return;
    }
    QtPanelItemsBox* box = panel->ItemsBox();
    for (size_t i = 0; i < text.size(); i++)
    {
        const bool pair = i + 1 < text.size() && text[i] >= 0xD800 && text[i] <= 0xDBFF && text[i + 1] >= 0xDC00 &&
                          text[i + 1] <= 0xDFFF;
        const std::wstring typed = text.substr(i, pair ? 2 : 1);
        if (!box->RedirectTyped(typed, false, false))
            box->QuickSearchTyped(typed);
        if (pair)
            i++;
    }
}

void QtMainClient::CancelPanelsUI()
{
    for (QtPanel* panel : {left_, right_})
        if (panel != nullptr)
        {
            panel->ItemsBox()->EndQuickSearch();
            panel->ItemsBox()->CancelQuickRename();
        }
}

namespace
{
sally::usermenu::PanelState UserMenuPanel(const QtPanelItemsBox& box, bool disk, const std::wstring& path)
{
    sally::usermenu::PanelState state;
    state.disk = disk;
    state.path = path;
    const QtPaneModel& model = box.Model();
    for (int i = 0; i < model.RowCount(); i++)
    {
        const PaneRowValue& row = model.Row(i);
        state.rows.push_back({row.name, row.kind != PaneRowKind::File, box.Selected(i)});
    }
    state.caret = box.Caret();
    state.upDir = model.RowCount() > 0 && model.Row(0).kind == PaneRowKind::UpDir;
    return state;
}

std::wstring FormatValues(const std::wstring& format, const std::vector<std::wstring>& values)
{
    std::wstring out;
    size_t next = 0;
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'%' && i + 1 < format.size() && format[i + 1] == L'%')
        {
            out += L'%';
            i++;
        }
        else if (format[i] == L'%' && i + 1 < format.size() && format[i + 1] == L's')
        {
            out += next < values.size() ? values[next] : std::wstring();
            next++;
            i++;
        }
        else
            out += format[i];
    }
    return out;
}

struct UserMenuQuestions
{
    int panel = 0;
    UserMenuItemValue item;
    sally::usermenu::Files files;
    sally::usermenu::AdvancedData advanced;
    sally::usermenu::Validation validation;
    std::vector<sally::unicode::WideVarError> missing;
};
}

void QtMainClient::ShowUserMenuProblem(const sally::usermenu::Problem& problem, bool throughShell)
{
    using namespace sally::usermenu;
    const ProblemMessage message = MessageOf(problem);
    if (!message.shown)
        return;
    std::wstring text;
    if (problem.kind == ProblemKind::Start)
        text = throughShell ? QtPlatformErrorText(problem.startError)
                            : FormatValues(Text(message.textId), {problem.command, QtPlatformErrorText(problem.startError)});
    else
        text = FormatValues(Text(message.textId), {message.argument});
    ShowError(message.titleId, text);
}

Sally::UserMenuConditions::Context QtMainClient::UserMenuContext() const
{
    using namespace Sally::UserMenuConditions;
    Context context;
    const int panel = ActivePanel();
    if (archive_[panel] || pluginFs_[panel])
    {
        context.Panel = archive_[panel] ? PanelKind::Archive : PanelKind::PluginFS;
        return context;
    }
    if (listers_[panel] == nullptr)
        return context;
    context.Panel = PanelKind::Disk;
    context.Path = livePaths_[panel];
    if (TreeActive())
    {
        const std::wstring path = TreeFolderPath();
        context.Focus = FocusKind::Folder;
        context.FocusName = PathLeaf(NativePathFlavor(), path);
        if (context.FocusName.empty())
            context.FocusName = path;
        context.Path = path;
        return context;
    }
    if (LinkedListingUnavailable(panel))
        return context;
    const QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const int caret = box->Caret();
    if (caret >= 0 && caret < box->Model().RowCount())
    {
        const auto& row = box->Model().Row(caret);
        context.FocusName = row.name;
        context.Focus = row.kind == PaneRowKind::UpDir ? FocusKind::Parent : row.kind == PaneRowKind::Dir ? FocusKind::Folder : FocusKind::File;
    }
    return context;
}

void QtMainClient::RunUserMenuItem(int index, const std::vector<commands::UserMenuFile>& results)
{
    using namespace sally::usermenu;
    const int panel = ActivePanel();
    if (index < 0 || index >= static_cast<int>(userMenu_.size()) || modalRename_ ||
        (results.empty() && (!listers_[panel] || archive_[panel] || pluginFs_[panel])) ||
        userMenu_[static_cast<size_t>(index)].type != UserMenuItemType::Item)
        return;
    auto questions = std::make_shared<UserMenuQuestions>();
    questions->item = userMenu_[static_cast<size_t>(index)];
    if (results.empty())
    {
        CancelPanelsUI();
        workDirectories_.Worked(panel);
        StoreOldSelection(panel);
        questions->panel = panel;
        const auto active = UserMenuPanel(*(panel == 0 ? left_ : right_)->ItemsBox(), true, livePaths_[panel]);
        const auto other = UserMenuPanel(*(panel == 0 ? right_ : left_)->ItemsBox(),
                                         listers_[1 - panel] != nullptr && !archive_[1 - panel] && !pluginFs_[1 - panel], livePaths_[1 - panel]);
        questions->advanced = BuildAdvancedData(active, other, panel == 0, NativePathFlavor(),
                                                [](const std::wstring& a, const std::wstring& b)
                                                { return QtPlatformPathsEqual(a, b); });
        questions->files = PanelFiles(active);
    }
    else
    {
        questions->panel = -1;
        questions->advanced = FindSelectionData(results, PathSeparator(NativePathFlavor()));
        questions->files.path = results.front().Path;
        for (const auto& result : results)
        {
            questions->files.paths.push_back(result.Path);
            questions->files.names.push_back(result.Name);
        }
    }
    const Problem problem = CheckItem(questions->item, questions->advanced, questions->validation);
    if (problem.kind != ProblemKind::None)
    {
        ShowUserMenuProblem(problem, questions->item.throughShell);
        return;
    }
    QPointer<QtMainClient> self(this);
    auto proceed = [self, questions]()
    {
        if (self == nullptr)
            return;
        questions->missing =
            FirstRunMissingEnvironment(questions->item, questions->files, questions->advanced, QtPlatformUserMenuEnvironment());
        auto step = std::make_shared<std::function<void(size_t)>>();
        std::weak_ptr<std::function<void(size_t)>> weak = step;
        *step = [self, questions, weak](size_t at) {
            if (self == nullptr)
                return;
            if (at >= questions->missing.size())
            {
                self->WalkUserMenuItem(questions->panel, questions->item, questions->files, questions->advanced,
                                       questions->validation);
                return;
            }
            const sally::unicode::WideVarError& missing = questions->missing[at];
            const auto next = weak.lock();
            QtMessageBox::Start(self->Text(IDS_ERRORTITLE), FormatValues(self->Text(ErrorTextId(missing.Kind)), {missing.Argument}),
                                QtSystemIcon::Exclamation, QtControls(), self->window(),
                                [next, at](int result) {
                                    if (result == 1   && next != nullptr && *next)
                                        (*next)(at + 1);
                                },
                                QtMessageBoxButtons::OkCancel);
        };
        (*step)(0);
    };
    if (questions->validation.usedCompareType == 0)
    {
        proceed();
        return;
    }
    auto names = [self, questions, proceed]() {
        if (self == nullptr)
            return;
        const CompareStep step = ResolveCompare(questions->validation, questions->advanced, self->configConfirmations_.showNamesToCompare);
        if (!step.dialog)
        {
            proceed();
            return;
        }
        self->CompareArgs(step.comparingFiles, questions->advanced.compareName1, questions->advanced.compareName2,
                          [self, questions, proceed](const std::wstring& name1, const std::wstring& name2) {
                              questions->advanced.compareName1 = name1;
                              questions->advanced.compareName2 = name2;
                              proceed();
                          });
    };
    if (!CompareAsksFilesOrDirectories(questions->validation, questions->advanced))
    {
        names();
        return;
    }
    QtSallyMessageBoxSpec ask;
    ask.title = Text(IDS_QUESTION);
    ask.text = Text(IDS_COMPAREFILESORDIRS);
    ask.type = SallyBoxYesNo;
    ask.icon = QtSystemIcon::Question;
    ask.aliases = std::to_wstring(SallyBoxIdYes) + L"\t" + Text(IDS_MSGBOXBTN_FILES) + L"\t" + std::to_wstring(SallyBoxIdNo) +
                  L"\t" + Text(IDS_MSGBOXBTN_DIRS);
    QtSallyMessageBox::Start(*spec_.catalog, ask, QtControls(), window(), [questions, names](int answer, bool) {
        if (answer != SallyBoxIdYes && answer != SallyBoxIdNo)
            return;
        questions->advanced.compareNamesAreDirs = answer == SallyBoxIdNo;
        names();
    });
}

void QtMainClient::CompareArgs(bool comparingFiles, const std::wstring& name1, const std::wstring& name2,
                               std::function<void(const std::wstring&, const std::wstring&)> ok)
{
    if (spec_.catalog == nullptr || QtCompareArgsDialog::Template(*spec_.catalog) == nullptr)
        return;
    QtPanelItemsBox* box = (ActivePanel() == 0 ? left_ : right_)->ItemsBox();
    auto owner = std::make_shared<QPointer<QWidget>>();
    QtCompareArgsDialogContext context;
    context.showHint = [this](const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(this, at, text);
    };
    context.showError = [owner](const std::wstring& title, const std::wstring& text) {
        if (*owner != nullptr)
            QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), *owner);
    };
    context.browse = [this, owner](bool files, const std::wstring& start, std::function<void(const std::wstring&)> chosen) {
        if (*owner == nullptr)
            return;
        if (files)
            PickFile(*owner, start, std::move(chosen));
        else
            PickFolder(*owner, start, std::move(chosen), IDS_BROWSEUMCDIRTITLE, IDS_BROWSEUMCDIRTEXT);
    };
    auto* dialog = new QtCompareArgsDialog(*spec_.catalog, comparingFiles, name1, name2,
                                           configConfirmations_.showNamesToCompare, std::move(context), QtControls(), box);
    dialog->setObjectName(QStringLiteral("compareArgs"));
    *owner = dialog;
    dialog->Open([this, dialog, ok = std::move(ok)](int result) {
        dialog->deleteLater();
        if (result != 1)
            return;
        configConfirmations_.showNamesToCompare = dialog->ShowNames();
        ok(dialog->Name1(), dialog->Name2());
    });
}

void QtMainClient::WalkUserMenuItem(int panel, const UserMenuItemValue& item, const sally::usermenu::Files& files,
                                    const sally::usermenu::AdvancedData& advanced, const sally::usermenu::Validation& validation)
{
    using namespace sally::usermenu;
    if (panel >= 0 && (listers_[panel] == nullptr || livePaths_[panel] != files.path))
        return;
    const Environment environment = QtPlatformUserMenuEnvironment();
    const std::uintptr_t owner = static_cast<std::uintptr_t>(window()->winId());
    const QString before = QDir::currentPath();
    QDir::setCurrent(QString::fromStdWString(files.path));
    const sally::usermenu::StartRun start = [&](const Run& run, std::uint32_t& error) {
        return item.throughShell ? QtPlatformUserMenuScriptLine(run, error)
                                 : QtPlatformUserMenuRun(owner, run.command, run.arguments, run.initDir, error);
    };
    const Outcome outcome = WalkItems(item, files, advanced, validation, environment,
                                      [](const sally::unicode::WideVarError&) { return true; }, start);
    QDir::setCurrent(before);
    if (panel >= 0 && outcome.clearSelection)
    {
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Selected(i))
                box->SetRowSelected(i, false);
    }
    if (outcome.problem.kind != ProblemKind::None)
    {
        ShowUserMenuProblem(outcome.problem, item.throughShell);
        return;
    }
    if (!item.throughShell || outcome.runs.empty())
        return;
    std::wstring script;
    DWORD error = 0;
    if (!QtPlatformCommandShells().RunScript(outcome.runs, item.useWindow, item.useWindow && !item.closeShell,
                                             Text(IDS_COMMANDSHELL), script, error))
        ShowError(IDS_ERRORTITLE, FormatValues(Text(IDS_EXECERROR), {script, QtPlatformErrorText(error)}));
}

std::wstring QtMainClient::ShellPanelPath(int panel) const
{
    if (archive_[panel])
        if (const std::optional<std::wstring> folder = PathParent(NativePathFlavor(), archive_[panel]->file))
            return *folder;
    if (TreeShown(panel))
        return (panel ? right_ : left_)->TreePane()->CursorPath();
    return livePaths_[panel];
}

void QtMainClient::CommandShell(unsigned id)
{
    CancelPanelsUI();
    if (id != CM_DEFAULT_SHELL && id != CM_WT_REFRESH_PROFILES && LinkedListingUnavailable(ActivePanel()))
        return;
    if (listers_[ActivePanel()] != nullptr)
        workDirectories_.Worked(ActivePanel());
    QtCommandShells& shells = QtPlatformCommandShells();
    shells.Refresh(id == CM_WT_REFRESH_PROFILES);
    if (id == CM_WT_REFRESH_PROFILES)
        return;
    CommandShellCommand command = CommandShellCommand::Open;
    ShellTarget requested;
    size_t slot = 0;
    if (id == CM_DEFAULT_SHELL)
        command = CommandShellCommand::Configure;
    else if (id == CM_DEFAULT_SHELL_ADMIN)
        command = CommandShellCommand::OpenAsAdministrator;
    else if (id >= CM_SHELL_SHORTCUT1 && id <= CM_SHELL_SHORTCUT3)
    {
        command = CommandShellCommand::Shortcut;
        slot = id - CM_SHELL_SHORTCUT1;
    }
    else if (id == CM_WT_DEFAULT_PROFILE)
    {
        command = CommandShellCommand::Target;
        requested.kind = ShellTargetKind::WindowsTerminalDefault;
    }
    else if (id >= CM_WT_PROFILE_MIN && id <= CM_WT_PROFILE_MAX)
    {
        const WindowsTerminalCatalog* terminal = shells.WindowsTerminal();
        const size_t index = id - CM_WT_PROFILE_MIN;
        if (terminal == nullptr || index >= terminal->profiles.size())
            return;
        command = CommandShellCommand::Target;
        requested.kind = ShellTargetKind::WindowsTerminalProfile;
        requested.profileGuid = terminal->profiles[index].guid;
        requested.profileName = terminal->profiles[index].name;
    }
    const int panel = ActivePanel();
    const std::wstring folder = CommandShellFolder(listers_[panel] != nullptr, ShellPanelPath(panel));
    const std::wstring title = Text(IDS_COMMANDSHELL);
    CommandShellServices services;
    services.configured = [this]
    { return spec_.commandShell; };
    services.shortcut = [this](size_t index, ShellTarget& target)
    {
        if (index >= spec_.shellShortcuts.size() || ShellShortcutConflicts(index))
            return false;
        target = spec_.shellShortcuts[index];
        return true;
    };
    services.resolve = [&shells](const ShellTarget& target, ShellTarget& resolved)
    { return shells.Resolve(target, resolved); };
    services.showUnavailable = [this](bool shortcut)
    {
        QtMessageBox::Start(Text(IDS_ERROREXECPROMPT), Text(shortcut ? IDS_SHELL_PROFILE_UNAVAILABLE : IDS_SHELL_TARGET_UNAVAILABLE),
                            QtSystemIcon::Exclamation, QtControls(), window(), [](int) {});
    };
    services.configure = [this]
    {
        QTimer::singleShot(0, this, [this]
                           {
            if (openConfiguration_)
                openConfiguration_(7); });
    };
    services.allowed = [this, &shells](const ShellTarget& target)
    {
        return RunPolicyAllows(spec_.runPolicies, shells.PolicyProgram(target), shells.PolicySeparators(),
                               [&shells](const std::wstring& a, const std::wstring& b) { return shells.PolicyNamesEqual(a, b); });
    };
    services.showPolicyError = [this] { ShowPolicyError(); };
    const std::uintptr_t owner = static_cast<std::uintptr_t>(window()->winId());
    services.launch = [&shells, folder, title, owner](const ShellTarget& target, bool administrator, DWORD& error)
    {
        return shells.Launch(target, folder, title, owner, administrator, error);
    };
    services.showLaunchError = [this](DWORD error)
    {
        QtMessageBox::Start(Text(IDS_ERROREXECPROMPT), QtPlatformErrorText(error), QtSystemIcon::Exclamation, QtControls(),
                            window(), [](int) {});
    };
    RunCommandShell(command, requested, slot, services);
}

bool QtMainClient::ShellShortcutKey(const QKeyEvent& event)
{
    if (event.key() != Qt::Key_Slash || !(event.modifiers() & Qt::KeypadModifier) || (event.modifiers() & Qt::MetaModifier))
        return false;
    const Qt::KeyboardModifiers held = event.modifiers();
    const int slot = Sally::ShellProfiles::ShortcutForKey(Sally::ShellProfiles::NumpadDivideKey, (held & Qt::ControlModifier) != 0,
                                                          (held & Qt::ShiftModifier) != 0, (held & Qt::AltModifier) != 0);
    if (slot < 0 || !ShellShortcutAssigned(static_cast<size_t>(slot)))
        return false;
    if (!event.isAutoRepeat())
        QtPostMenuCommand(CM_SHELL_SHORTCUT1 + static_cast<unsigned>(slot));
    return true;
}
bool QtMainClient::CommitPanelsRename()
{
    for (QtPanel* panel : {left_, right_})
        if (panel != nullptr && !panel->ItemsBox()->CommitQuickRename())
            return false;
    return true;
}

bool QtMainClient::OverwriteInfo(const std::wstring& path, std::wstring& info) const
{
    const PaneCellFormats formats = QtPlatformCellFormats(spec_.dirColumnText, spec_.invalidDateText, {spec_.datePicture, spec_.timePicture, spec_.amDesignator, spec_.pmDesignator});
    FileInfo fi;
    if (!QtPlatformFileSystem().GetFileInfo(path.c_str(), fi).success)
        return false;
    std::wstring date, time;
    SYSTEMTIME st;
    const std::uint64_t ticks = fi.lastWriteTime;
    if (formats.toLocal && formats.toLocal(ticks, st))
    {
        date = formats.date(st);
        time = formats.time(st);
    }
    info = FileOverwriteInfoText(PaneGroupedNumber(fi.size, formats.thousands), date, time, PaneAttrText(fi.attributes));
    return true;
}

void QtMainClient::DirOverwriteInfo(const std::wstring& path, std::wstring& info) const
{
    const PaneCellFormats formats = QtPlatformCellFormats(spec_.dirColumnText, spec_.invalidDateText,
                                                          {spec_.datePicture, spec_.timePicture, spec_.amDesignator, spec_.pmDesignator});
    FileInfo fi;
    SYSTEMTIME st;
    if (QtPlatformFileSystem().GetFileInfo(path.c_str(), fi).success)
    {
        const std::uint64_t ticks = fi.lastWriteTime;
        if (formats.toLocal && formats.toLocal(ticks, st))
        {
            info = formats.date(st) + L", " + formats.time(st);
            return;
        }
    }
    info = Text(IDS_INVALID_DATEORTIME) + L", " + Text(IDS_INVALID_DATEORTIME);
}

void QtMainClient::CommitQuickRename(int panel, int row, const std::wstring& typed, std::function<void(bool)> done, std::optional<TreeSubject> tree)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if ((!tree && (row < 0 || row >= model.RowCount())) || listers_[panel] == nullptr)
    {
        done(true);
        return;
    }
    if (tree && !TreeSubjectCurrent(panel, *tree))
    {
        done(true);
        ShowError(IDS_ERRORRENAMINGFILE, Text(IDS_ACTION_UNAVAILABLE));
        return;
    }
    const std::wstring name = tree ? tree->name : model.Row(row).name;
    if (typed == name)
    {
        done(true);
        return;
    }
    if (!tree && pluginFs_[panel])
    {
        const PluginFsPanel fs = *pluginFs_[panel];
        QtPluginHost* host = PluginHost();
        QTimer::singleShot(0, this, [this, panel, host, fs, name = std::wstring(name), directory = model.Row(row).kind != PaneRowKind::File, typed, done] {
            std::wstring renamed = typed;
            bool cancel = false;
            const bool ok = host != nullptr && pluginFs_[panel] && pluginFs_[panel]->fs == fs.fs &&
                            host->FsQuickRename(fs.fs, fs.fsName, 2, name, directory, renamed, cancel);
            if (ok || cancel)
            {
                done(true);
                RefreshPanel(panel);
            }
            else
                done(false);
        });
        return;
    }
    constexpr PathFlavor flavor = NativePathFlavor();
    const wchar_t separator = flavor == PathFlavor::Posix ? L'/' : L'\\';
    std::wstring dir = tree ? tree->parent : livePaths_[panel];
    if (dir.empty() || dir.back() != separator)
        dir += separator;
    IFileSystem& fs = QtPlatformFileSystem();
    auto infoOf = [this](const std::wstring& path, std::wstring& info) { return OverwriteInfo(path, info); };
    const int other = 1 - panel;
    struct State
    {
        QuickRenameServices services;
        bool handsOff = false;
        std::uint32_t error = 0;
    };
    auto state = std::make_shared<State>();
    State* const held = state.get();
    QuickRenameServices& services = state->services;
    services.fs = &fs;
    services.findNames = [&fs](const std::wstring& path, std::wstring& longName, std::wstring& shortName) {
        WIN32_FIND_DATAW data;
        HANDLE find = fs.FindFirstFile(path.c_str(), &data);
        if (find == INVALID_HANDLE_VALUE)
            return false;
        fs.CloseFind(find);
        longName = data.cFileName;
        shortName = data.cAlternateFileName;
        return true;
    };
    services.showError = [held](DWORD error) { held->error = error; };
    services.clearReadOnly = [&fs](const std::wstring& path) {
        const DWORD attributes = fs.GetFileAttributes(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY) != 0)
            fs.SetFileAttributes(path.c_str(), attributes & ~FILE_ATTRIBUTE_READONLY);
    };
    services.handsOff = [this, held, other, separator, treeSource = tree.has_value()](const std::wstring& path, bool off) {
        if (off)
        {
            const std::wstring& otherPath = livePaths_[other];
            if (listers_[other] != nullptr && otherPath.size() >= path.size() &&
                QtPlatformPathsEqual(otherPath.substr(0, path.size()), path) &&
                (otherPath.size() == path.size() || otherPath[path.size()] == separator))
            {
                held->handsOff = true;
                if (notifier_ != nullptr)
                    notifier_->RemoveWatch(&listers_[other]);
            }
        }
        else if (held->handsOff)
        {
            Watch(other, true);
            if (!treeSource) RefreshPanel(other);
        }
    };
    services.tick = [] { return static_cast<unsigned>(QDateTime::currentMSecsSinceEpoch() / 10); };
    services.sameButCase = [](const std::wstring& a, const std::wstring& b) {
        return flavor == PathFlavor::Posix ? a == b : QtPlatformPathsEqual(a, b);
    };
    const bool directory = tree.has_value() || model.Row(row).kind == PaneRowKind::Dir;
    auto finish = [this, panel, other, state, done, tree, directory, original = PathJoin(flavor, dir, name), dir](const QuickRenameOutcome& outcome) {
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        if (directory && outcome.renamed)
            ReconcileTreeEdit(panel, tree::DescribeFolderSubject(original), PathJoin(NativePathFlavor(), dir, outcome.finalName));
        if (!tree && outcome.renamed)
            box->SetNextFocusName(outcome.finalName);
        if (outcome.mayChange && !tree)
        {
            RefreshPanel(panel);
            if (listers_[other] != nullptr && QtPlatformPathsEqual(livePaths_[other], livePaths_[panel]))
                RefreshPanel(other);
        }
        const bool close = !outcome.tryAgain;
        if (state->error != 0)
            QtMessageBox::Start(Text(IDS_ERRORRENAMINGFILE), QtPlatformErrorText(state->error), QtSystemIcon::Exclamation,
                                QtControls(), window(), [done, close](int) { done(close); });
        else
            done(close);
    };
    const QuickRenameStep step = BeginQuickRename(flavor, dir, name, std::wstring(), typed, services);
    if (!step.askOverwrite)
    {
        finish(step.outcome);
        return;
    }
    std::wstring targetInfo, sourceInfo;
    if (!infoOf(step.source, sourceInfo) || !infoOf(step.target, targetInfo) || spec_.catalog == nullptr ||
        QtOverwriteDialog::Template(*spec_.catalog) == nullptr)
    {
        finish(ContinueQuickRename(step, QuickRenameOverwrite::NotAsked, services));
        return;
    }
    auto* dialog = new QtOverwriteDialog(*spec_.catalog, step.target, targetInfo, step.source, sourceInfo, separator,
                                         QtControls(), window());
    dialog->setObjectName("overwriteDialog");
    dialog->Open([this, dialog, step, state, finish, tree, panel, done](int answer) {
        dialog->deleteLater();
        if (tree && !TreeSubjectCurrent(panel, *tree))
        {
            done(true);
            ShowError(IDS_ERRORRENAMINGFILE, Text(IDS_ACTION_UNAVAILABLE));
            return;
        }
        finish(ContinueQuickRename(step,
                                   answer == 6   ? QuickRenameOverwrite::Yes
                                   : answer == 7 ? QuickRenameOverwrite::No
                                                 : QuickRenameOverwrite::Cancel,
                                   state->services));
    });
}

QtMainClient::~QtMainClient()
{
    count_.reset();
    build_.reset();
#if !defined(_WIN32)
    share_.reset();
#endif
    for (const std::weak_ptr<CopyRun>& weak : copyRuns_)
        if (const auto run = weak.lock())
        {
            run->cancelled = true;
            if (run->job)
            {
                run->job->cancel = true;
                if (run->job->thread.joinable())
                    run->job->thread.join();
            }
            if (run->progress)
                delete run->progress.data();
        }
    notifier_.reset();
}

void QtMainClient::NoteChange(int panel)
{
    if (refreshPending_[panel])
        return;
    const bool inactive = !isActiveWindow();
    if (inactive)
    {
        InactiveRefreshThrottle& throttle = inactiveRefresh_[panel];
        const InactiveRefreshThrottle::Decision delayed = throttle.Change(Ticks());
        if (!delayed.refresh)
        {
            if (delayed.timer != 0)
            {
                throttle.TimerStarted(true);
                const int timer = ++inactiveTimer_[panel];
                QTimer::singleShot(static_cast<int>(delayed.timer), this, [this, panel, timer] {
                    if (timer == inactiveTimer_[panel] && inactiveRefresh_[panel].TimerFired())
                        InactiveRefresh(panel);
                });
            }
            return;
        }
    }
    refreshPending_[panel] = true;
    constexpr int delay = 0;
    setProperty("changeRefreshDelayMs", delay);
    QTimer::singleShot(delay, this, [this, panel, inactive] {
        refreshPending_[panel] = false;
        if (inactive)
            InactiveRefresh(panel);
        else
            RefreshPanel(panel);
    });
}

void QtMainClient::InactiveRefresh(int panel)
{
    if (isActiveWindow() || modalRename_ || listers_[panel] == nullptr || livePaths_[panel].empty())
    {
        RefreshPanel(panel);
        return;
    }
    inactiveRefresh_[panel].Started(Ticks());
    inactiveReading_[panel] = true;
    inactivePath_[panel] = livePaths_[panel];
    RefreshPanel(panel);
}

void QtMainClient::ApplyViews(const ViewTemplates& views, bool rebuild, const std::array<int, ViewTemplateCount>& order)
{
    *views_ = views;
    if (!rebuild)
        return;
    for (QtPanel* panel : {left_, right_})
    {
        const auto at = std::find(order.begin(), order.end(), panel->ItemsBox()->ViewTemplate());
        if (at != order.end())
            panel->ItemsBox()->ViewTemplateMoved(static_cast<int>(at - order.begin()));
        panel->ItemsBox()->ViewTemplatesChanged();
    }
}

void QtMainClient::HeaderMenu(int panel, int column, const QPoint& global)
{
    if (!openMenu_)
        return;
    CancelPanelsUI();
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    std::vector<QtMenuPopupRow> rows;
    auto item = [this, &rows](unsigned id, int text, bool checked) {
        QtMenuPopupRow row;
        row.text = Text(text);
        row.id = id;
        row.checked = checked;
        rows.push_back(row);
    };
    auto separator = [&rows] {
        QtMenuPopupRow row;
        row.separator = true;
        rows.push_back(row);
    };
    if (column >= 0)
    {
        item(1, IDS_HDR_ELASTIC, !box->ColumnFixed(column));
        if (column == 0)
            item(17, IDS_HDR_SMARTMODE, box->SmartModeChecked());
    }
    item(2, IDS_MENU_LEFT_VIEW, false);
    separator();
    for (const MainBarsMenuRow& r : PanelLinesMenuRows(PanelLinesOf(panel), PanelDetailed(panel), panel))
    {
        QtMenuPopupRow row;
        row.separator = r.separator;
        if (!r.separator)
        {
            row.text = Text(r.textId);
            row.id = r.command;
            row.checked = r.checked;
            row.unavailable = r.greyed;
        }
        rows.push_back(row);
    }
    openMenu_(rows, global, [box, column, panel](unsigned id) {
        if (id == 1)
            box->ToggleAutomaticWidth(column);
        else if (id == 17)
            box->ToggleSmartMode();
        else if (id == 2)
            QtPostMenuCommand(panel == 0 ? CM_LCUSTOMIZEVIEW : CM_RCUSTOMIZEVIEW);
        else
            QtPostMenuCommand(id);
    });
}

void QtMainClient::StoreSelection()
{
    if (!TreeAllowsCommand(CM_STORESEL))
        return;
    CancelPanelsUI();
    QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
    const std::vector<std::pair<bool, std::wstring>> names = box->SelectedNames();
    if (names.empty() || spec_.catalog == nullptr || QtSaveSelectionDialog::Template(*spec_.catalog) == nullptr)
        return;
    auto* dialog = new QtSaveSelectionDialog(*spec_.catalog, QtControls(), box);
    dialog->setObjectName(QStringLiteral("saveSelection"));
    dialog->Open([this, dialog, names](int result) {
        dialog->deleteLater();
        if (result != 1)
            return;
        if (dialog->ToClipboard())
        {
            std::vector<std::wstring> plain;
            for (const auto& name : names)
                plain.push_back(name.second);
            QGuiApplication::clipboard()->setText(QString::fromStdWString(StoredSelectionClipboardText(plain)));
            return;
        }
        storedSelection_.Clear();
        for (const auto& name : names)
            storedSelection_.Add(name.first, name.second);
    });
}

void QtMainClient::RestoreSelection()
{
    if (!TreeAllowsCommand(CM_RESTORESEL))
        return;
    CancelPanelsUI();
    const bool clipboardValid = !QGuiApplication::clipboard()->text().isEmpty();
    const bool memoryValid = storedSelection_.Count() > 0;
    if ((!clipboardValid && !memoryValid) || spec_.catalog == nullptr || QtLoadSelectionDialog::Template(*spec_.catalog) == nullptr)
        return;
    QtPanelItemsBox* box = (LeftActive() ? left_ : right_)->ItemsBox();
    auto* dialog = new QtLoadSelectionDialog(*spec_.catalog, clipboardValid, memoryValid, QtControls(), box);
    dialog->setObjectName(QStringLiteral("loadSelection"));
    dialog->Open([this, dialog, box](int result) {
        dialog->deleteLater();
        if (result != 1)
            return;
        const MaskFolds folds = QtPlatformMaskFolds();
        const StoredSelectionNames::Compare noCase = [folds](const std::wstring& a, const std::wstring& b) {
            return folds.compareNoCase(a.c_str(), b.c_str());
        };
        StoredSelectionNames fromClipboard;
        const bool clipboard = dialog->FromClipboard();
        if (clipboard)
            for (const std::wstring& name : StoredSelectionNamesFromText(QGuiApplication::clipboard()->text().toStdWString(),
                                                                         NativePathFlavor() == PathFlavor::Posix))
                fromClipboard.Add(false, name);
        StoredSelectionNames& names = clipboard ? fromClipboard : storedSelection_;
        const StoredSelectionOperation operation = dialog->Operation();
        box->ApplySelection([&](bool directory, const std::wstring& name, bool selected) {
            return StoredSelectionApply(operation, selected, names.Contains(clipboard ? false : directory, name, noCase));
        });
    });
}

void QtMainClient::StoreOldSelection(int panel)
{
    oldSelection_[panel].Clear();
    for (const auto& [directory, name] : (panel == 0 ? left_ : right_)->ItemsBox()->SelectedNames())
        oldSelection_[panel].Add(directory, name);
}

void QtMainClient::Reselect(int panel)
{
    if (panel < 0 || panel > 1 || oldSelection_[panel].Count() == 0)
        return;
    CancelPanelsUI();
    const MaskFolds folds = QtPlatformMaskFolds();
    const StoredSelectionNames::Compare compare = [folds](const std::wstring& a, const std::wstring& b) {
        return NativePathFlavor() == PathFlavor::Windows ? folds.compareNoCase(a.c_str(), b.c_str()) : a.compare(b);
    };
    StoredSelectionNames& names = oldSelection_[panel];
    (panel == 0 ? left_ : right_)->ItemsBox()->ApplySelection(
        [&](bool directory, const std::wstring& name, bool) { return names.Contains(directory, name, compare); });
}

namespace
{
int CompareNames(const std::wstring& a, const std::wstring& b)
{
    static const MaskFolds folds = QtPlatformMaskFolds();
    return NativePathFlavor() == PathFlavor::Windows ? folds.compareNoCase(a.c_str(), b.c_str()) : a.compare(b);
}
}

void QtMainClient::ShowHideNames(int panel, int mode)
{
    if (panel < 0 || panel > 1 || listers_[panel] == nullptr)
        return;
    CancelPanelsUI();
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    auto names = std::make_shared<HiddenNames>(hiddenNames_[panel] != nullptr ? *hiddenNames_[panel] : HiddenNames());
    bool refresh = false;
    if (mode == 0)
    {
        refresh = !names->dirs.empty() || !names->files.empty();
        names->dirs.clear();
        names->files.clear();
    }
    else
    {
        const QtPaneModel& model = box->Model();
        for (int i = 0; i < model.RowCount(); i++)
        {
            const auto& row = model.Row(i);
            if (row.kind == PaneRowKind::UpDir || box->Selected(i) != (mode == 1))
                continue;
            (row.kind == PaneRowKind::File ? names->files : names->dirs).push_back(row.name);
            refresh = true;
        }
    }
    if (!refresh)
        return;
    const auto less = [](const std::wstring& a, const std::wstring& b) { return CompareNames(a, b) < 0; };
    std::sort(names->dirs.begin(), names->dirs.end(), less);
    std::sort(names->files.begin(), names->files.end(), less);
    hiddenNames_[panel] = names->dirs.empty() && names->files.empty() ? nullptr : std::shared_ptr<const HiddenNames>(names);
    ApplyHiddenNames(panel);
    Read(panel, livePaths_[panel]);
}

void QtMainClient::ApplyHiddenNames(int panel)
{
    if (listers_[panel] == nullptr)
        return;
    PaneFilterOptions filter = listers_[panel]->Options().filter;
    filter.hiddenName = nullptr;
    if (const std::shared_ptr<const HiddenNames> names = hiddenNames_[panel])
        filter.hiddenName = [names](bool isDir, const wchar_t* name) {
            const std::vector<std::wstring>& list = isDir ? names->dirs : names->files;
            const std::wstring key(name);
            const auto at = std::lower_bound(list.begin(), list.end(), key,
                                             [](const std::wstring& a, const std::wstring& b) { return CompareNames(a, b) < 0; });
            return at != list.end() && CompareNames(*at, key) == 0;
        };
    listers_[panel]->SetFilterOptions(filter);
}

void QtMainClient::RefreshPanel(int panel)
{
    if (panel < 0 || panel > 1 || TabBusy(panel) || LinkedListingUnavailable(panel))
        return;
    if (refreshHolds_ != 0)
    {
        deferredRefresh_[panel] = listingSource_[panel];
        return;
    }
    if (listers_[panel] == nullptr || livePaths_[panel].empty())
    {
        FolderRead(panel);
        return;
    }
    if (modalRename_)
    {
        modalRefresh_[panel] = true;
        return;
    }
    Read(panel, livePaths_[panel]);
}

void QtMainClient::ExplicitRefresh(int panel)
{
    if (!LinkedListingUnavailable(panel))
    {
        auto* owner = panel == 0 ? left_ : right_;
        if (auto* view = owner->TreePane(); IsTreePanel(panel) && view != nullptr && view->Shows(owner->TabStrip()->tabs.ActiveTab()))
            return view->Refresh();
        return RefreshPanel(panel);
    }
    FocusPanel(panel == 0);
    TabCommand(panel, CM_TAB_SYNC_RETRY, (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab().Id);
}

void QtMainClient::FolderRead(int panel)
{
    driveIconOwn_[panel] = SalIconPixels();
    std::wstring noItems;
    if (pluginFs_[panel] && PluginHost() != nullptr && !PluginHost()->FsNoItemsText(pluginFs_[panel]->fs, noItems))
        noItems.clear();
    (panel == 0 ? left_ : right_)->ItemsBox()->SetNoItemsText(noItems);
    if (pluginFs_[panel])
    {
        QtPluginHost* host = PluginHost();
        if (host == nullptr || !host->FsIcon(pluginFs_[panel]->fs, driveIconOwn_[panel]))
            driveIconOwn_[panel] = QtPluginFsDefaultIcon();
        firstRead_[panel] = false;
        ShowDriveIcon(panel);
        return;
    }
    if (firstRead_[panel] && !archive_[panel])
    {
        firstRead_[panel] = false;
        return;
    }
    if (driveIconHistory_[panel].empty())
        driveIconHistory_[panel] = {driveIconNow_[panel], driveIconNow_[panel]};
    firstRead_[panel] = false;
    constexpr StockIcon archiveIcon = StockIcon::CompressedFolder;
    driveIconHistory_[panel].push_back(archive_[panel] ? archiveIcon : driveIconNow_[panel]);
    ShowDriveIcon(panel);
}

void QtMainClient::StartDriveIcons(int panel, StockIcon icon)
{
    driveIconHistory_[panel] = {spec_.livePathAsked ? defaultDriveIconId_ : icon, icon};
}

void QtMainClient::SetDriveIconId(int panel, StockIcon icon)
{
    driveIconNow_[panel] = icon;
    if (driveIconHistory_[panel].empty())
    {
        StartDriveIcons(panel, icon);
        ShowDriveIcon(panel);
    }
}

void QtMainClient::ShowDriveIcon(int panel)
{
    QtPanel* owner = panel == 0 ? left_ : right_;
    if (driveIconOwn_[panel].IsValid())
    {
        owner->DirectoryLine()->SetDriveIcon(QtPanelDriveIcon(owner->DirectoryLine()->Face(), driveIconOwn_[panel]));
        return;
    }
    const std::wstring root = livePaths_[panel].empty() ? std::wstring() : PathRootTarget(NativePathFlavor(), livePaths_[panel]);
    owner->DirectoryLine()->SetDriveIcon(QtPanelDriveIcon(owner->DirectoryLine()->Face(), driveIconHistory_[panel], root));
}

QImage QtMainClient::DriveIconOn(int panel, const QColor& background) const
{
    if (panel < 0 || panel > 1)
        return QImage();
    const std::wstring root = livePaths_[panel].empty() ? std::wstring() : PathRootTarget(NativePathFlavor(), livePaths_[panel]);
    return QtPanelDriveIcon(background, driveIconHistory_[panel].empty() ? std::vector<StockIcon>{StockIcon::DriveSystem, StockIcon::DriveSystem} : driveIconHistory_[panel], root);
}

void QtMainClient::ToggleHiddenFiles()
{
    CancelPanelsUI();
    for (int panel = 0; panel < 2; panel++)
        if (listers_[panel] != nullptr)
        {
            PaneFilterOptions filter = listers_[panel]->Options().filter;
            filter.hideHiddenAndSystem = !filter.hideHiddenAndSystem;
            configPanels_.hideHiddenSystem = filter.hideHiddenAndSystem;
            listers_[panel]->SetFilterOptions(filter);
            Read(panel, livePaths_[panel]);
        }
    for (QtPanel* owner : {left_, right_})
        if (auto* view = owner->TreePane(); view != nullptr && !view->isHidden())
            view->SetHideHidden(configPanels_.hideHiddenSystem);
}

void QtMainClient::ChangeFilter(int panel, bool disable)
{
    if (panel < 0 || panel > 1)
        return;
    CancelPanelsUI();
    if (disable)
    {
        filters_[panel].enabled = false;
        FilterChanged(panel);
        return;
    }
    if (spec_.catalog == nullptr || QtFilterDialog::Template(*spec_.catalog) == nullptr)
        return;
    const CLanguageCatalog& catalog = *spec_.catalog;
    const QtControlPainter* painter = &QtControls();
    QtFilterDialogContext context;
    context.history = &filterHistory_;
    const MaskFolds folds = QtPlatformMaskFolds();
    context.equalNoCase = [folds](const std::wstring& a, const std::wstring& b) {
        return folds.compareNoCase(a.c_str(), b.c_str()) == 0;
    };
    context.showError = [this, painter](const std::wstring& title, const std::wstring& text) {
        QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, *painter, window());
    };
    context.showHint = [this](const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(this, at, text);
    };
    if (notifier_ != nullptr)
        notifier_->SuspendNotifications();
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    auto* dialog = new QtFilterDialog(catalog, filters_[panel].enabled, filters_[panel].masks, std::move(context),
                                      *painter, box);
    dialog->setObjectName(QStringLiteral("changeFilter"));
    dialog->Open([this, dialog, panel](int result) {
        dialog->deleteLater();
        if (notifier_ != nullptr)
            notifier_->ResumeNotifications();
        if (result != 1)
            return;
        filters_[panel].enabled = dialog->UseFilter();
        filters_[panel].masks = dialog->Masks();
        FilterChanged(panel);
    });
}

void QtMainClient::FilterChanged(int panel)
{
    if (listers_[panel] == nullptr)
        return;
    PaneFilterOptions filter = listers_[panel]->Options().filter;
    filter.mask = PaneFilterMask(filters_[panel]);
    listers_[panel]->SetFilterOptions(filter);
    ShowLinePath(panel);
    RefreshPanel(panel);
}

void QtMainClient::ShowLinePath(int panel)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    QtPanel* owner = panel == 0 ? left_ : right_;
    const std::wstring& path = livePaths_[panel];
    QtDirectoryLineContent line = owner->DirectoryLine()->Content();
    line.textAssigned = true;
    if (LinkedListingUnavailable(panel))
    {
        const auto& tab = owner->TabStrip()->tabs.ActiveTab();
        line.text = tabLinks_.Find(Endpoint(panel, tab))->Desired->Primary;
        line.pathChars = static_cast<int>(line.text.size());
    }
    else
        line.text = PaneFilterLineText(path, PathSeparator(flavor), filters_[panel], line.pathChars);
    const size_t root = PathRootLength(flavor, line.text);
    line.rootChars = static_cast<int>(root > 0 ? root : path.size());
    line.flavor = flavor;
    line.parts.clear();
    if (pluginFs_[panel])
    {
        const int length = line.pathChars >= 0 ? line.pathChars : static_cast<int>(line.text.size());
        QtPluginHost* host = PluginHost();
        if (host != nullptr && (pluginFs_[panel]->services & PaneFsPathParts) != 0)
            line.parts = host->FsPathParts(pluginFs_[panel]->fs, line.text, length);
        if (line.parts.empty())
            line.parts.push_back(length);
    }
    owner->DirectoryLine()->SetContent(line);
}

void QtMainClient::OpenStopFilterMenu(int panel)
{
    if (!openDropMenu_ || panel < 0 || panel > 1)
        return;
    CancelPanelsUI();
    const std::uint32_t reasons = hiddenReasons_[panel];
    const std::pair<std::uint32_t, std::uint32_t> items[] = {{IDS_HIDDEN_ATTRIBUTE, PaneHiddenByAttribute},
                                                             {IDS_HIDDEN_FILTER, PaneHiddenByFilter},
                                                             {IDS_HIDDEN_HIDECMD, PaneHiddenByName}};
    std::vector<QtMenuPopupRow> rows;
    unsigned id = 1;
    for (const auto& [text, reason] : items)
    {
        QtMenuPopupRow row;
        row.text = Text(text);
        row.id = id++;
        row.unavailable = (reasons & reason) == 0;
        rows.push_back(row);
    }
    if (notifier_ != nullptr)
        notifier_->SuspendNotifications();
    const QRect anchor = (panel == 0 ? left_ : right_)->DirectoryLine()->FilterAnchor();
    openDropMenu_(rows, anchor, false, [this, panel](unsigned chosen) {
        if (notifier_ != nullptr)
            notifier_->ResumeNotifications();
        switch (chosen)
        {
        case 1: ToggleHiddenFiles(); break;
        case 2: ChangeFilter(panel, true); break;
        case 3: ShowHideNames(panel, 0); break;
        default: break;
        }
    });
}

void QtMainClient::SetPanelSort(int panel, const PaneSortOptions& sort)
{
    (panel == 0 ? left_ : right_)->ItemsBox()->SetSort(sort);
    if (listers_[panel] != nullptr)
        listers_[panel]->SetSortOptions(sort);
}

bool QtMainClient::PluginTitlePath(int mode, std::wstring& path)
{
    const int panel = ActivePanel();
    if (!pluginFs_[panel])
        return false;
    path = livePaths_[panel];
    const PluginFsPanel fs = *pluginFs_[panel];
    QtPluginHost* host = PluginHost();
    if (mode == 2 || host == nullptr)
        return true;
    if ((fs.services & PaneFsTitlePath) != 0 && host->FsTitlePath(fs.fs, fs.fsName, mode == 0 ? 1 : 2, path))
        return true;
    const std::vector<int>& parts = (panel == 0 ? left_ : right_)->DirectoryLine()->Content().parts;
    if (parts.size() < 2)
        return true;
    const size_t first = static_cast<size_t>(parts.front()), last = static_cast<size_t>(parts[parts.size() - 2]);
    if (last >= path.size())
        return true;
    if (mode == 1)
    {
        if (last > first)
            path.replace(first, last - first, L"...");
        return true;
    }
    path.erase(0, path[last] == L'/' || path[last] == L'\\' ? last + 1 : last);
    return true;
}

void QtMainClient::ShowPolicyError()
{
    if (spec_.catalog == nullptr)
        return;
    PromptRequest request = MakePromptRequest(PromptMethod::ShowErrorWithHelp, Text(IDS_POLICIESRESTRICTION_TITLE).c_str(),
                                              Text(IDS_POLICIESRESTRICTION).c_str());
    request.helpTopic = IDH_GROUPPOLICY;
    QtPresentPrompt(request, *spec_.catalog, QtControls(), window());
}

bool QtMainClient::NetworkRestricted()
{
    if (spec_.runPolicies.noNetConnectDisconnect == 0)
        return false;
    ShowPolicyError();
    return true;
}

void QtMainClient::DisconnectNet()
{
    if (NetworkRestricted() || spec_.catalog == nullptr || QtDisconnectDialog::Template(*spec_.catalog) == nullptr)
        return;
    QtPlatformLeaveWorkingFolder();
    const int active = ActivePanel();
    QtDisconnectDialog::Services services;
    if (!pluginFs_[active] && !archive_[active])
        services.activeDisk = livePaths_[active];
    services.fileSystems = [this, active] {
        std::vector<QtDisconnectDialog::FileSystem> open;
        QtPluginHost* host = PluginHost();
        PruneDetachedFs();
        std::vector<PluginFsPanel> all = detachedFs_;
        for (int side = 0; side < 2; side++)
            if (pluginFs_[side])
                all.push_back(*pluginFs_[side]);
        std::sort(all.begin(), all.end(), [](const PluginFsPanel& a, const PluginFsPanel& b) { return a.opened < b.opened; });
        for (const PluginFsPanel& shown : all)
        {
            if (host == nullptr)
                break;
            QtDisconnectDialog::FileSystem fs;
            fs.fs = shown.fs;
            fs.active = pluginFs_[active] && pluginFs_[active]->fs == shown.fs;
            const bool inPanel = fs.active || (pluginFs_[1 - active] && pluginFs_[1 - active]->fs == shown.fs);
            std::wstring title;
            if (host->FsChangeDriveItem(shown.fs, shown.fsName, title, &fs.icon))
                fs.path = sally::disconnect::PluginRowPath(title);
            else if (!inPanel)
                continue;
            else
            {
                std::wstring root;
                host->FsRootPath(shown.fs, root);
                fs.own = true;
                fs.path = shown.fsName + L":" + root;
                if (!host->FsIcon(shown.fs, fs.icon))
                    fs.icon = SalIconPixels();
            }
            open.push_back(std::move(fs));
        }
        return open;
    };
    services.disconnect = [this](std::uintptr_t fs, std::uintptr_t parent) {
        QtPluginHost* host = PluginHost();
        for (int side = 0; side < 2; side++)
            if (host != nullptr && pluginFs_[side] && pluginFs_[side]->fs == fs)
            {
                const PluginFsPanel shown = *pluginFs_[side];
                return host->FsDisconnect(fs, shown.fsName, shown.fsNameIndex, SdkPanel(side), parent);
            }
        PruneDetachedFs();
        for (const PluginFsPanel& kept : detachedFs_)
            if (host != nullptr && kept.fs == fs)
            {
                const PluginFsPanel shown = kept;
                return host->FsDisconnect(fs, shown.fsName, shown.fsNameIndex, 0, parent);
            }
        return true;
    };
    services.networkError = [this](std::uint32_t error) { ShowError(IDS_NETWORKERROR, QtPlatformErrorText(error)); };
    auto* dialog = new QtDisconnectDialog(*spec_.catalog, std::move(services), QtControls(), window());
    dialog->setObjectName("disconnectDialog");
    if (dialog->Empty())
    {
        delete dialog;
        QtMessageBox::Start(Text(IDS_INFOTITLE), Text(IDS_DISCONNECT_NODRIVES), QtSystemIcon::Asterisk, QtControls(), window());
        return;
    }
    std::array<bool, 2> released{};
    for (int side = 0; side < 2; side++)
        if (notifier_ && listers_[side] != nullptr && !pluginFs_[side] && QtPlatformMappedNetworkDrive(livePaths_[side]))
        {
            notifier_->RemoveWatch(&listers_[side]);
            released[static_cast<size_t>(side)] = true;
        }
    dialog->Open([this, dialog, released](int) {
        dialog->deleteLater();
        for (int side = 0; side < 2; side++)
        {
            if (!released[static_cast<size_t>(side)])
                continue;
            if (QtPlatformFileSystem().GetFileAttributes(livePaths_[side].c_str()) == INVALID_FILE_ATTRIBUTES)
                ChangeToRescuePath(side);
            else
                Watch(side, true);
        }
    });
}

int QtMainClient::SdkPanel(int panel)
{
    return static_cast<int>(panel == 0 ? pluginfs::PanelLeft : pluginfs::PanelRight);
}

void QtMainClient::OnPluginFs(int panel, std::function<void(QtPluginHost&, const PluginFsPanel&)> call)
{
    const std::uintptr_t asked = pluginFs_[panel] ? pluginFs_[panel]->fs : 0;
    QTimer::singleShot(0, this, [this, panel, asked, call = std::move(call)] {
        QtPluginHost* host = PluginHost();
        if (host == nullptr || asked == 0 || !pluginFs_[panel] || pluginFs_[panel]->fs != asked)
            return;
        const PluginFsPanel fs = *pluginFs_[panel];
        call(*host, fs);
    });
}

void QtMainClient::FindFiles(int panel)
{
    if (pluginFs_[panel] && (pluginFs_[panel]->services & PaneFsOpenFind) != 0 && !ownFind_)
    {
        OnPluginFs(panel, [this, panel](QtPluginHost& host, const PluginFsPanel& fs) {
            if (host.FsOpenFind(fs.fs, fs.fsName, SdkPanel(panel)))
                return;
            QScopedValueRollback<bool> own(ownFind_, true);
            FindFiles(panel);
        });
        return;
    }
    if (spec_.catalog == nullptr || QtFindWindow::Template(*spec_.catalog) == nullptr)
        return;
    CancelPanelsUI();
    QtFindWindowContext context;
    context.menuBar = [this](const std::vector<std::wstring>& labels, const std::vector<std::vector<QtMenuPopupRow>>& rows,
                             QWidget* parent) { return menuBarMaker_ ? menuBarMaker_(labels, rows, parent) : nullptr; };
    context.envFont = envFont_;
    const PaneCellFormats formats = QtPlatformCellFormats(spec_.dirColumnText, spec_.invalidDateText,
                                                          {spec_.datePicture, spec_.timePicture, spec_.amDesignator, spec_.pmDesignator});
    context.cells = formats;
    context.focusFile = [this](const std::wstring& folder, const std::wstring& name) { FocusFoundFile(folder, name); };
    context.captureFocusTarget = [this]
    {
        const int side = ActivePanel();
        const auto target = Endpoint(side, (side ? right_ : left_)->TabStrip()->tabs.ActiveTab());
        return [self = QPointer<QtMainClient>(this), side, target, path = livePaths_[side]]
        {
            return self && !self->SwitchingTabs() && self->ActivePanel() == side && self->livePaths_[side] == path &&
                   self->Endpoint(side, (side ? self->right_ : self->left_)->TabStrip()->tabs.ActiveTab()) == target;
        };
    };
    context.openFile = [this](const std::wstring& folder, const std::wstring& name) {
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        OpenWithAssociation(folder, name);
        QGuiApplication::restoreOverrideCursor();
    };
    context.viewFile = [this](const std::wstring& folder, const std::wstring& name, bool alternate) {
        ViewFile(folder, name, alternate, -1);
    };
    context.viewerFind = [](const sally::find::FindPreset& searched) {
        if (!QtViewerConfiguration().copyFindText)
            return;
        QtViewerFindOptions options;
        options.text = searched.GrepText;
        options.wholeWords = searched.WholeWords;
        options.caseSensitive = searched.CaseSensitive;
        options.hex = searched.HexMode;
        options.regular = searched.RegularExpresions;
        QtViewerCopyFind(options);
    };
    context.editFile = [this](const std::wstring& folder, const std::wstring& name) { EditFile(folder, name, -1); };
    context.files = &QtPlatformFileSystem();
    context.kept = findKept_;
    context.showHint = [this](QWidget* owner, const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(owner, at, text);
    };
    context.nameText = [this](const std::wstring& name, bool isDir) {
        return AlterFileNameW(name.c_str(), configPanels_.fileNameFormat, 0, isDir);
    };
    context.uncToClipboard = [this](const std::wstring& full, QWidget* owner) { UncToClipboard(full, owner); };
    context.filesToClipboard = [this](const std::vector<std::wstring>& paths, bool cut) {
        cutFolder_.clear();
        cutNames_.clear();
        FilesToClipboard(paths, cut);
    };
    context.pickFolder = [this](QWidget* owner, const std::wstring& start, std::uint32_t titleId, std::uint32_t textId,
                                std::function<void(const std::wstring&)> chosen) {
        PickFolder(owner, start, std::move(chosen), titleId, textId);
    };
#if defined(_WIN32)
    context.separator = L'\\';
#else
    context.separator = L'/';
#endif
    sally::find::LookInSeed seed;
    if (listers_[panel] != nullptr && !archive_[panel] && !pluginFs_[panel] && !LinkedListingUnavailable(panel) &&
        (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab().Role != tabs::TabRole::Tree)
    {
        const QtPanelItemsBox* box = (panel ? right_ : left_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Selected(i) && box->Model().Row(i).kind == PaneRowKind::Dir)
                seed.Paths.push_back(PathJoin(NativePathFlavor(), livePaths_[panel], box->Model().Row(i).name));
    }
    if (!sally::find::HasInitialLookInSeed(seed) && !archive_[panel] && !pluginFs_[panel])
    {
        const std::wstring place = TreeShown(panel) ? (panel ? right_ : left_)->TreePane()->ActionPath(true) : livePaths_[panel];
        seed = sally::find::BuildLookInSeed(place.c_str());
    }
    auto* find = new QtFindWindow(*spec_.catalog, sally::find::SerializeLookInSeed(seed), QtControls(), std::move(context), window());
    find->setObjectName("findWindow");
    const QtFindKept kept = *findKept_;
    find->Open([find](int) { find->deleteLater(); });
    if (kept.placed)
    {
        const QRect frame = find->frameGeometry(), client = find->geometry();
        const int width = (kept.right - kept.left) - (frame.width() - client.width());
        const int height = (kept.bottom - kept.top) - (frame.height() - client.height());
        if (width > 0 && height > 0)
        {
            const QPoint centre = client.center();
            find->resize(std::max(width, find->minimumWidth()), std::max(height, find->minimumHeight()));
            find->move(find->pos() + (centre - find->geometry().center()));
            const QRect saved(QPoint(kept.left, kept.top), find->frameGeometry().size());
            QRect work;
            qint64 most = 0;
            for (const QScreen* screen : QGuiApplication::screens())
            {
                const QRect area = screen->availableGeometry(), common = area.intersected(saved);
                if (const qint64 size = static_cast<qint64>(common.width()) * common.height(); !common.isEmpty() && size > most)
                {
                    most = size;
                    work = area;
                }
            }
            if (most > 0)
                find->move(std::max(work.left(), std::min(saved.left(), work.right() + 1 - saved.width())),
                           std::max(work.top(), std::min(saved.top(), work.bottom() + 1 - saved.height())));
        }
        if (kept.show == 3)
            find->showMaximized();
        find->FitColumnWidths();
    }
    find->CaretAtStart();
}

QtClientMemory QtMainClient::Memory() const
{
    QtClientMemory memory;
    memory.copyHistory = copyHistory_;
    memory.createDirHistory = createDirHistory_;
    memory.editNewHistory = editNewHistory_;
    memory.useEditNewDefault = useEditNewDefault_;
    memory.editNewDefault = editNewDefault_;
    memory.quickRenameHistory = quickRenameHistory_;
    memory.selectHistory = selectHistory_;
    memory.filterHistory = filterHistory_;
    memory.find = *findKept_;
    memory.find.managing = false;
    memory.changeDirHistory = changeDirHistory_;
    memory.commandHistory = commandHistory_;
    memory.copyMoveDefaults = copyMoveOptions_;
    memory.compareDirs = compareDirs_;
    memory.fileList = fileList_;
    memory.convertHistory = convertHistory_;
    memory.defaultDirectories = volumeFolders_.Stored();
    return memory;
}

void QtMainClient::SetMiddleToolBar(QWidget* toolBar, int width)
{
    middleToolBar_ = toolBar;
    middleToolBarWidth_ = width;
    LayoutWindows();
}

int QtMainClient::SplitBarWidth() const
{
    return middleToolBar_ != nullptr ? 2 * SplitLineWidth + middleToolBarWidth_ : SplitLineWidth;
}

void QtMainClient::SetTopRebarHeight(int height)
{
    rebarHeight_ = height;
    LayoutWindows();
}

void QtMainClient::SetTopRebar(QtTopRebar* rebar, int height)
{
    rebar_ = rebar;
    rebarHeight_ = height;
    LayoutWindows();
}

void QtMainClient::SetSplitPosition(double position)
{
    splitPosition_ = ClampSplitPosition(position);
    LayoutWindows();
}

void QtMainClient::ToggleZoom(bool leftPanel)
{
    CancelPanelsUI();
    ToggleSplitZoom(splitPosition_, beforeZoomSplitPosition_, leftPanel);
    LayoutWindows();
}

SalAccessibleNode QtMainClient::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::Client, window()->windowTitle().toStdWString(), {0, 0, width(), height()});
}

int QtMainClient::AccessibleChildCount() const
{
    return panelsHeight_ > 0 ? 1 : 0;
}

SalAccessibleNode QtMainClient::AccessibleChild(int index) const
{
    (void)index;
    const QRect bar = SplitRect();
    return AccessibleSplitBar(spec_.accessible.splitBar, {bar.left(), bar.top(), bar.left() + bar.width(), bar.top() + bar.height()},
                              splitPosition_);
}

void QtMainClient::PublishSplitState()
{
    const QRect bar = SplitRect();
    setProperty("splitPosition", splitPosition_);
    setProperty("splitRect", QVariantList{bar.left(), bar.top(), bar.left() + bar.width(), bar.top() + bar.height()});
    setProperty("dragging", dragging_);
}

QRect QtMainClient::SplitRect() const
{
    return QRect(split_.splitX, rebarHeight_, SplitBarWidth(), panelsHeight_);
}

void QtMainClient::childEvent(QChildEvent* event)
{
    if (event->type() == QEvent::ChildPolished && event->child()->isWidgetType())
    {
        QWidget* child = static_cast<QWidget*>(event->child());
        if (!child->testAttribute(Qt::WA_SetCursor))
            child->setCursor(Qt::ArrowCursor);
    }
    QWidget::childEvent(event);
}

void QtMainClient::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    LayoutWindows();
}

void QtMainClient::LayoutWindows()
{
    const int w = width();
    if (rebar_ != nullptr)
    {
        rebar_->setGeometry(0, 0, w, rebarHeight_);
    }
    panelsHeight_ = std::max(0, height() - 1 - rebarHeight_ - spec_.bottomToolBarHeight - spec_.editLineHeight);
    split_ = ComputeSplitLayout(w, splitPosition_, SplitBarWidth());
    left_->setGeometry(1, rebarHeight_, split_.leftWidth, panelsHeight_);
    right_->setGeometry(split_.splitX + SplitBarWidth(), rebarHeight_, split_.rightWidth, panelsHeight_);
    if (middleToolBar_ != nullptr)
    {
        const int offset = std::max(left_->DirectoryLine()->isVisibleTo(left_) ? left_->DirectoryLine()->NeededHeight() : 0,
                                    right_->DirectoryLine()->isVisibleTo(right_) ? right_->DirectoryLine()->NeededHeight() : 0);
        middleToolBar_->setGeometry(split_.splitX + SplitLineWidth, rebarHeight_ + offset, middleToolBarWidth_,
                                    std::max(0, panelsHeight_ - offset));
    }
    QWidget* driveBar2 = rebar_ != nullptr ? rebar_->findChild<QWidget*>("driveBar2") : nullptr;
    if (driveBar2 != nullptr)
    {
        const DriveBarBandWidths widths = ComputeDriveBarBandWidths(split_.leftWidth, split_.rightWidth, SplitBarWidth());
        rebar_->SetBandWidth(driveBar2, widths.second);
        rebar_->SetBandWidth(rebar_->findChild<QWidget*>("driveBar"), widths.first);
    }
    if (bottomBar_ != nullptr)
    {
        bottomBar_->setGeometry(1, rebarHeight_ + panelsHeight_ + spec_.editLineHeight + 1, w - 2,
                                spec_.bottomToolBarHeight);
    }
    if (commandLine_ != nullptr)
    {
        commandLine_->setGeometry(0, rebarHeight_ + panelsHeight_ + 2, w, commandLine_->NeededHeight());
    }
    if (!activeResolved_ && panelsHeight_ > 0)
    {
        activeResolved_ = true;
        const int panelWidth = LeftActive() ? split_.leftWidth : split_.rightWidth;
        if (!PanelCanBeFocused(panelWidth - 2))
        {
            panes_ = panes_.Activated(panes_.OtherThan(panes_.Active()).value_or(panes_.Active()));
        }
    }
    UpdateDirectoryLines();
    PublishSplitState();
    update();
}

bool QtMainClient::event(QEvent* event)
{
    if (event->type() == QEvent::WindowDeactivate || event->type() == QEvent::UngrabMouse)
        CancelSplitDrag();
    const bool handled = QWidget::event(event);
    if (event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate)
        UpdateDirectoryLines();
    if (event->type() == QEvent::WindowActivate && left_ && right_ &&
        (deferredTreeFollow_[0] || deferredTreeFollow_[1] || left_->TabStrip()->tabs.ActiveTab().PendingLocation ||
         right_->TabStrip()->tabs.ActiveTab().PendingLocation))
        QTimer::singleShot(0, this, [this] { ResumeTreeFollows(); });
    if (event->type() == QEvent::WindowDeactivate) {
        if (refreshHolds_ != 0 && QGuiApplication::applicationState() == Qt::ApplicationActive)
            skipPluginActivateRefresh_ = true;
        CancelPanelsUI();
    }
    const bool providerReturn = event->type() == QEvent::WindowActivate && std::exchange(skipPluginActivateRefresh_, false);
    if (event->type() == QEvent::WindowActivate)
        for (int panel = 0; panel < 2; panel++)
        {
            inactiveRefresh_[panel].Activated();
            if (inactiveRefresh_[panel].CancelTimer())
            {
                ++inactiveTimer_[panel];
                QTimer::singleShot(0, this, [this, panel] { RefreshPanel(panel); });
            }
            else if (!providerReturn && !skipActivateRefresh_ && !automaticRefresh_[panel] && listers_[panel] != nullptr && !pending_[panel].active &&
                     !suppressAutoRefresh_[panel])
                QTimer::singleShot(0, this, [this, panel] { RefreshPanel(panel); });
        }
    return handled;
}

void QtMainClient::ApplyConfigDrives(const ConfigDrivesValues& drives)
{
    configDrives_ = drives;
    for (int panel = 0; panel < 2; panel++)
        if (listers_[panel] != nullptr && !livePaths_[panel].empty())
        {
            if (notifier_ != nullptr && automaticRefresh_[panel])
                notifier_->RemoveWatch(&listers_[panel]);
            Watch(panel, true);
        }
}

namespace
{
bool AutomaticRefreshFor(const ConfigDrivesValues& drives, const std::wstring& folder)
{
    const PathFlavor flavor = NativePathFlavor();
    VolumeKind kind = VolumeKind::Fixed;
    size_t best = 0;
    for (const VolumeEntry& v : QtPlatformVolumes().EnumerateVolumes())
    {
        const std::wstring root = PathTrimTrailingSeparators(flavor, v.path);
        const bool inside = folder.size() >= root.size() && QtPlatformPathsEqual(folder.substr(0, root.size()), root) &&
                            (folder.size() == root.size() || folder[root.size()] == PathSeparator(flavor) || root.size() <= 1 ||
                             root.back() == PathSeparator(flavor));
        if (inside && root.size() >= best)
        {
            best = root.size();
            kind = v.kind;
        }
    }
    switch (kind)
    {
    case VolumeKind::Removable: return drives.removableMon;
    case VolumeKind::Network: return drives.remoteMon;
    case VolumeKind::Optical: return drives.cdromMon;
    default: return drives.fixedMon;
    }
}
}

void QtMainClient::Watch(int panel, bool add)
{
    automaticRefresh_[panel] = false;
    pollFolder_[panel] = false;
    if (listers_[panel] == nullptr || livePaths_[panel].empty())
        return;
    if (!AutomaticRefreshFor(configDrives_, livePaths_[panel]))
    {
        if (notifier_ != nullptr)
            notifier_->RemoveWatch(&listers_[panel]);
        return;
    }
    if (notifier_ != nullptr)
    {
        ChangeNotifierResult r = add ? notifier_->AddWatch(&listers_[panel], livePaths_[panel].c_str(), false)
                                     : notifier_->ChangeWatch(&listers_[panel], livePaths_[panel].c_str(), false);
        if (!r.success && !add)
            r = notifier_->AddWatch(&listers_[panel], livePaths_[panel].c_str(), false);
        automaticRefresh_[panel] = r.success;
    }
#ifndef _WIN32
    if (!automaticRefresh_[panel])
    {
        pollFolder_[panel] = true;
        polledStamp_[panel] = FolderStamp(livePaths_[panel]);
        if (pollTimer_ == nullptr)
        {
            pollTimer_ = new QTimer(this);
            pollTimer_->setInterval(2000);
            connect(pollTimer_, &QTimer::timeout, this, &QtMainClient::PollFolders);
        }
        if (!pollTimer_->isActive())
            pollTimer_->start();
    }
#endif
}

qint64 QtMainClient::FolderStamp(const std::wstring& folder)
{
    const QFileInfo info(QString::fromStdWString(folder));
    return info.exists() ? info.lastModified().toMSecsSinceEpoch() : -1;
}

void QtMainClient::PollFolders()
{
    bool any = false;
    for (int panel = 0; panel < 2; panel++)
    {
        if (!pollFolder_[panel] || listers_[panel] == nullptr || livePaths_[panel].empty())
            continue;
        any = true;
        if (pending_[panel].active || suppressAutoRefresh_[panel])
            continue;
        const qint64 stamp = FolderStamp(livePaths_[panel]);
        if (stamp != polledStamp_[panel])
        {
            polledStamp_[panel] = stamp;
            RefreshPanel(panel);
        }
    }
    if (!any && pollTimer_ != nullptr)
        pollTimer_->stop();
}

void QtMainClient::UpdateDirectoryLines()
{
    const bool windowActive = isActiveWindow();
    left_->TabStrip()->SetActivePanel(LeftActive() && windowActive);
    right_->TabStrip()->SetActivePanel(!LeftActive() && windowActive);
    left_->DirectoryLine()->SetActiveCaption(PaneCaptionActive(LeftActive(), windowActive));
    right_->DirectoryLine()->SetActiveCaption(PaneCaptionActive(!LeftActive(), windowActive));
    left_->ItemsBox()->SetFocusVisible(PaneCaretShown(windowActive && LeftActive() && !editMode_, editMode_, LeftActive()));
    right_->ItemsBox()->SetFocusVisible(PaneCaretShown(windowActive && !LeftActive() && !editMode_, editMode_, !LeftActive()));
    left_->ItemsBox()->SetFrameDotted(editMode_);
    right_->ItemsBox()->SetFrameDotted(editMode_);
    left_->DirectoryLine()->SetZoomed(IsSplitPanelZoomed(splitPosition_, true));
    right_->DirectoryLine()->SetZoomed(IsSplitPanelZoomed(splitPosition_, false));
    if (bottomBar_ != nullptr)
        bottomBar_->SetWindowActive(windowActive);
}

void QtMainClient::paintEvent(QPaintEvent* event)
{
    (void)event;
    if (panelsHeight_ <= 0)
    {
        return;
    }
    QPainter painter(this);
    const int w = width(), h = height();
    const QColor fill = ToQColor(palette_.Fill);
    const QColor frame = dark_ ? ToQColor(palette_.LineDark) : fill;
    painter.fillRect(SplitRect(), fill);
    painter.fillRect(0, 0, 1, h - 1, frame);
    painter.fillRect(0, h - 1, w - 1, 1, frame);
    painter.fillRect(w - 1, 1, 1, h - 1, frame);
    painter.fillRect(0, rebarHeight_ + panelsHeight_, w, 2, fill);
    painter.fillRect(0, rebarHeight_ + panelsHeight_ + spec_.editLineHeight, w, 2, fill);
}

bool QtMainClient::InSplitHitRect(const QPoint& p) const
{
    const int bottom = height() - spec_.editLineHeight - spec_.bottomToolBarHeight;
    return p.x() >= split_.splitX && p.x() < split_.splitX + SplitBarWidth() && p.y() >= rebarHeight_ &&
           p.y() < bottom;
}

void QtMainClient::mousePressEvent(QMouseEvent* event)
{
    const QPoint p = mapFromGlobal(event->globalPosition().toPoint());
    if (event->button() == Qt::LeftButton && InSplitHitRect(p))
    {
        CancelPanelsUI();
        dragging_ = true;
        PublishSplitState();
        dragAnchorX_ = p.x() - split_.splitX;
        dragBarX_ = split_.splitX;
        dragSplitPosition_ = splitAtDrag_ = splitPosition_;
        ShowSplitTip(split_.splitX);
        return;
    }
    QWidget::mousePressEvent(event);
}

void QtMainClient::ShowSplitTip(int barX)
{
    if (!splitTip_)
        return;
    const std::wstring text = SizeResultsPercentText(L"%.1lf %%", dragSplitPosition_ * 100, freeSpaceFormats_.decimal);
    const QPoint at(mapToGlobal(QPoint(barX, 0)).x() + SplitBarWidth() + 2, QCursor::pos().y() + 10);
    splitTip_(text, at);
}

void QtMainClient::contextMenuEvent(QContextMenuEvent* event)
{
    if (!InSplitHitRect(event->pos()) || childAt(event->pos()) != nullptr || !openMenu_)
    {
        QWidget::contextMenuEvent(event);
        return;
    }
    event->accept();
    std::vector<QtMenuPopupRow> rows;
    for (int i = 2; i < 9; i++)
    {
        QtMenuPopupRow row;
        row.id = static_cast<unsigned>(i);
        row.text = L"&" + std::to_wstring(i) + L"0 / " + std::to_wstring(10 - i) + L"0";
        row.isDefault = i == 5;
        rows.push_back(row);
    }
    QPointer<QtMainClient> self(this);
    openMenu_(rows, event->globalPos(), [self](unsigned id) {
        if (self == nullptr || id < 2 || id > 8)
            return;
        self->splitPosition_ = static_cast<double>(id) / 10;
        self->LayoutWindows();
    });
}

void QtMainClient::CancelSplitDrag()
{
    if (!dragging_)
        return;
    dragging_ = false;
    if (splitTip_)
        splitTip_(std::wstring(), QPoint());
    splitPosition_ = dragSplitPosition_ = splitAtDrag_;
    LayoutWindows();
    PublishSplitState();
}

void QtMainClient::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint p = event->position().toPoint();
    if (dragging_ && !(event->buttons() & Qt::LeftButton))
        CancelSplitDrag();
    if (dragging_ && (event->buttons() & Qt::LeftButton))
    {
        const SplitDrag drag = ComputeSplitDrag(p.x(), dragAnchorX_, width(), SplitBarWidth());
        dragSplitPosition_ = drag.position;
        ShowSplitTip(drag.barX);
        if (dragBarX_ != drag.barX)
        {
            dragBarX_ = drag.barX;
            splitPosition_ = dragSplitPosition_;
            LayoutWindows();
        }
        return;
    }
    setCursor(InSplitHitRect(p) ? Qt::SizeHorCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void QtMainClient::mouseReleaseEvent(QMouseEvent* event)
{
    if (dragging_ && event->button() == Qt::LeftButton)
    {
        dragging_ = false;
        if (splitTip_)
            splitTip_(std::wstring(), QPoint());
        splitPosition_ = dragSplitPosition_;
        LayoutWindows();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void QtMainClient::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && InSplitHitRect(event->position().toPoint()) && splitPosition_ != 0.5)
    {
        splitPosition_ = 0.5;
        LayoutWindows();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void QtMainClient::PickFile(QWidget* owner, const std::wstring& start, std::function<void(const std::wstring&)> chosen)
{
    auto* chooser = new QFileDialog(owner, QString(), QFileInfo(QString::fromStdWString(start)).absolutePath());
    QtFitFileDialogColumns(chooser);
    chooser->setObjectName(QStringLiteral("pickFile"));
    chooser->setAttribute(Qt::WA_DeleteOnClose);
    chooser->setFileMode(QFileDialog::ExistingFile);
    const QString label = QString::fromStdWString(Text(IDS_ALLFILTER)).section(QLatin1Char('('), 0, 0).trimmed();
    chooser->setNameFilter(label + QStringLiteral(" (*)"));
    connect(chooser, &QFileDialog::fileSelected, owner, [chosen](const QString& file) {
        chosen(QDir::toNativeSeparators(QDir::cleanPath(file)).toStdWString());
    });
    chooser->open();
}

void QtMainClient::PickFolder(QWidget* owner, const std::wstring& start, std::function<void(const std::wstring&)> chosen,
                              std::uint32_t titleId, std::uint32_t textId)
{
    const std::wstring title = Text(titleId);
    std::wstring picked;
    if (QtPlatformPickFolder(static_cast<std::uintptr_t>(owner->window()->winId()), title, Text(textId), start,
                             picked))
    {
        chosen(picked);
        return;
    }
    auto* chooser = new QFileDialog(owner, QString::fromStdWString(title), QString::fromStdWString(start));
    QtFitFileDialogColumns(chooser);
    chooser->setObjectName(QStringLiteral("pickFolder"));
    chooser->setAttribute(Qt::WA_DeleteOnClose);
    chooser->setFileMode(QFileDialog::Directory);
    chooser->setOption(QFileDialog::ShowDirsOnly, true);
    connect(chooser, &QFileDialog::fileSelected, owner, [chosen](const QString& folder) {
        chosen(QDir::toNativeSeparators(QDir::cleanPath(folder)).toStdWString());
    });
    chooser->open();
}

void QtMainClient::CompareDirectories()
{
    if (modalRename_ || build_ || spec_.catalog == nullptr || listers_[0] == nullptr || listers_[1] == nullptr ||
        livePaths_[0].empty() || livePaths_[1].empty() || QtCompareDirsDialog::Template(*spec_.catalog) == nullptr)
        return;
    CancelPanelsUI();
    const bool disks = !archive_[0] && !archive_[1] && !pluginFs_[0] && !pluginFs_[1];
    if (livePaths_[0] == livePaths_[1] || (disks && SameFile(livePaths_[0], livePaths_[1])))
    {
        QtMessageBox::Start(Text(IDS_COMPAREDIRSTITLE), Text(IDS_COMPARE_SAMEPATH), QtSystemIcon::Asterisk, QtControls(), window());
        return;
    }
    QtCompareDirsContext context;
    context.showError = [this](const std::wstring& title, const std::wstring& text) {
        QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), window());
    };
    context.showHint = [this](const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(this, at, text);
    };
    QtCompareDirsEnabled enabled;
    enabled.byContent = disks;
    enabled.subdirs = !pluginFs_[0] && !pluginFs_[1];
    enabled.subdirsAttr = enabled.subdirs && enabled.byAttrs;
    auto* dialog = new QtCompareDirsDialog(*spec_.catalog, compareDirs_, enabled, std::move(context), QtControls(), window());
    dialog->setObjectName("compareDirsDialog");
    dialog->Open([this, dialog](int answer) {
        dialog->deleteLater();
        if (answer != 1 || build_ || listers_[0] == nullptr || listers_[1] == nullptr)
            return;
        compareDirs_ = dialog->Options();
        workDirectories_.Worked(LeftActive() ? 0 : 1);
        QTimer::singleShot(0, this, [this]() { RunCompareDirectories(); });
    });
}

void QtMainClient::RunCompareDirectories()
{
    {
        if (build_ || listers_[0] == nullptr || listers_[1] == nullptr || livePaths_[0] == livePaths_[1])
            return;
        const PaneCompareDirsOptions& o = compareDirs_;
        PaneCompareDirsSettings s;
        s.flags = 0;
        if (o.byTime)
            s.flags |= PaneCompareByTime;
        if (o.bySize)
            s.flags |= PaneCompareBySize;
        if (o.byContent)
            s.flags |= PaneCompareByContent;
        if (o.byAttr)
            s.flags |= PaneCompareByAttr;
        if (o.subdirs)
            s.flags |= PaneCompareSubdirs;
        else if (o.onePanelDirs)
        {
            s.flags |= PaneCompareOnePanelDirs;
            compareDirs_.subdirs = false;
        }
        if (o.subdirsAttr)
            s.flags |= PaneCompareSubdirsAttr;
        if (o.ignoreFiles)
            s.flags |= PaneCompareIgnoreFileNames;
        if ((o.subdirs || o.onePanelDirs) && o.ignoreDirs)
            s.flags |= PaneCompareIgnoreDirNames;
        int errorPos = 0;
        if ((s.flags & PaneCompareIgnoreFileNames) && !s.ignoreFiles.Prepare(o.ignoreFilesMasks, false, errorPos))
            return;
        if ((s.flags & PaneCompareIgnoreDirNames) && !s.ignoreDirs.Prepare(o.ignoreDirsMasks, false, errorPos))
            return;
        s.folds = QtPlatformMaskFolds();
        s.collation = left_->ItemsBox()->Sort().collation;
        s.useTimeResolution = configGeneral_.useTimeResolution;
        s.timeResolution = configGeneral_.timeResolution;
        s.ignoreDstShifts = configGeneral_.ignoreDstShifts;
        IFileSystem& fs = QtPlatformFileSystem();
        constexpr PathFlavor flavor = NativePathFlavor();
        const std::wstring folders[2] = {livePaths_[0], livePaths_[1]};
        for (int side = 0; side < 2; side++)
        {
            VolumeInformation volume;
            const bool fat = fs.QueryVolumeInformation(folders[side].c_str(), VolumeInfoFileSystem, volume).success &&
                             volume.fileSystemName.size() >= 3 &&
                             (volume.fileSystemName.compare(0, 3, L"FAT") == 0 || volume.fileSystemName.compare(0, 3, L"fat") == 0 ||
                              volume.fileSystemName == L"vfat" || volume.fileSystemName == L"msdos");
            (side == 0 ? s.leftFat : s.rightFat) = fat;
        }
        std::vector<PaneCompareEntry> files[2], dirs[2];
        for (int side = 0; side < 2; side++)
        {
            const QtPaneModel& model = (side == 0 ? left_ : right_)->ItemsBox()->Model();
            for (int i = 0; i < model.RowCount(); i++)
            {
                const PaneRowValue& row = model.Row(i);
                if (row.kind == PaneRowKind::UpDir)
                    continue;
                PaneCompareEntry e;
                e.name = row.name;
                e.size = row.size;
                e.lastWrite = row.lastWrite;
                e.attributes = row.attributes;
                (row.kind == PaneRowKind::File ? files : dirs)[side].push_back(std::move(e));
            }
        }
        auto confirmError = [this](const std::wstring& text) {
            QtMessageBox box(Text(IDS_ERRORTITLE), text, QtSystemIcon::Exclamation, QtControls(), window(), QtMessageBoxButtons::OkCancel);
            box.setObjectName(QStringLiteral("messageBox"));
            return box.Execute() == 1 ? PaneCompareStep::Failed : PaneCompareStep::Cancel;
        };
        PaneCompareDirsHooks hooks;
        hooks.readDirectory = [&, flavor](int side, const std::wstring& sub, std::vector<PaneCompareEntry>& d,
                                          std::vector<PaneCompareEntry>& f) {
            const std::wstring path = PathJoin(flavor, PathJoin(flavor, folders[side], sub), L"*");
            WIN32_FIND_DATAW data;
            HANDLE find = fs.FindFirstFile(path.c_str(), &data);
            if (find == INVALID_HANDLE_VALUE)
            {
                const std::uint32_t error = SalGetLastError();
                if (error == ERROR_FILE_NOT_FOUND || error == ERROR_NO_MORE_FILES)
                    return PaneCompareStep::Ok;
                return confirmError(FormatValues(Text(IDS_CANNOTREADDIR), {path, QtPlatformErrorText(error)}));
            }
            do
            {
                const std::wstring name = data.cFileName;
                if (name.empty() || name == L"." || name == L"..")
                    continue;
                PaneCompareEntry e;
                e.name = name;
                e.size = (std::uint64_t{data.nFileSizeHigh} << 32) | data.nFileSizeLow;
                e.attributes = data.dwFileAttributes;
                e.lastWrite = (std::uint64_t{data.ftLastWriteTime.dwHighDateTime} << 32) | data.ftLastWriteTime.dwLowDateTime;
                ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? d : f).push_back(std::move(e));
            } while (fs.FindNextFile(find, &data));
            fs.CloseFind(find);
            return PaneCompareStep::Ok;
        };
        hooks.compareContent = [&, flavor](const std::wstring& leftName, const std::wstring& rightName, std::uint64_t) {
            const std::wstring paths[2] = {PathJoin(flavor, folders[0], leftName), PathJoin(flavor, folders[1], rightName)};
            HANDLE h[2] = {INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE};
            for (int i = 0; i < 2; i++)
            {
                h[i] = fs.OpenFileForRead(paths[i].c_str(), FILE_SHARE_READ | FILE_SHARE_WRITE);
                if (h[i] == INVALID_HANDLE_VALUE)
                {
                    const std::uint32_t error = SalGetLastError();
                    if (i == 1)
                        fs.CloseFileHandle(h[0]);
                    return confirmError(FormatValues(Text(IDS_ERROR_OPENING_FILE), {paths[i], QtPlatformErrorText(error)}));
                }
            }
            std::vector<char> a(32 * 1024), b(32 * 1024);
            PaneCompareStep step = PaneCompareStep::Ok;
            while (step == PaneCompareStep::Ok)
            {
                DWORD readA = 0, readB = 0;
                const FileResult ra = fs.ReadFromHandle(h[0], a.data(), static_cast<DWORD>(a.size()), &readA);
                if (!ra.success)
                {
                    step = confirmError(FormatValues(Text(IDS_ERROR_READING_FILE), {paths[0], QtPlatformErrorText(ra.errorCode)}));
                    break;
                }
                const FileResult rb = fs.ReadFromHandle(h[1], b.data(), static_cast<DWORD>(b.size()), &readB);
                if (!rb.success)
                {
                    step = confirmError(FormatValues(Text(IDS_ERROR_READING_FILE), {paths[1], QtPlatformErrorText(rb.errorCode)}));
                    break;
                }
                if (readA != readB || std::memcmp(a.data(), b.data(), readA) != 0)
                    step = PaneCompareStep::Different;
                else if (readA == 0)
                    break;
            }
            fs.CloseFileHandle(h[0]);
            fs.CloseFileHandle(h[1]);
            return step;
        };
        const std::uintptr_t mainWinId = static_cast<std::uintptr_t>(window()->winId());
        std::uint64_t totalCompareBytes = 0;
        for (const auto& entry : files[0])
            totalCompareBytes += entry.size;
        std::uint64_t doneCompareBytes = 0;
        auto prevCompare = std::move(hooks.compareContent);
        hooks.compareContent = [mainWinId, totalCompareBytes, &doneCompareBytes, prevCompare = std::move(prevCompare)](
                                   const std::wstring& leftName, const std::wstring& rightName, std::uint64_t size) {
            const PaneCompareStep step = prevCompare(leftName, rightName, size);
            doneCompareBytes += size;
            if (totalCompareBytes > 0)
            {
                const std::uint64_t scaled = (doneCompareBytes * 1000) / totalCompareBytes;
                const int permille = static_cast<int>(scaled > 1000 ? 1000 : scaled);
                QtPlatformTaskbarProgress(mainWinId, permille, false);
            }
            return step;
        };
        QtPlatformTaskbarProgress(mainWinId, 0, false);
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        const PaneCompareDirsResult result = PaneCompareDirectories(s, hooks, files[0], dirs[0], files[1], dirs[1], PathSeparator(flavor));
        QGuiApplication::restoreOverrideCursor();
        QtPlatformTaskbarProgress(mainWinId, -1, false);
        for (int side = 0; side < 2; side++)
        {
            QtPanelItemsBox* box = (side == 0 ? left_ : right_)->ItemsBox();
            const QtPaneModel& model = box->Model();
            for (int i = 0; i < model.RowCount(); i++)
            {
                const auto& names = result.selected[side];
                const bool on = model.Row(i).kind != PaneRowKind::UpDir &&
                                std::find(names.begin(), names.end(), model.Row(i).name) != names.end();
                if (box->Selected(i) != on)
                    box->SetRowSelected(i, on);
            }
        }
        if (result.canceled)
            return;
        const std::wstring verdict = Text((s.flags & PaneCompareByContent) ? IDS_COMPAREDIR_ARE_IDENTICAL : IDS_COMPAREDIR_SEEMS_IDENTICAL);
        bool& confirm = s.ignoreDstShifts ? configConfirmations_.dstShiftsIgnored : configConfirmations_.dstShiftsOccured;
        if (result.dstShifts > 0 && confirm)
        {
            CQuadWord counts[2];
            counts[0].Set(static_cast<DWORD>(result.dstShifts), 0);
            counts[1] = counts[0];
            const std::uint32_t detail = s.ignoreDstShifts ? (result.identical ? IDS_CMPDIRS_IGNDSTDIFFSEXACT : IDS_CMPDIRS_IGNDSTDIFFS)
                                                           : IDS_CMPDIRS_FOUNDDSTDIFFS;
            std::wstring text = ExpandPluralStringOwnedW(Text(detail).c_str(), 2, counts);
            if (const size_t at = text.find(L"%d"); at != std::wstring::npos)
                text.replace(at, 2, std::to_wstring(result.dstShifts));
            if (result.identical)
                text = verdict + L"\n\n" + Text(IDS_CMPDIRS_NOTE) + L" " + text;
            QtSallyMessageBoxSpec spec;
            spec.title = Text(IDS_COMPAREDIRSTITLE);
            spec.text = text;
            spec.type = SallyBoxOk;
            spec.icon = QtSystemIcon::Asterisk;
            spec.checkText = Text(result.identical ? IDS_CMPDIRS_DONTSHOWNOTEAG : IDS_DONTSHOWAGAIN);
            spec.hint = spec.checkText.find(L'\t') != std::wstring::npos;
            spec.checked = false;
            const bool ignored = s.ignoreDstShifts;
            QtSallyMessageBox::Start(*spec_.catalog, spec, QtControls(), window(),
                                     [this, ignored](int, bool checked) {
                                         (ignored ? configConfirmations_.dstShiftsIgnored : configConfirmations_.dstShiftsOccured) = !checked;
                                     },
                                     [this](const QPoint& at, const std::wstring& text) {
                                         if (showHint_)
                                             showHint_(this, at, text);
                                     });
            return;
        }
        if (result.identical)
            QtMessageBox::Start(Text(IDS_COMPAREDIRSTITLE), verdict, QtSystemIcon::Asterisk, QtControls(), window());
    }
}

void QtMainClient::MakeFileList(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (modalRename_ || build_ || listers_[panel] == nullptr || livePaths_[panel].empty() || spec_.catalog == nullptr ||
        QtFileListDialog::Template(*spec_.catalog) == nullptr)
        return;
    bool inTree = false;
    const auto tree = TreeItem(panel, CM_FILELIST, inTree);
    if (inTree && !tree)
        return;
    std::vector<int> rows;
    for (int i = 0; !inTree && i < model.RowCount(); i++)
        if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
            rows.push_back(i);
    if (!inTree && rows.empty())
    {
        const int caret = box->Caret();
        if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
            return;
        rows.push_back(caret);
    }
    CancelPanelsUI();
    if (!inTree)
        StoreOldSelection(panel);
    std::vector<PaneFileListItem> items;
    for (int row : rows)
    {
        const PaneRowValue& r = model.Row(row);
        PaneFileListItem item;
        item.name = r.name;
        item.dir = r.kind != PaneRowKind::File;
        item.size = r.size;
        item.sizeValid = r.sizeValid;
        item.lastWrite = r.lastWrite;
        item.attributes = r.attributes;
        item.dosName = r.dosName;
        items.push_back(std::move(item));
    }
    if (tree)
    {
        PaneFileListItem item;
        item.name = tree->names.front();
        item.dir = true;
        item.lastWrite = tree->lastWrite;
        item.attributes = tree->attributes;
        items.push_back(std::move(item));
    }
    constexpr PathFlavor flavor = NativePathFlavor();
    const std::wstring folder = tree ? tree->parent : livePaths_[panel];
    QtFileListContext context;
    context.showError = [this](const std::wstring& title, const std::wstring& text) {
        QtMessageBox::Start(title, text, QtSystemIcon::Exclamation, QtControls(), window());
    };
    context.askYesNo = [this](const std::wstring& title, const std::wstring& text, std::function<void(bool)> answered) {
        QtMessageBox::Start(title, text, QtSystemIcon::Question, QtControls(), window(),
                            [answered](int r) { answered(r == 6); }, QtMessageBoxButtons::YesNo);
    };
    context.showHint = [this](const QPoint& at, const std::wstring& text) {
        if (showHint_)
            showHint_(this, at, text);
    };
    context.openMenu = [this](const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen) {
        if (openMenu_)
            openMenu_(rows, QPoint(button.right() + 1, button.top()), std::move(chosen));
    };
    const bool disk = !archive_[panel] && !pluginFs_[panel];
    context.fullName = [folder, flavor, disk](std::wstring& name, std::uint32_t& error) {
        const int e = PathFullName(flavor, name, disk ? folder.c_str() : nullptr, nullptr, nullptr, false, {});
        error = static_cast<std::uint32_t>(e);
        return e == 0;
    };
    context.attributes = [](const std::wstring& path) { return QtPlatformFileSystem().GetFileAttributes(path.c_str()); };
    context.browse = [this](const std::wstring& name, std::function<void(const std::wstring&)> chosen) {
        const QStringList parts = QString::fromStdWString(Text(IDS_ALLFILTER)).split(QLatin1Char('|'));
        QString filter = parts.value(0);
        if (!filter.contains(QLatin1Char('(')))
            filter += QStringLiteral(" (") + parts.value(1) + QLatin1Char(')');
        auto* chooser = new QFileDialog(window(), QString(), QFileInfo(QString::fromStdWString(name)).absolutePath());
        QtFitFileDialogColumns(chooser);
        chooser->setObjectName(QStringLiteral("fileListBrowse"));
        chooser->setAttribute(Qt::WA_DeleteOnClose);
        chooser->setAcceptMode(QFileDialog::AcceptSave);
        chooser->setFileMode(QFileDialog::AnyFile);
        chooser->setOption(QFileDialog::DontConfirmOverwrite);
        chooser->setNameFilter(filter);
        chooser->selectFile(QFileInfo(QString::fromStdWString(name)).fileName());
        QObject::connect(chooser, &QFileDialog::fileSelected, this, [chosen](const QString& file) {
            chosen(QDir::toNativeSeparators(QFileInfo(file).absoluteFilePath()).toStdWString());
        });
        chooser->open();
    };
    auto* dialog = new QtFileListDialog(*spec_.catalog, fileList_, std::move(context), QtControls(), window());
    dialog->setObjectName("fileListDialog");
    dialog->Open([this, dialog, panel, folder, items, flavor](int answer) {
        dialog->deleteLater();
        if (answer != 1 || listers_[panel] == nullptr)
            return;
        fileList_ = dialog->Kept();
        const PaneFileListKept& kept = fileList_;
        PaneFileListContext c;
        c.flavor = flavor;
        c.panelPath = folder;
        c.fileNameFormat = configPanels_.fileNameFormat;
        const PaneCellFormats formats = QtPlatformCellFormats(spec_.dirColumnText, spec_.invalidDateText,
                                                              {spec_.datePicture, spec_.timePicture, spec_.amDesignator, spec_.pmDesignator});
        c.dirText = formats.dirText;
        c.invalidText = formats.invalidText;
        c.toLocal = formats.toLocal;
        c.date = formats.date;
        c.time = formats.time;
        std::wstring text;
        sally::unicode::WideVarError error;
        if (!PaneFileListText(kept.history.empty() ? std::wstring() : kept.history.front(), items, c, text, error))
            return;
        IFileSystem& fs = QtPlatformFileSystem();
        auto deselect = [this, panel]() {
            QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
            for (int i = 0; i < box->Model().RowCount(); i++)
                if (box->Selected(i))
                    box->SetRowSelected(i, false);
        };
        if (kept.destination == 0)
        {
            if (!text.empty())
                QGuiApplication::clipboard()->setText(QString::fromStdWString(NameEscapedBytesReplaced(text)));
            deselect();
            return;
        }
        std::wstring target;
        std::wstring nextFocus;
        if (kept.destination == 1)
        {
            static unsigned counter = 0;
            target = QDir::toNativeSeparators(QDir::tempPath()).toStdWString();
            target = PathJoin(flavor, target, L"MFL" + std::to_wstring(QCoreApplication::applicationPid() & 0xFFFF) + L"-" +
                                                  std::to_wstring(++counter) + L".tmp");
        }
        else
        {
            target = kept.fileName;
            if (const int e = PathFullName(flavor, target, folder.c_str(), &nextFocus, nullptr, false, {}); e != 0)
            {
                ShowError(IDS_ERRORTITLE, Text(static_cast<std::uint32_t>(e)));
                return;
            }
        }
        const bool append = kept.destination == 2 && kept.append;
        const bool existed = kept.destination == 2 && fs.GetFileAttributes(target.c_str()) != INVALID_FILE_ATTRIBUTES;
        HANDLE h = fs.CreateFile(target.c_str(), GENERIC_WRITE | GENERIC_READ, FILE_SHARE_READ, nullptr,
                                 append ? OPEN_ALWAYS : CREATE_ALWAYS, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE)
        {
            const std::uint32_t e = SalGetLastError();
            ShowError(IDS_ERRORTITLE, FormatValues(Text(IDS_FILEERRORFORMAT), {target, QtPlatformErrorText(e)}));
            return;
        }
        sally::filelist::OutputTransaction output(fs, h, append, existed);
        std::uint64_t pos = 0;
        bool bom = false;
        std::wstring failure;
        if (const FileResult prepared = output.Prepare(); !prepared.success)
            failure = QtPlatformErrorText(prepared.errorCode);
        else if (append)
        {
            FileResult read = fs.SeekHandle(h, 0, FILE_CURRENT, &pos);
            if (read.success && pos >= 3)
            {
                unsigned char head[3] = {};
                DWORD got = 0;
                read = fs.SeekHandle(h, 0, FILE_BEGIN, nullptr);
                if (read.success)
                    read = fs.ReadFromHandle(h, head, 3, &got);
                bom = read.success && got == 3 && head[0] == 0xEF && head[1] == 0xBB && head[2] == 0xBF;
                if (read.success)
                    read = fs.SeekHandle(h, static_cast<std::int64_t>(pos), FILE_BEGIN, nullptr);
            }
            if (!read.success)
                failure = QtPlatformErrorText(read.errorCode);
        }
        const auto beyondAscii = [](const std::wstring& s) {
            return std::any_of(s.begin(), s.end(), [](wchar_t c) { return c > 0x7F; });
        };
        std::string bytes;
        sally::file_list::TextEncoding encoding = sally::file_list::TextEncoding::LegacyAcp;
        Win32TextConversionResult encoded = sally::file_list::EncodeText(L"", bytes, encoding);
        if (NativePathFlavor() != PathFlavor::Windows && NameHasEscapedBytes(text))
        {
            NameEscapedBytesToUtf8(text, bytes, [&encoded, &encoding, &beyondAscii](const std::wstring& run, std::string& piece) {
                sally::file_list::TextEncoding e = sally::file_list::TextEncoding::LegacyAcp;
                encoded = sally::file_list::EncodeText(run, piece, e);
                if (e == sally::file_list::TextEncoding::Utf8 || beyondAscii(run))
                    encoding = sally::file_list::TextEncoding::Utf8;
                return encoded.Succeeded();
            });
        }
        else
        {
            encoded = bom ? Win32EncodeText(CP_UTF8, text, bytes) : sally::file_list::EncodeText(text, bytes, encoding);
            if (bom || (NativePathFlavor() != PathFlavor::Windows && beyondAscii(text)))
                encoding = sally::file_list::TextEncoding::Utf8;
        }
        if (!failure.empty())
            bytes.clear();
        else if (!encoded.Succeeded())
            failure = QtPlatformErrorText(encoded.Win32Error);
        else if (encoding == sally::file_list::TextEncoding::Utf8)
        {
            if (pos > 0 && !bom)
                failure = L"Cannot append Unicode file-list output to a non-Unicode file.";
            else if (pos == 0)
                bytes.insert(0, "\xEF\xBB\xBF");
        }
        if (failure.empty() && !bytes.empty())
        {
            DWORD written = 0;
            const FileResult w = fs.WriteToHandle(h, bytes.data(), static_cast<DWORD>(bytes.size()), &written);
            if (!w.success || written != bytes.size())
                failure = QtPlatformErrorText(w.success ? ERROR_DISK_FULL : w.errorCode);
        }
        if (failure.empty())
            if (const FileResult committed = output.Commit(); !committed.success)
                failure = QtPlatformErrorText(committed.errorCode);
        if (!failure.empty())
        {
            if (const FileResult restored = output.Rollback(); !restored.success)
                failure += L"\n\n" + target + L"\n" + QtPlatformErrorText(restored.errorCode);
        }
        fs.CloseFileHandle(h);
        if (!failure.empty())
        {
            if (output.MayDeleteFailedOutput())
                fs.DeleteFile(target.c_str());
            QtMessageBox::Start(Text(IDS_ERRORTITLE), failure, QtSystemIcon::Exclamation, QtControls(), window());
            return;
        }
        deselect();
        if (kept.destination == 1)
        {
            OpenInternalViewer(target, panel, Text(IDS_MAKEFILELIST_OUTPUT), target);
            return;
        }
        const std::wstring parent = PathParent(flavor, target).value_or(std::wstring());
        for (int side = 0; side < 2; side++)
            if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], parent))
            {
                if (side == panel && !nextFocus.empty())
                    (side == 0 ? left_ : right_)->ItemsBox()->SetNextFocusName(nextFocus);
                RefreshPanel(side);
            }
    });
}

}
