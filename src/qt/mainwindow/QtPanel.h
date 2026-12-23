// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;

#include "QtBottomToolBar.h"
#include "common/ui/HighlightRulesModel.h"
#include "QtCommandLine.h"
#include "QtDirectoryLine.h"
#include "QtHeaderLine.h"
#include "QtMainClientSpec.h"
#include "QtMainFrameSpec.h"
#include "QtPanelIconReader.h"
#include "QtPanelText.h"
#include "../platform/QtShellIcons.h"
#include "../platform/QtPluginHost.h"
#include "common/text/MaskGroup.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/FileListPalette.h"
#include "common/ui/IconPixels.h"
#include "common/ui/MainFramePalette.h"
#include "common/ui/PanelLayout.h"
#include "common/PaneQuickRename.h"
#include "common/PaneQuickSearch.h"
#include "../controls/QtEditLine.h"
#include "common/PaneSelection.h"
#include "common/PaneViewport.h"
#include "common/PaneGrid.h"
#include "common/PaneAutoScroll.h"
#include "common/PaneRefresh.h"
#include "qt/pane/QtPaneModel.h"

#include <algorithm>
#include <vector>

#include <QColor>
#include <functional>
#include <memory>
#include <optional>
#include "common/PaneColumnText.h"

#include <QWidget>

class QKeyEvent;
class QPaintEvent;
class QTimer;
class QResizeEvent;

namespace sally::qt
{
struct QtPanelColors
{
    QColor frameShadow;
    QColor frameHighlight;
    QColor frameCorner;
    QColor dialogFace;
    QtDirectoryLineColors directoryLine;
    QtHeaderLineColors headerLine;
    FileListColors fileList;
    QColor bottomBarFace;
    int vScrollWidth = 17;
    int hScrollHeight = 17;
    unsigned wheelScrollChars = 3;
    QtMenuFontSpec envFont;
    QtMenuFontSpec panelFont;
    bool iconTincture = true;
    SalIconPixels folderIcon;
    SalIconPixels upDirIcon;
    SalIconPixels folderIcon32;
    SalIconPixels upDirIcon32;
    SalIconPixels folderIcon48;
    SalIconPixels upDirIcon48;
    SalIconPixels fileIcon, fileIcon32, fileIcon48;
    SalIconPixels shortcutOverlay, sharedOverlay, offlineOverlay;
    SalIconPixels shortcutOverlay32, sharedOverlay32, offlineOverlay32;
    SalIconPixels shortcutOverlay48, sharedOverlay48, offlineOverlay48;
    QtBottomBarColors bottomBar;
    QtCommandLineColors commandLine;

    static QtPanelColors For(const MainFramePaletteColors& system, const MainFramePaletteColors& dark, bool darkTheme);
};

class QtPanelItemsBox;
class QtPanelTabStrip;
class QtFolderTreePane;
class QtSyncErrorPane;

class QtQuickRenameEdit final : public QWidget
{
public:
    QtQuickRenameEdit(QtPanelItemsBox& box, const QtGdiText& font);
    void Start(const std::wstring& text, int selectionEnd);
    const std::wstring& Text() const { return line_.Text(); }
    QtEditLine& Line() { return line_; }
    void Layout();

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void Publish();
    QtPanelItemsBox& box_;
    const QtGdiText& font_;
    QtEditLine line_;
    int leftMargin_ = 2, rightMargin_ = 0;
    int inset_ = 2, top_ = 2;
};

class QtPanelItemsBox final : public QWidget, public SalAccessibleProvider
{
public:
    QtPanelItemsBox(const QtPanelColors& colors, const QtAccessibleNames& names, QWidget* parent);
    QtHeaderLine* HeaderLine() const { return header_; }
    bool ColumnFixed(int index) const;
    bool SmartModeChecked() const;
    void ToggleAutomaticWidth(int index);
    void ToggleSmartMode();
    void SetColumns(const QtHeaderColumns& columns);
    void SetGeneration(std::shared_ptr<const QtPaneGeneration> generation, bool focusFirstNew = false);
    void IconsChanged();
    void SetViewTemplate(int index);
    void SetViewTemplates(std::shared_ptr<ViewTemplates> views, bool leftPanel,
                          const std::array<std::wstring, ViewStandardColumnsCount>& labels);
    void ReloadViewColumns();
    void ViewTemplatesChanged();
    void ViewTemplateMoved(int index) { template_ = index; }
    int ViewTemplate() const { return template_; }
    bool BriefView() const { return brief_; }
    bool IconsView() const { return icons_; }
    bool DetailedView() const { return !brief_ && !icons_; }
    bool ThumbnailsView() const { return thumbs_; }
    void SetThumbnailSize(int size);
    int ThumbnailSize() const { return thumbnailSize_; }
    void SetThumbnailSizeAsked(std::function<void(int size)> asked) { thumbnailSizeAsked_ = std::move(asked); }
    void SetThumbnailLoaders(std::function<bool(const std::wstring& name)> loader, QtPanelIconReader::ReadThumbnail make);
    void SetNextFocusName(const std::wstring& name) { nextFocusName_ = name; }
    void SetCutNames(std::vector<std::wstring> names)
    {
        cutNames_ = std::move(names);
        update();
    }
    bool CutToClip(const std::wstring& name) const
    {
        return std::find(cutNames_.begin(), cutNames_.end(), name) != cutNames_.end();
    }
    void FocusName(const std::wstring& name);
    void SetHighlightRules(const std::vector<sally::colors::HighlightRule>& rules, bool dark);
    void ExpectFolder(const std::wstring& path, const std::wstring& focusName, int focusIndex, int top);
    void SetOpened(std::function<void(int row)> opened) { opened_ = std::move(opened); }
    void SetEmptyPressed(std::function<void()> pressed) { emptyPressed_ = std::move(pressed); }
    void SetPropertiesAsked(std::function<void()> asked) { propertiesAsked_ = std::move(asked); }
    int TopIndex() const { return top_; }
    void SetHeld(bool held);
    const QtPaneModel& Model() const { return model_; }
    void SetSort(const PaneSortOptions& sort);
    void ChangeSortType(CSortType type, bool reverse = true);
    void SetSortChanged(std::function<void(const PaneSortOptions&)> changed) { sortChanged_ = std::move(changed); }
    const PaneSortOptions& Sort() const { return sort_; }

    int Caret() const { return caret_; }
    bool Selected(int row) const { return row >= 0 && row < static_cast<int>(selected_.size()) && selected_[static_cast<size_t>(row)] != 0; }
    int SelectedCount() const { return selectedCount_; }
    void SetRowSelected(int row, bool selected);
    bool SelectionKey(int key, Qt::KeyboardModifiers modifiers);
    bool QuickSearchKey(QKeyEvent* event);
    void EndQuickSearch();
    bool QuickSearching() const { return quickSearch_; }
    bool QuickSearchTyped(const std::wstring& typed);
    void SetRedirectAvailable(std::function<bool()> available) { redirectAvailable_ = std::move(available); }
    void SetRedirectTyping(std::function<void(const std::wstring&)> redirect) { redirectTyping_ = std::move(redirect); }
    bool RedirectTyped(const std::wstring& typed, bool ctrl, bool alt);
    using RenameDone = std::function<void(bool close)>;
    void SetQuickRename(std::function<void(int row, const std::wstring& typed, RenameDone done)> commit,
                        std::function<bool()> renames, std::function<void(bool)> editing);
    bool QuickRenaming() const { return renameEdit_ != nullptr; }
    bool CommitQuickRename();
    void CancelQuickRename();
    void KillQuickRenameTimer();
    void BeginQuickRename(int row);
    void SetRenameElsewhere(std::function<bool(int row)> elsewhere) { renameElsewhere_ = std::move(elsewhere); }
    std::function<bool(int row)> renameElsewhere_;
    void SetQuickRenameSelectAll(bool all) { renameSelectAll_ = all; }
    void SetPrimaryContextMenu(bool primary) { primaryContextMenu_ = primary; }
    void SetContextMenuRequested(std::function<void(int row, const QPoint& global)> requested)
    {
        contextMenuRequested_ = std::move(requested);
    }
    void SetIncludeDirs(bool include) { includeDirs_ = include; }
    void SetPressedForRename(std::function<bool()> pressed) { pressedForRename_ = std::move(pressed); }
    void AdjustQuickRename();
    bool SelectByMask(bool select, const MaskGroup& mask, const MaskFolds& folds);
    std::vector<std::pair<bool, std::wstring>> SelectedNames() const;
    void ApplySelection(const std::function<bool(bool directory, const std::wstring& name, bool selected)>& wanted);
    void ShiftPressed();
    void SetSelectionChanged(std::function<void()> changed) { selectionChanged_ = std::move(changed); }
    using FolderCounted = std::function<void(std::optional<std::uint64_t> size)>;
    void SetCountFolder(std::function<void(const std::wstring& name, FolderCounted counted)> count)
    {
        countFolder_ = std::move(count);
    }
    void SetFolderSize(const std::wstring& name, std::uint64_t size);
    void SetFolderSizes(const std::vector<std::pair<std::wstring, std::uint64_t>>& sizes);
    int FolderRow(const std::wstring& name) const;
    void SetPressed(std::function<void()> pressed) { pressed_ = std::move(pressed); }
    void SetDragStart(std::function<void(Qt::MouseButton button)> start) { dragStart_ = std::move(start); }
    void SetDragDelay(bool useMinTime, int minTimeMs)
    {
        dragUseMinTime_ = useMinTime;
        dragMinTime_ = minTimeMs;
    }
    void SetDropHooks(std::function<void(QDropEvent* event, int row, bool drop)> over, std::function<void()> left)
    {
        dropOver_ = std::move(over);
        dropLeft_ = std::move(left);
        setAcceptDrops(true);
    }
    void SetDropTarget(int row);
    int DropTarget() const { return dropTarget_; }
    void EndDrag();
    std::wstring SelectionSummary() const;
    QPoint ContextMenuPoint() const;
    std::wstring CaretInformation(const std::wstring& noFilesFound,
                                  std::vector<sally::unicode::WideTextRange>* placements = nullptr) const;
    void SetThousandsSeparator(const std::wstring& thousands) { thousands_ = thousands; }
    void SetCellFormats(const PaneCellFormats& formats) { formats_ = std::make_shared<PaneCellFormats>(formats); }
    void SetFocusVisible(bool visible);
    void SetSingleClick(bool on);
    void SetNameFormat(int format);
    void SetInfoLineContent(const std::wstring& content);
    void SetNoItemsText(const std::wstring& text) { ownNoItems_ = text; }
    void SetFrameDotted(bool dotted);
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;
    bool AccessibleTextCaret(int index, std::wstring& text, int& offset, SalAccessibleRect& caret) const override;

    void SetStatusLineVisible(bool visible);
    void SetHeaderLineVisible(bool visible);
    bool HeaderLineVisible() const { return lines_.headerLine; }
    void SetAccessibleName(const std::wstring& name) { name_ = name; }
    SalAccessibleNode AccessibleSelf() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void resizeEvent(QResizeEvent* event) override;
    void PaintRows(QImage& image) const;
    PaneSelectionRows SelectionRows();
    void Refresh(std::shared_ptr<const QtPaneGeneration> generation, bool focusFirstNew);
    void Changed(const PaneSelectionChange& change);
    void MoveCaret(int row, bool partialOk = false);
    int RowAt(const QPoint& point) const;
    int EntireRows() const;
    int ItemWidth() const;
    int FilesWidth() const { return layout_.files.right - layout_.files.left; }
    int FilesHeight() const { return layout_.files.bottom - layout_.files.top; }
    void EnsureVisible(int row, bool partialOk);
    void ScrollRows(PaneScroll code, int pos = 0);
    void ScrollColumns(PaneScroll code, int pos = 0);
    void CorrectBoundaries();
    void UpdateScrollBars();
    int RowHeight() const;
    QPoint FilesPoint(const QPoint& point) const;
    QPoint BoxOffset() const;
    PaneAutoScrollView AutoScrollView() const;
    bool RowInBox(int row, const QRect& box) const;
    void BoxTo(const QPoint& point);

    QtPanelColors colors_;
    bool statusLineVisible_ = true;
    PanelLines lines_;
    std::wstring name_;
    QtHeaderLine* header_ = nullptr;
    class QtScrollBar* vBar_ = nullptr;
    class QtScrollBar* hBar_ = nullptr;
    QtAccessibleNames names_;
    QtPanelText text_;
    QtPaneModel model_;
    PaneSortOptions sort_;
    std::function<void(const PaneSortOptions&)> sortChanged_;
    QtHeaderColumns columns_;
    std::vector<int> widths_;
    std::vector<int> minWidths_;
    std::vector<bool> fixed_;
    bool smartMode_ = true;
    int fullName_ = 0, mostNames_ = 0;
    std::shared_ptr<PaneCellFormats> formats_;
    void MeasureColumns();
    void SmartNameOnResize();
    void DragColumn(int index, int width, bool done);
    void ColumnsChanged();
    std::vector<std::wstring> labels_;
    std::vector<int> standard_;
    std::shared_ptr<ViewTemplates> views_;
    bool leftPanel_ = true;
    std::array<std::wstring, ViewStandardColumnsCount> standardLabels_;
    int columnsTemplate_ = 2;
    void BuildTemplateColumns(int index);
    std::shared_ptr<const QtPluginPanelView> pluginView_;
    std::vector<QtPluginColumn> pluginColumns_;
    void ApplyPluginView();
    QtHeaderColumns PluginSetup(const QtHeaderColumns& header);
    void StoreTemplateColumns();
    bool ExtColumn() const;
    bool focusVisible_ = false;
    bool singleClick_ = false;
    int singleClickIndex_ = -1;
    int singleClickAnchor_ = -1;
    QPoint singleClickMoved_;
    QTimer* singleClickTimer_ = nullptr;
    std::wstring ShownName(const PaneRowValue& row) const;
    static constexpr int NameAsOnDisk = 4;
    int nameFormat_ = NameAsOnDisk;
    std::wstring infoLine_ = PaneInfoLineDefaultContent;
    std::wstring ownNoItems_;
    void LoadPluginIcons();
    bool pluginIconsTimed_ = false;
    void SetSingleClickIndex(int index, const QPoint& at);
    void leaveEvent(QEvent* event) override;
    bool frameDotted_ = false;
    void PaintFocusFrame(QPainter& painter, int x, int y, int w, int h, bool selected) const;
    FilesBoxLayout layout_;
    std::vector<unsigned char> selected_;
    int caret_ = 0;
    bool quickSearch_ = false;
    PaneQuickSearchState quickSearchState_;
    QTimer* caretBlink_ = nullptr;
    bool caretShown_ = true;
    PaneQuickSearchRows QuickSearchRows() const;
    void QuickSearchMoved(int row);
    void PublishQuickSearch();
    QRect QuickSearchCaretRect() const;
    std::function<void(int, const std::wstring&, RenameDone)> renameCommit_;
    bool renamePending_ = false;
    bool renameInCommit_ = false;
    int renameResult_ = -1;
    void RenameCommitted(bool close);
    std::function<bool()> pressedForRename_;
    std::function<bool()> renames_;
    std::function<void(const std::wstring&)> redirectTyping_;
    std::function<bool()> redirectAvailable_;
    bool includeDirs_ = false;
    bool primaryContextMenu_ = true;
    std::function<void(int, const QPoint&)> contextMenuRequested_;
    bool renameSelectAll_ = false;
    std::function<void(bool)> renameEditing_;
    bool renameClick_ = false;
    bool renameFocusedSince_ = false;
    QPoint renamePress_;
    QTimer* renameTimer_ = nullptr;
    PaneQuickRenameRect renameLabel_;
    QtQuickRenameEdit* renameEdit_ = nullptr;
    bool renameCloseEnabled_ = true;
    bool renameFocusWas_ = false;
    PaneQuickRenameRect LabelRect(int row) const;
    void EndQuickRename();
    int top_ = 0;
    int xOffset_ = 0;
    mutable int paintedMissingGlyphs_ = 0;
    mutable int paintedClippedCells_ = 0;
    mutable int paintedEllipsisCells_ = 0;
    int wheelAccumulator_ = 0;
    int hWheelAccumulator_ = 0;
    std::wstring nextFocusName_;
    std::vector<std::wstring> cutNames_;
    int selectedCount_ = 0;
    PaneShiftRange shiftRange_;
    bool shiftPolarity_ = true;
    bool dragSelecting_ = false;
    bool boxArmed_ = false;
    Qt::MouseButton dragArmed_ = Qt::NoButton;
    QPoint dragPress_;
    QPoint rightPress_;
    qint64 dragPressTime_ = 0;
    QTimer* dragRetry_ = nullptr;
    bool dragUseMinTime_ = true;
    int dragMinTime_ = 500;
    int dropTarget_ = -1;
    std::function<void(Qt::MouseButton)> dragStart_;
    std::function<void(QDropEvent*, int, bool)> dropOver_;
    std::function<void()> dropLeft_;
    void TryDrag(const QPoint& point);
    bool boxSelecting_ = false;
    QPoint boxAnchor_, boxPoint_;
    QTimer* autoScroll_ = nullptr;
    PaneAutoScrollTicks autoScrollTicks_;
    QPoint lastDragPoint_;
    void BeginAutoScroll(const QPoint& point);
    void EndAutoScroll();
    void AutoScrollTick();
    mutable QImage backBuffer_;
    mutable QImage areaBuffer_;
    mutable QImage columnBuffer_;
    void RightDragTo(const QPoint& point);
    QPoint pressPoint_;
    std::function<void()> selectionChanged_;
    std::function<void(const std::wstring&, FolderCounted)> countFolder_;
    std::function<void()> pressed_;
    std::function<void(int)> opened_;
    std::function<void()> emptyPressed_;
    std::function<void()> propertiesAsked_;
    struct Expected
    {
        std::wstring path, focusName;
        int focusIndex = -1, top = -1;
    };
    std::optional<Expected> expected_;
    bool held_ = false;
    std::vector<std::unique_ptr<QEvent>> heldMouse_;
    bool Hold(QEvent* event);
    std::wstring thousands_ = L",";
    struct RowIcon
    {
        QtPaneIconSource source = QtPaneIconSource::None;
        std::wstring typeKey;
        int entry = -1;
        int thumbnail = -1;
    };
    std::function<bool(const std::wstring&)> thumbnailLoader_;
    QtPanelIconReader::ReadThumbnail thumbnailMake_;
    std::unique_ptr<QtPanelIconReader> iconReader_;
    unsigned iconGeneration_ = 0;
    std::vector<RowIcon> rowIcons_;
    std::vector<int> entryRows_;
    std::vector<std::wstring> iconNames_;
    std::vector<int> iconReads_;
    int iconsTop_ = -1, iconsShown_ = -1;
    void StartIcons(bool refresh);
    void IconLoaded(unsigned generation, int entry);
    void TellVisibleIcons(bool force);
    bool brief_ = false;
    int briefWidth_ = 0, briefHeight_ = 0;
    PaneBriefMetrics BriefMetrics() const;
    void MeasureBrief();
    bool icons_ = false;
    bool tiles_ = false;
    bool thumbs_ = false;
    int thumbnailSize_ = 94;
    int thumbnailWheel_ = 0;
    int altWheelAccumulator_ = 0;
    std::function<void(int)> thumbnailSizeAsked_;
    int template_ = 2;
    int iconsWidth_ = 1, iconsHeight_ = 1;
    PaneGridMetrics GridMetrics() const;
    void MeasureIcons();
    int IconSize() const { return tiles_ || thumbs_ ? 48 : icons_ ? 32 : 16; }
    PaneIconsLabel IconsLabel(int row) const;
    void PaintIcons(QImage& area) const;
    void PaintThumbnails(QImage& area) const;
    bool RowThumbnail(int row, QImage& image) const;
    struct TilesItem
    {
        PaneTilesTexts texts;
        PaneTilesLine lines[3];
        int widthNeeded = 0;
        int count = 1;
    };
    TilesItem TilesTexts(int row) const;
    void PaintTiles(QImage& area) const;
    const SalIconPixels* GridOverlay(int row, std::uint32_t state) const;
    const SalIconPixels* ShellOverlay(int row, int size) const;
    void LayoutChildren();
    void PaintRowsInto(QImage& area, int from, int to, int nameWidth, bool cells) const;
    const FileListColors& RowColors(const PaneRowValue& row, FileListColors& ruled) const;
    std::shared_ptr<const sally::colors::HighlightMatcher> highlight_;
    bool highlightDark_ = false;
    void VisibleIconEntries(std::vector<int>& visible, std::vector<int>& surround);
    bool RowIconImage(int row, SalIconPixels& icon) const;
};

class QtPanel final : public QWidget, public SalAccessibleProvider
{
public:
    QtPanel(const QtPanelSpec& spec, const QtPanelColors& colors, const std::wstring& name,
            const QtAccessibleNames& names, QWidget* parent);
    SalAccessibleNode AccessibleSelf() const override
    {
        return AccessibleSurface(SalAccessibleRole::Pane, name_, {0, 0, width(), height()});
    }

    QtDirectoryLine* DirectoryLine() const { return directoryLine_; }
    QtPanelTabStrip* TabStrip() const { return tabStrip_; }
    QtFolderTreePane* TreePane() const { return tree_; }
    QtFolderTreePane* ShowTreePane();
    void HideTreePane();
    QtSyncErrorPane* SyncErrorPane() const { return syncError_; }
    QtSyncErrorPane* ShowSyncError();
    void HideSyncError();
    void RefreshTabStrip(bool alwaysShow);
    QtPanelItemsBox* ItemsBox() const { return items_; }
    QtInformationLine* StatusLine() const { return statusLine_; }
    void SetInformation(const std::wstring& text, bool assigned);
    void SetLiveInformation(const std::wstring& noFilesFound);
    PanelLines Lines() const;
    void SetLines(const PanelLines& lines);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void LayoutRows();

    QtPanelSpec spec_;
    QtPanelColors colors_;
    std::wstring name_;
    QtDirectoryLine* directoryLine_ = nullptr;
    QtPanelTabStrip* tabStrip_ = nullptr;
    QtFolderTreePane* tree_ = nullptr;
    QtSyncErrorPane* syncError_ = nullptr;
    QtPanelItemsBox* items_ = nullptr;
    QtInformationLine* statusLine_ = nullptr;
    std::wstring information_;
    bool informationAssigned_ = false;
    bool liveInformation_ = false;
    std::wstring noFilesFound_;
};
}
