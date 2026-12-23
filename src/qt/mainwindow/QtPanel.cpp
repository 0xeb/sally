// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPanel.h"
#include "QtPanelTabStrip.h"
#include "QtFolderTreePane.h"
#include "QtSyncErrorPane.h"
#include "../platform/QtDpiImage.h"
#include "../app/QtPerfMarks.h"
#include "common/ui/DialogLayout.h"
#include "common/ui/GdiRaster.h"
#include "../controls/QtControlPainter.h"
#include "../controls/QtScrollBar.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtShellIcons.h"
#include "common/IconReadOrder.h"
#include "common/PaneIcon.h"
#include "common/PathDisplayUtils.h"
#include "common/ui/DetailedColumnWidths.h"
#include "common/PaneInfoLine.h"
#include "common/PaneNavigation.h"

#include <QApplication>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <QPointer>
#include <algorithm>
#include <cwctype>
#include <map>
#include <set>
#include "common/PaneColumnText.h"
#include "common/text/PluralExpander.h"
#include <QMouseEvent>
#include <QCursor>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include "common/PaneDragDrop.h"
#include <QStyleHints>
#include <QWheelEvent>
#include <QPainter>
#include <QScopeGuard>
#include <QTimer>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QApplication>

#include "common/ui/FileListLayout.h"
#include "common/ui/IconBlend.h"
#include "../platform/QtIconOverlays.h"
#include "qt/accessibility/QtAccessible.h"
#include "qt/platform/QtSystemCaret.h"

namespace sally::qt
{
namespace
{
QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

void DrawRowIcon(QImage& image, int x, int y, const SalIconPixels& icon, SalRgb bk, const SalRgb* tint, bool ghost = false)
{
    const bool alpha = icon.HasAlpha();
    const qreal dpr = image.devicePixelRatio();
    const QSize bounds = LogicalImageSize(image);
    for (int row = 0; row < icon.size; row++)
    {
        if (y + row < 0 || y + row >= bounds.height())
            continue;
        QRgb* line = dpr <= 1.0 ? reinterpret_cast<QRgb*>(image.scanLine(y + row)) : nullptr;
        for (int col = 0; col < icon.size; col++)
        {
            if (x + col < 0 || x + col >= bounds.width())
                continue;
            const size_t i = static_cast<size_t>(row) * icon.size + col;
            const std::uint32_t p = icon.argb[i];
            const unsigned a = alpha ? p >> 24 : (icon.mask[i] != 0 ? 0 : 255);
            const unsigned r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            unsigned char out[3];
            if (tint != nullptr || ghost)
            {
                const bool tinted = tint != nullptr;
                out[0] = sally::ui::IconBlendTinted(r, a, bk.R, tinted, tinted ? tint->R : 0);
                out[1] = sally::ui::IconBlendTinted(g, a, bk.G, tinted, tinted ? tint->G : 0);
                out[2] = sally::ui::IconBlendTinted(b, a, bk.B, tinted, tinted ? tint->B : 0);
            }
            else
            {
                out[0] = sally::ui::IconBlendNormal(r, a, bk.R);
                out[1] = sally::ui::IconBlendNormal(g, a, bk.G);
                out[2] = sally::ui::IconBlendNormal(b, a, bk.B);
            }
            const QRgb rgb = qRgb(out[0], out[1], out[2]);
            if (line != nullptr)
                line[x + col] = rgb;
            else
                SetLogicalPixel(image, x + col, y + row, rgb);
        }
    }
}

void DrawRowOverlay(QImage& image, int x, int y, const SalIconPixels& icon)
{
    const bool alpha = icon.HasAlpha();
    const qreal dpr = image.devicePixelRatio();
    const QSize bounds = LogicalImageSize(image);
    for (int row = 0; row < icon.size; row++)
    {
        if (y + row < 0 || y + row >= bounds.height())
            continue;
        QRgb* line = dpr <= 1.0 ? reinterpret_cast<QRgb*>(image.scanLine(y + row)) : nullptr;
        for (int col = 0; col < icon.size; col++)
        {
            if (x + col < 0 || x + col >= bounds.width())
                continue;
            const size_t i = static_cast<size_t>(row) * icon.size + col;
            const std::uint32_t p = icon.argb[i];
            if (!alpha)
            {
                if (icon.mask[i] == 0)
                {
                    const QRgb rgb = qRgb((p >> 16) & 255, (p >> 8) & 255, p & 255);
                    if (line != nullptr)
                        line[x + col] = rgb;
                    else
                        SetLogicalPixel(image, x + col, y + row, rgb);
                }
                continue;
            }
            const unsigned a = p >> 24;
            if (a == 0)
                continue;
            const QRgb below = line != nullptr ? line[x + col] : LogicalPixel(image, x + col, y + row);
            const QRgb blended = qRgb(sally::ui::IconBlendOver((p >> 16) & 255, a, qRed(below)),
                                      sally::ui::IconBlendOver((p >> 8) & 255, a, qGreen(below)),
                                      sally::ui::IconBlendOver(p & 255, a, qBlue(below)));
            if (line != nullptr)
                line[x + col] = blended;
            else
                SetLogicalPixel(image, x + col, y + row, blended);
        }
    }
}
}

QtPanelColors QtPanelColors::For(const MainFramePaletteColors& system, const MainFramePaletteColors& dark,
                                 bool darkTheme)
{
    QtPanelColors colors;
    colors.frameShadow = ToQColor(darkTheme ? dark.LineDark : system.LineDark);
    colors.frameHighlight = ToQColor(darkTheme ? dark.Border : system.LineLight);
    colors.frameCorner = colors.frameShadow;
    colors.dialogFace = ToQColor(system.Fill);
    return colors;
}

QtPanelItemsBox::QtPanelItemsBox(const QtPanelColors& colors, const QtAccessibleNames& names, QWidget* parent)
    : QWidget(parent),
      colors_(colors),
      names_(names),
      text_(colors.panelFont)
{
    header_ = new QtHeaderLine(colors.headerLine, colors.panelFont, names, this);
    header_->dpiChanged=[this]{
        if(columns_.columns.size()!=minWidths_.size()) return;
        for(size_t i=0;i<minWidths_.size();++i)
        {
            minWidths_[i]=header_->MinimumWidth(columns_.columns[i],columns_.extLabel);
            widths_[i]=std::max(widths_[i],minWidths_[i]);
        }
        header_->SetColumns(HeaderColumnsSortedBy(columns_,sort_.type,sort_.reverse));
        MeasureColumns();
        ColumnsChanged();
    };
    header_->setObjectName("header");
    model_.SetPluginText([this](int row, int column) {
        if (pluginView_ == nullptr || column < 0 || static_cast<size_t>(column) >= pluginColumns_.size())
            return std::wstring();
        const PaneRowValue& r = model_.Row(row);
        return pluginView_->Text(pluginColumns_[static_cast<size_t>(column)], r.name, r.kind != PaneRowKind::File,
                                 r.kind == PaneRowKind::UpDir);
    });
    header_->SetDragged([this](int index, int width, bool done) { DragColumn(index, width, done); });
    header_->SetSortClicked([this](int index, bool ext) {
        if (index < 0 || index >= static_cast<int>(columns_.columns.size()) ||
            (!ext && columns_.columns[static_cast<size_t>(index)].sortType < 0))
            return;
        ChangeSortType(ext ? stExtension : static_cast<CSortType>(columns_.columns[static_cast<size_t>(index)].sortType));
    });
    vBar_ = new QtScrollBar(true, this);
    vBar_->setObjectName("vScrollBar");
    vBar_->SetMetrics(colors.vScrollWidth, ScrollBarMinThumb96);
    vBar_->SetScrolled([this](PaneScroll code, int pos) { ScrollRows(code, pos); });
    hBar_ = new QtScrollBar(false, this);
    hBar_->setObjectName("hScrollBar");
    hBar_->SetMetrics(colors.vScrollWidth, ScrollBarMinThumb96);
    hBar_->SetScrolled([this](PaneScroll code, int pos) { ScrollColumns(code, pos); });
}

void QtPanelItemsBox::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    EndQuickSearch();
    CancelQuickRename();
    LayoutChildren();
}

void QtPanelItemsBox::LayoutChildren()
{
    const bool detailed = !brief_ && !icons_;
    const bool header = PanelHeaderLineShown(lines_, detailed);
    const FilesBoxLayout l = ComputeFilesBoxLayout(width() - 2, height() - 2, header_->FontHeight(), !icons_,
                                                   colors_.hScrollHeight, !brief_, colors_.vScrollWidth, header);
    layout_ = l;
    header_->setVisible(header);
    vBar_->setVisible(!brief_);
    hBar_->setVisible(!icons_);
    header_->setGeometry(1 + l.header.left, 1 + l.header.top, l.header.right - l.header.left,
                         l.header.bottom - l.header.top);
    if (detailed)
        SmartNameOnResize();
    vBar_->setGeometry(1 + l.vScroll.left, 1 + l.vScroll.top, l.vScroll.right - l.vScroll.left,
                       l.vScroll.bottom - l.vScroll.top);
    hBar_->setGeometry(1 + l.bottomBar.left, 1 + l.bottomBar.top,
                       std::max(0, l.bottomBar.right - l.bottomBar.left - (brief_ ? 0 : colors_.vScrollWidth)),
                       l.bottomBar.bottom - l.bottomBar.top);
    CorrectBoundaries();
    UpdateScrollBars();
}

PaneBriefMetrics QtPanelItemsBox::BriefMetrics() const
{
    return PaneBriefLayout(model_.RowCount(), FilesWidth(), FilesHeight(), std::max(1, briefWidth_), RowHeight());
}

void QtPanelItemsBox::MeasureBrief()
{
    int widest = 0;
    for (int i = 0; i < model_.RowCount(); i++)
        widest = std::max(widest, text_.PlainWidth(ShownName(model_.Row(i))));
    PaneBriefItemSize(widest, model_.RowCount() > 0 ? text_.Metrics().height : 0, 16, briefWidth_, briefHeight_);
}

PaneGridMetrics QtPanelItemsBox::GridMetrics() const
{
    return PaneGridLayout(model_.RowCount(), FilesWidth(), FilesHeight(), iconsWidth_, iconsHeight_);
}

void QtPanelItemsBox::MeasureIcons()
{
    if (thumbs_)
        PaneThumbnailsItemSize(thumbnailSize_, PaneThumbnailSpacingHorz, 43, iconsWidth_, iconsHeight_);
    else if (tiles_)
        PaneTilesItemSize(48, 8, text_.Metrics().height, iconsWidth_, iconsHeight_);
    else
        PaneIconsItemSize(32, 43, 43, iconsWidth_, iconsHeight_);
}

QtPanelItemsBox::TilesItem QtPanelItemsBox::TilesTexts(int row) const
{
    TilesItem t;
    const PaneRowValue& value = model_.Row(row);
    if (formats_ != nullptr)
        t.texts = PaneTilesDiskTexts(value.kind, ShownName(value), value.sizeValid, value.size, value.lastWrite, *formats_);
    else
        t.texts.name = value.name;
    const int maxWidth = PaneTilesMaxTextWidth(iconsWidth_, 48);
    const int ellipsis = text_.PlainWidth(L"...");
    const std::wstring* lines[3] = {&t.texts.name, &t.texts.size, &t.texts.dateTime};
    for (int i = 0; i < 3; i++)
        t.lines[i] = PaneTilesFitLine(text_.CumulativeWidths(*lines[i]), maxWidth, ellipsis, t.widthNeeded);
    t.count = 1 + (t.texts.size.empty() ? 0 : 1) + (t.texts.dateTime.empty() ? 0 : 1);
    return t;
}

void QtPanelItemsBox::SetViewTemplates(std::shared_ptr<ViewTemplates> views, bool leftPanel,
                                       const std::array<std::wstring, ViewStandardColumnsCount>& labels)
{
    views_ = std::move(views);
    leftPanel_ = leftPanel;
    standardLabels_ = labels;
}

void QtPanelItemsBox::BuildTemplateColumns(int index)
{
    if (views_ == nullptr || !ViewTemplates::InRange(index))
        return;
    const ::ViewTemplate& t = views_->items[static_cast<size_t>(index)];
    constexpr int sortTypes[ViewStandardColumnsCount] = {stName, stExtension, -1, stSize, -1, stTime, stTime, stAttr, -1};
    QtHeaderColumns header;
    header.extLabel = columns_.extLabel;
    for (int s : ViewTemplateShownColumns(t.flags, false))
    {
        QtHeaderColumns::Column c;
        c.label = standardLabels_[static_cast<size_t>(s)];
        c.standard = s;
        c.fixedWidth = t.Fixed(s, leftPanel_);
        c.width = c.fixedWidth ? static_cast<int>(t.Width(s, leftPanel_)) : 0;
        c.sortable = sortTypes[s] >= 0;
        c.sortType = sortTypes[s];
        c.extInside = s == ViewColumnName && (t.flags & ViewShowExtension) == 0;
        header.columns.push_back(c);
    }
    columnsTemplate_ = index;
    smartMode_ = t.SmartMode(leftPanel_);
    pluginColumns_.clear();
    if (pluginView_ != nullptr)
        header = PluginSetup(header);
    SetColumns(header);
    header_->SetColumns(HeaderColumnsSortedBy(columns_, sort_.type, sort_.reverse));
}

QtHeaderColumns QtPanelItemsBox::PluginSetup(const QtHeaderColumns& header)
{
    std::vector<QtPluginColumn> given;
    for (const QtHeaderColumns::Column& c : header.columns)
    {
        QtPluginColumn p;
        p.standard = c.standard;
        p.name = c.label;
        p.width = c.width;
        p.fixedWidth = c.fixedWidth;
        p.sortable = c.sortable;
        given.push_back(std::move(p));
    }
    const std::vector<QtPluginColumn> set = pluginView_->Setup(leftPanel_, DetailedView(), given);
    QtHeaderColumns out;
    out.extLabel = header.extLabel;
    for (const QtPluginColumn& p : set)
    {
        if (p.standard >= 0)
        {
            for (const QtHeaderColumns::Column& c : header.columns)
                if (c.standard == p.standard)
                    out.columns.push_back(c);
            if (out.columns.empty() || out.columns.back().standard != p.standard)
            {
                QtHeaderColumns::Column c;
                c.standard = p.standard;
                c.label = p.standard < ViewStandardColumnsCount ? standardLabels_[static_cast<size_t>(p.standard)] : p.name;
                c.fixedWidth = p.fixedWidth;
                c.width = p.fixedWidth ? p.width : 0;
                c.sortable = false;
                out.columns.push_back(c);
            }
            continue;
        }
        QtHeaderColumns::Column c;
        c.label = p.name;
        c.standard = PanePluginColumnBase + static_cast<int>(pluginColumns_.size());
        c.fixedWidth = p.fixedWidth;
        c.width = p.fixedWidth ? p.width : 0;
        c.sortable = false;
        out.columns.push_back(c);
        pluginColumns_.push_back(p);
    }
    if (out.columns.empty() || out.columns.front().standard != ViewColumnName)
        return header;
    return out;
}

void QtPanelItemsBox::ApplyPluginView()
{
    const std::shared_ptr<const QtPluginPanelView>& view = model_.Generation().pluginView;
    if (view == pluginView_)
        return;
    const bool had = pluginView_ != nullptr || !pluginColumns_.empty();
    pluginView_ = view;
    if (view != nullptr || had)
        BuildTemplateColumns(DetailedView() ? template_ : columnsTemplate_);
}

void QtPanelItemsBox::StoreTemplateColumns()
{
    if (views_ == nullptr || !ViewTemplates::InRange(columnsTemplate_) || !DetailedView())
        return;
    ::ViewTemplate& t = views_->items[static_cast<size_t>(columnsTemplate_)];
    for (size_t i = 0; i < standard_.size() && i < widths_.size() && i < fixed_.size(); i++)
        if (standard_[i] >= PanePluginColumnBase)
        {
            QtPluginColumn& p = pluginColumns_[static_cast<size_t>(standard_[i] - PanePluginColumnBase)];
            if (pluginView_ != nullptr && (p.fixedWidth != fixed_[i] || (fixed_[i] && p.width != widths_[i])))
            {
                pluginView_->WidthChanged(leftPanel_, p, widths_[i], fixed_[i]);
                p.fixedWidth = fixed_[i];
                p.width = fixed_[i] ? widths_[i] : p.width;
            }
        }
        else if (standard_[i] >= 0)
            t.SetColumn(standard_[i], leftPanel_,
                        fixed_[i] ? static_cast<unsigned>(widths_[i]) : t.Width(standard_[i], leftPanel_), fixed_[i]);
    t.SetSmartMode(leftPanel_, smartMode_);
}

void QtPanelItemsBox::ReloadViewColumns()
{
    BuildTemplateColumns(DetailedView() ? template_ : columnsTemplate_);
    MeasureColumns();
    ColumnsChanged();
    UpdateScrollBars();
}

void QtPanelItemsBox::ViewTemplatesChanged()
{
    if (views_ == nullptr)
        return;
    const int index = views_->Chosen(template_);
    if (index < 0)
        return;
    columnsTemplate_ = -1;
    SetViewTemplate(index);
    if (DetailedView() && columnsTemplate_ < 0)
        ReloadViewColumns();
}

bool QtPanelItemsBox::ExtColumn() const
{
    return standard_.size() >= 2 && standard_[1] == ViewColumnExt;
}

PaneIconsLabel QtPanelItemsBox::IconsLabel(int row) const
{
    const std::wstring name = ShownName(model_.Row(row));
    return PaneIconsSplitName(name.c_str(), text_.CumulativeWidths(name), iconsWidth_ - 4 - 1, text_.PlainWidth(L"..."));
}

void QtPanelItemsBox::SetViewTemplate(int index)
{
    if (views_ != nullptr ? !views_->IsValid(index) : index < 1 || index >= ViewTemplateCount)
        return;
    template_ = index;
    setProperty("viewTemplate", index);
    setProperty("thumbnailSize", thumbnailSize_);
    const bool brief = index == 1, icons = index == 3 || index == 4 || index == 5, tiles = index == 5, thumbs = index == 4;
    const bool columns = !brief && !icons && index != columnsTemplate_;
    if (brief == brief_ && icons == icons_ && tiles == tiles_ && thumbs == thumbs_ && !columns)
        return;
    const bool iconSize = icons != icons_ || tiles != tiles_ || thumbs != thumbs_;
    EndQuickSearch();
    CancelQuickRename();
    brief_ = brief;
    icons_ = icons;
    tiles_ = tiles;
    thumbs_ = thumbs;
    xOffset_ = 0;
    header_->SetXOffset(0);
    if (columns)
        BuildTemplateColumns(index);
    MeasureColumns();
    LayoutChildren();
    if (brief_)
        top_ = PaneBriefEnsureVisibleTop(PaneBriefSnapTop(top_, BriefMetrics().entireItemsInColumn), caret_, BriefMetrics(),
                                         briefWidth_, FilesWidth(), false);
    else if (icons_)
        top_ = PaneGridEnsureVisibleTop(top_, std::max(0, caret_), GridMetrics().columns, iconsHeight_, FilesHeight(), false);
    else
        top_ = PaneEnsureVisibleTop(top_, caret_, EntireRows(), RowHeight(), FilesHeight(), false);
    CorrectBoundaries();
    UpdateScrollBars();
    if (iconSize)
        StartIcons(false);
    TellVisibleIcons(true);
    update();
}

int QtPanelItemsBox::EntireRows() const
{
    return PaneEntireRows(FilesHeight(), RowHeight());
}

int QtPanelItemsBox::ItemWidth() const
{
    if (brief_)
        return briefWidth_;
    if (icons_)
        return iconsWidth_;
    int width = 0;
    for (int w : widths_)
        width += w;
    return width;
}

void QtPanelItemsBox::EnsureVisible(int row, bool partialOk)
{
    if (row < 0 || row >= model_.RowCount())
        return;
    const int top = brief_   ? PaneBriefEnsureVisibleTop(top_, row, BriefMetrics(), briefWidth_, FilesWidth(), partialOk)
                    : icons_ ? PaneGridEnsureVisibleTop(top_, row, GridMetrics().columns, iconsHeight_, FilesHeight(), partialOk)
                             : PaneEnsureVisibleTop(top_, row, EntireRows(), RowHeight(), FilesHeight(), partialOk);
    if (top != top_)
    {
        top_ = top;
        update();
    }
}

void QtPanelItemsBox::ScrollRows(PaneScroll code, int pos)
{
    if (brief_)
        return;
    const int top = icons_ ? PaneGridScrollTop(top_, GridMetrics(), iconsHeight_, FilesHeight(), code, pos)
                           : PaneVScrollTop(top_, model_.RowCount(), EntireRows(), code, pos);
    if (top != top_)
    {
        EndQuickSearch();
        CancelQuickRename();
        top_ = top;
        update();
    }
}

void QtPanelItemsBox::ScrollColumns(PaneScroll code, int pos)
{
    if (icons_)
        return;
    if (brief_)
    {
        const int top = PaneBriefScrollTop(top_, BriefMetrics(), code, pos);
        if (top != top_)
        {
            EndQuickSearch();
            CancelQuickRename();
            top_ = top;
            update();
        }
        return;
    }
    const int x = PaneHScrollOffset(xOffset_, ItemWidth(), FilesWidth(), RowHeight(), code, pos);
    if (x != xOffset_)
    {
        EndQuickSearch();
        CancelQuickRename();
        xOffset_ = x;
        header_->SetXOffset(xOffset_);
        update();
    }
}

void QtPanelItemsBox::CorrectBoundaries()
{
    if (FilesWidth() <= 0 || FilesHeight() <= 0)
        return;
    if (brief_)
    {
        const PaneBriefMetrics m = BriefMetrics();
        const int top = model_.RowCount() == 0 ? 0
                        : PaneBriefCorrectTop(PaneBriefSnapTop(top_, m.entireItemsInColumn), model_.RowCount(), m,
                                              briefWidth_, FilesWidth());
        if (top != top_)
        {
            top_ = std::max(0, top);
            update();
        }
        return;
    }
    if (icons_)
    {
        const int top = PaneGridCorrectTop(top_, GridMetrics(), iconsHeight_, FilesHeight());
        if (top != top_)
        {
            top_ = top;
            update();
        }
        return;
    }
    int top = top_, x = xOffset_;
    PaneCorrectBoundaries(top, x, model_.RowCount(), EntireRows(), ItemWidth(), FilesWidth());
    if (top != top_ || x != xOffset_)
    {
        top_ = top;
        xOffset_ = x;
        header_->SetXOffset(xOffset_);
        update();
    }
}

void QtPanelItemsBox::UpdateScrollBars()
{
    if (FilesWidth() <= 0 || FilesHeight() <= 0)
    {
        vBar_->SetInfo(PaneVScrollInfo(top_, model_.RowCount(), PaneEntireRows(0, RowHeight())));
        hBar_->SetInfo(PaneHScrollInfo(0, 0, 0));
        return;
    }
    if (brief_)
    {
        hBar_->SetInfo(PaneBriefHScrollInfo(top_, BriefMetrics()));
        return;
    }
    if (icons_)
    {
        vBar_->SetInfo(PaneGridVScrollInfo(top_, GridMetrics(), iconsHeight_, FilesHeight()));
        return;
    }
    vBar_->SetInfo(PaneVScrollInfo(top_, model_.RowCount(), EntireRows()));
    hBar_->SetInfo(PaneHScrollInfo(xOffset_, ItemWidth(), FilesWidth()));
}

void QtPanelItemsBox::wheelEvent(QWheelEvent* event)
{
    event->accept();
    const int tilt = -event->angleDelta().x();
    if (tilt != 0 && (brief_ || !icons_))
    {
        const int page = brief_ ? 1 : FilesWidth() + 1;
        const int step = PaneSidewaysWheelScroll(!brief_, RowHeight(), colors_.wheelScrollChars, static_cast<std::uint32_t>(page));
        const int scrolled = PaneWheelLines(hWheelAccumulator_, tilt, step);
        if (scrolled != 0)
            ScrollColumns(PaneScroll::Position, (brief_ ? top_ / BriefMetrics().entireItemsInColumn : xOffset_) + scrolled);
    }
    const int delta = event->angleDelta().y();
    if (delta == 0)
        return;
    KillQuickRenameTimer();
    if (boxSelecting_)
        return;
    const Qt::KeyboardModifiers m = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
    const int lines = std::max(1, QGuiApplication::styleHints()->wheelScrollLines());
    if (m == Qt::AltModifier)
    {
        altWheelAccumulator_ += delta;
        const int views = altWheelAccumulator_ / 120;
        if (views != 0)
        {
            altWheelAccumulator_ -= views * 120;
            const int next = NextViewTemplate(template_, views < 0, false,
                                              [this](int i) { return views_ != nullptr && views_->Chosen(i) == i; });
            if (next != template_)
                SetViewTemplate(next);
        }
        return;
    }
    if (brief_ && (m == Qt::NoModifier || m == Qt::ShiftModifier))
    {
        const int scrolled = PaneWheelLines(wheelAccumulator_, delta, 1);
        if (scrolled != 0)
            ScrollColumns(PaneScroll::Position, top_ / BriefMetrics().entireItemsInColumn - scrolled);
        event->accept();
        return;
    }
    if (icons_)
    {
        if (thumbs_ && m == Qt::ControlModifier)
        {
            const int size = PaneThumbnailWheelSize(thumbnailSize_, thumbnailWheel_, delta);
            if (size != thumbnailSize_ && thumbnailSizeAsked_)
                thumbnailSizeAsked_(size);
        }
        if (m == Qt::NoModifier)
        {
            const int scrolled = PaneWheelLines(wheelAccumulator_, delta, std::max(1, iconsHeight_));
            if (scrolled != 0)
                ScrollRows(PaneScroll::Position, top_ - scrolled);
        }
        event->accept();
        return;
    }
    if (m == Qt::NoModifier)
    {
        const int scrolled = PaneWheelLines(wheelAccumulator_, delta, PaneDetailedWheelScroll(lines, EntireRows() + 1));
        if (scrolled != 0)
            ScrollRows(PaneScroll::Position, top_ - scrolled);
    }
    else if (m == Qt::ShiftModifier)
    {
        const int perNotch = std::max(1, std::min(RowHeight() * lines, FilesWidth() + 1));
        const int scrolled = PaneWheelLines(wheelAccumulator_, delta, perNotch);
        if (scrolled != 0)
            ScrollColumns(PaneScroll::Position, xOffset_ - scrolled);
    }
    event->accept();
}

void QtPanelItemsBox::SetGeneration(std::shared_ptr<const QtPaneGeneration> generation, bool focusFirstNew)
{
    setProperty("reads", property("reads").toInt() + 1);
    if (generation != nullptr)
        setProperty("rowCount", static_cast<int>(generation->rows.rows.size()));
    const std::shared_ptr<const QtPaneGeneration> old = model_.GenerationPointer();
    const bool changedTo = expected_ && generation != nullptr && expected_->path == generation->path;
    if (old != nullptr && generation != nullptr && !old->path.empty() && old->path == generation->path && !changedTo)
    {
        Refresh(std::move(generation), focusFirstNew);
        return;
    }
    EndQuickSearch();
    KillQuickRenameTimer();
    CancelQuickRename();
    model_.SetGeneration(std::move(generation));
    selected_.assign(static_cast<size_t>(model_.RowCount()), 0);
    selectedCount_ = 0;
    const int count = model_.RowCount();
    int focus = -1, suggestedTop = -1;
    if (expected_ && expected_->path == model_.Generation().path)
    {
        if (expected_->focusIndex >= 0 && expected_->focusIndex < count)
            focus = expected_->focusIndex;
        else if (!expected_->focusName.empty())
        {
            const MaskFolds folds = QtPlatformMaskFolds();
            focus = PaneFindNamedRow(
                expected_->focusName, count, [this](int i) { return model_.Row(i).name; },
                [folds](const std::wstring& a, const std::wstring& b) { return folds.compareNoCase(a.c_str(), b.c_str()) == 0; });
        }
        suggestedTop = expected_->top;
        expected_.reset();
    }
    caret_ = focus >= 0 ? focus : std::clamp(model_.Generation().focused, 0, std::max(0, count - 1));
    dragSelecting_ = false;
    top_ = PaneRefreshTop(suggestedTop, focus, true, true, top_, RowHeight(), FilesHeight());
    if (xOffset_ != 0)
    {
        xOffset_ = 0;
        header_->SetXOffset(0);
    }
    ApplyPluginView();
    MeasureColumns();
    CorrectBoundaries();
    StartIcons(false);
    if (selectionChanged_)
        selectionChanged_();
    update();
}

void QtPanelItemsBox::Refresh(std::shared_ptr<const QtPaneGeneration> generation, bool focusFirstNew)
{
    const PerfMarkScope perf("refresh.begin", "refresh.end");
    const std::wstring searched = quickSearch_ && caret_ >= 0 && caret_ < model_.RowCount() ? model_.Row(caret_).name
                                                                                            : std::wstring();
    const std::wstring searchedRename = renameEdit_ != nullptr && caret_ >= 0 && caret_ < model_.RowCount()
                                            ? model_.Row(caret_).name
                                            : std::wstring();
    const std::shared_ptr<const QtPaneGeneration> old = model_.GenerationPointer();
    const PaneRows& was = old->rows;
    const PaneRows& now = generation->rows;
    const int oldCount = static_cast<int>(was.rows.size()), newCount = static_cast<int>(now.rows.size());
    focusFirstNew = focusFirstNew && newCount == oldCount + 1;
    const int oldDirs = static_cast<int>(was.dirCount), newDirs = static_cast<int>(now.dirCount);
    const PaneSortOptions& o = sort_;
    const int oldCaret = std::clamp(caret_, 0, std::max(0, oldCount - 1));
    bool wholeVisible = false;
    const bool caretVisible = oldCount > 0 && PaneRowVisible(top_, oldCaret, EntireRows(), RowHeight(), FilesHeight(), &wholeVisible);
    const PaneRowValue* caretRow = oldCount > 0 ? &was.rows[static_cast<size_t>(oldCaret)] : nullptr;
    const bool caretIsDir = oldCaret < oldDirs;
    const bool oldInOrder = old->sortedBy && PaneSortedByNameFor(*old->sortedBy, o);
    const bool newInOrder = generation->sortedBy && PaneSortedByNameFor(*generation->sortedBy, o);
    auto byName = [&o, &was, oldInOrder, newInOrder](const PaneRows& rows, int from, int to) {
        return PaneNameOrderKnown(from, to, [&rows, &o](int a, int b) {
            return PaneLess(stName, PaneRowKey(rows.rows[static_cast<size_t>(a)]),
                            PaneRowKey(rows.rows[static_cast<size_t>(b)]), false, o);
        }, &rows == &was ? oldInOrder : newInOrder);
    };
    auto upDir = [](const PaneRows& rows) { return !rows.rows.empty() && rows.rows[0].kind == PaneRowKind::UpDir ? 1 : 0; };
    std::vector<unsigned char> selected(static_cast<size_t>(newCount), 0);
    std::vector<std::pair<std::size_t, std::uint64_t>> sizes;
    int firstNew = -1;
    for (int part = 0; part < 2; part++)
    {
        const std::vector<int> olds = part == 0 ? byName(was, upDir(was), oldDirs) : byName(was, oldDirs, oldCount);
        const std::vector<int> news = part == 0 ? byName(now, upDir(now), newDirs) : byName(now, newDirs, newCount);
        auto oldKey = [&](int j) { return PaneRowKey(was.rows[static_cast<size_t>(olds[static_cast<size_t>(j)])]); };
        auto newKey = [&](int i) { return PaneRowKey(now.rows[static_cast<size_t>(news[static_cast<size_t>(i)])]); };
        PaneMergeSequence s;
        s.oldCount = static_cast<int>(olds.size());
        s.newCount = static_cast<int>(news.size());
        s.carries = [&](int j) {
            const int old = olds[static_cast<size_t>(j)];
            return Selected(old) || (part == 0 && was.rows[static_cast<size_t>(old)].sizeValid);
        };
        s.newLessOldIgnCase = [&](int i, int j) { return PaneCompareNameExtIgnCase(newKey(i), oldKey(j), o.collation) < 0; };
        s.oldLessNewIgnCase = [&](int j, int i) { return PaneCompareNameExtIgnCase(oldKey(j), newKey(i), o.collation) < 0; };
        s.newLessOldExact = [&](int i, int j) { return PaneCompareNameExt(newKey(i), oldKey(j), o.collation) < 0; };
        s.oldLessNewExact = [&](int j, int i) { return PaneCompareNameExt(oldKey(j), newKey(i), o.collation) < 0; };
        const PaneMergeResult r = PaneMergeListings(s, false, focusFirstNew);
        for (int j = 0; j < s.oldCount; j++)
        {
            if (r.newOfOld[static_cast<size_t>(j)] < 0)
                continue;
            const int old = olds[static_cast<size_t>(j)];
            const size_t row = static_cast<size_t>(news[static_cast<size_t>(r.newOfOld[static_cast<size_t>(j)])]);
            if (Selected(old))
                selected[row] = 1;
            if (part == 0 && was.rows[static_cast<size_t>(old)].sizeValid)
                sizes.emplace_back(row, was.rows[static_cast<size_t>(old)].size);
        }
        if (r.firstNew >= 0)
            firstNew = news[static_cast<size_t>(r.firstNew)];
    }
    auto name = [&now](int i) { return now.rows[static_cast<size_t>(i)].name; };
    auto equalNoCase = [](const std::wstring& a, const std::wstring& b) {
        return PaneCompareText(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()), true,
                               nullptr, CWideCollationOptions{}) == 0;
    };
    bool ensure = caretVisible, whole = wholeVisible;
    int focus = -1;
    std::wstring asked = nextFocusName_;
    if (asked.empty() && firstNew >= 0)
        asked = now.rows[static_cast<size_t>(firstNew)].name;
    nextFocusName_.clear();
    if (!asked.empty())
    {
        focus = PaneFindFocusName(asked, firstNew >= 0 ? (firstNew < newDirs ? 1 : 0) : -1, newCount, newDirs, name, equalNoCase);
        if (focus >= 0)
            ensure = whole = true;
    }
    if (focus < 0 && caretRow != nullptr)
        focus = PaneFindOldCaret(caretRow->name, caretIsDir, newCount, newDirs, name, equalNoCase, false);
    if (focus < 0 && caretRow != nullptr)
    {
        const PaneSortKey caretKey = PaneRowKey(*caretRow);
        const CSortType type = caretIsDir ? (o.type == stTime && o.dirsByName ? stName : o.type) : o.type;
        focus = PaneNeighbourCaret(caretIsDir, oldCaret, newCount, newDirs, upDir(now) != 0, [&](int i) {
            return PaneLess(type, PaneRowKey(now.rows[static_cast<size_t>(i)]), caretKey, o.reverse, o);
        });
    }
    PerfMark("refresh.merged");
    if (!sizes.empty())
        generation = GenerationWithFolderSizes(*generation, sizes, formats_.get());
    model_.SetGeneration(std::move(generation));
    PerfMark("refresh.model");
    selected_ = std::move(selected);
    selectedCount_ = static_cast<int>(std::count(selected_.begin(), selected_.end(), 1));
    caret_ = std::clamp(focus, 0, std::max(0, newCount - 1));
    top_ = PaneRefreshTop(top_, newCount > 0 ? caret_ : -1, ensure, whole, top_, RowHeight(), FilesHeight());
    ApplyPluginView();
    MeasureColumns();
    PerfMark("refresh.measured");
    CorrectBoundaries();
    KillQuickRenameTimer();
    if (quickSearch_ && (caret_ >= model_.RowCount() || model_.Row(caret_).name != searched))
        EndQuickSearch();
    if (renameEdit_ != nullptr && (caret_ >= model_.RowCount() || model_.Row(caret_).name != searchedRename))
        CancelQuickRename();
    else if (quickSearch_)
        PublishQuickSearch();
    StartIcons(true);
    if (selectionChanged_)
        selectionChanged_();
    update();
}

namespace
{
std::wstring PaneIconName(const PaneRowValue& row)
{
    if (!row.archive || row.name.size() <= 4)
        return row.name;
    std::wstring extension = row.name.substr(row.name.size() - 4);
    for (wchar_t& c : extension)
        c = static_cast<wchar_t>(std::towlower(c));
    return extension == L".lnk" ? row.name.substr(0, row.name.size() - 4) : row.name;
}
}

void QtPanelItemsBox::StartIcons(bool refresh)
{
    std::map<std::wstring, SalIconPixels> kept;
    if (refresh && iconReader_ != nullptr)
        for (size_t row = 0; row < rowIcons_.size(); row++)
        {
            SalIconPixels icon;
            const RowIcon& r = rowIcons_[row];
            if (r.source == QtPaneIconSource::Own && r.entry >= 0 && r.entry < static_cast<int>(iconNames_.size()) &&
                iconReader_->Icon(iconGeneration_, r.entry, icon))
                kept[iconNames_[static_cast<size_t>(r.entry)]] = icon;
        }
    const int icon = IconSize();
    const QtPaneGeneration& generation = model_.Generation();
    const int count = model_.RowCount();
    rowIcons_.assign(static_cast<size_t>(count), RowIcon());
    entryRows_.clear();
    iconNames_.clear();
    iconReads_.clear();
    std::vector<QtPanelIconReader::Entry> entries;
    std::set<std::wstring> queuedTypes;
    for (int i = 0; i < count && !generation.path.empty(); i++)
    {
        const PaneRowValue& row = model_.Row(i);
        if (row.kind == PaneRowKind::UpDir)
            continue;
        RowIcon& r = rowIcons_[static_cast<size_t>(i)];
        r.source = QtPaneIconSourceOf(PaneIconName(row), row.kind != PaneRowKind::File, r.typeKey);
        SalIconPixels known;
        if (r.source == QtPaneIconSource::None ||
            (r.source == QtPaneIconSource::Type &&
             (QtPaneTypeIcon(r.typeKey, icon, known) || !queuedTypes.insert(r.typeKey).second)))
            continue;
        QtPanelIconReader::Entry entry;
        entry.name = row.name;
        entry.directory = row.kind != PaneRowKind::File;
        entry.row = i;
        if (r.source == QtPaneIconSource::Type)
            entry.typeKey = r.typeKey;
        const auto old = kept.find(row.name);
        if (r.source == QtPaneIconSource::Own && old != kept.end())
        {
            entry.old = true;
            entry.icon = old->second;
        }
        r.entry = static_cast<int>(entries.size());
        entryRows_.push_back(i);
        iconNames_.push_back(row.name);
        entries.push_back(std::move(entry));
    }
    if (thumbs_ && thumbnailLoader_ && thumbnailMake_)
        for (int i = 0; i < count && !generation.path.empty(); i++)
        {
            const PaneRowValue& row = model_.Row(i);
            if (row.kind != PaneRowKind::File || !thumbnailLoader_(row.name))
                continue;
            QtPanelIconReader::Entry entry;
            entry.name = row.name;
            entry.row = i;
            entry.thumbnail = true;
            rowIcons_[static_cast<size_t>(i)].thumbnail = static_cast<int>(entries.size());
            entryRows_.push_back(i);
            iconNames_.push_back(row.name);
            entries.push_back(std::move(entry));
        }
    iconGeneration_++;
    setProperty("iconReads", QVariantList());
    setProperty("thumbnails", QVariantList());
    std::vector<QtPanelIconReader::OverlayRow> overlays;
    if (QtHasIconOverlays() && !generation.path.empty())
        for (int i = 0; i < count; i++)
        {
            const int at = (std::clamp(top_, 0, std::max(0, count - 1)) + i) % count;
            const PaneRowValue& row = model_.Row(at);
            if (row.kind != PaneRowKind::UpDir)
                overlays.push_back({at, row.name, row.attributes, row.link || row.offline || row.shared});
        }
    setProperty("iconOverlays", QVariantMap());
    setProperty("iconsReading", !entries.empty() || !overlays.empty());
    if (entries.empty() && overlays.empty())
    {
        if (iconReader_ != nullptr)
            iconReader_->Stop();
        return;
    }
    if (iconReader_ == nullptr)
    {
        QPointer<QtPanelItemsBox> self(this);
        iconReader_ = std::make_unique<QtPanelIconReader>(
            [](const std::wstring& directory, const QtPanelIconReader::Entry& entry, int size, SalIconPixels& image) {
                return QtReadPaneIcon(directory, entry.name, entry.directory,
                                      entry.typeKey.empty() ? QtPaneIconSource::Own : QtPaneIconSource::Type,
                                      entry.typeKey, size, image);
            },
            [self](unsigned generation, int entry) {
                QMetaObject::invokeMethod(
                    self.data(), [self, generation, entry] {
                        if (self != nullptr)
                            self->IconLoaded(generation, entry);
                    },
                    Qt::QueuedConnection);
            });
    }
    iconReader_->SetThumbnailReader(thumbnailMake_);
    if (!overlays.empty())
        iconReader_->SetOverlays([]() -> QtPanelIconReader::AskOverlay {
            auto reader = std::make_shared<QtIconOverlayReader>();
            return [reader](const std::wstring& path, unsigned long attributes, bool ownMark) { return reader->Overlay(path, attributes, ownMark); };
        });
    std::vector<int> visible, surround;
    VisibleIconEntries(visible, surround);
    iconReader_->Start(iconGeneration_, generation.path, icon, std::move(entries), visible, surround, thumbs_ ? thumbnailSize_ : 0,
                       std::move(overlays));
}

void QtPanelItemsBox::VisibleIconEntries(std::vector<int>& visible, std::vector<int>& surround)
{
    const int entire = EntireRows();
    int first = top_, shown = brief_ ? PaneBriefVisibleCount(BriefMetrics(), briefWidth_, FilesWidth())
                                     : entire + (RowHeight() * entire < FilesHeight() ? 1 : 0);
    if (icons_)
        PaneGridVisibleRange(top_, GridMetrics().columns, iconsHeight_, FilesHeight(), first, shown);
    iconsTop_ = top_;
    iconsShown_ = shown;
    int aroundFirst = first, around = shown;
    IconReadSurroundRows(aroundFirst, around);
    IconReadClampRows(first, shown, model_.RowCount());
    IconReadClampRows(aroundFirst, around, model_.RowCount());
    auto entriesOf = [this](int from, int rows, std::vector<int>& out) {
        out.clear();
        for (int row = from; row < from + rows; row++)
        {
            if (row < 0 || row >= static_cast<int>(rowIcons_.size()))
                continue;
            const RowIcon& r = rowIcons_[static_cast<size_t>(row)];
            if (r.entry >= 0)
                out.push_back(r.entry);
            if (r.thumbnail >= 0)
                out.push_back(r.thumbnail);
        }
    };
    entriesOf(first, shown, visible);
    entriesOf(aroundFirst, around, surround);
}

void QtPanelItemsBox::TellVisibleIcons(bool force)
{
    if (iconReader_ == nullptr || !property("iconsReading").toBool())
        return;
    const int entire = EntireRows();
    int first = top_, shown = brief_ ? PaneBriefVisibleCount(BriefMetrics(), briefWidth_, FilesWidth())
                                     : entire + (RowHeight() * entire < FilesHeight() ? 1 : 0);
    if (icons_)
        PaneGridVisibleRange(top_, GridMetrics().columns, iconsHeight_, FilesHeight(), first, shown);
    if (!force && top_ == iconsTop_ && shown == iconsShown_)
        return;
    std::vector<int> visible, surround;
    VisibleIconEntries(visible, surround);
    iconReader_->SetVisible(visible, surround);
}

void QtPanelItemsBox::IconLoaded(unsigned generation, int entry)
{
    if (generation != iconGeneration_)
        return;
    if (entry <= -2)
    {
        const int marked = -2 - entry;
        if (marked < model_.RowCount() && iconReader_ != nullptr)
        {
            QVariantMap marks = property("iconOverlays").toMap();
            marks.insert(QString::fromStdWString(model_.Row(marked).name), iconReader_->Overlay(generation, marked));
            setProperty("iconOverlays", marks);
        }
        update();
        return;
    }
    if (entry < 0)
    {
        setProperty("iconsReading", false);
        return;
    }
    if (entry >= static_cast<int>(entryRows_.size()))
        return;
    const int row = entryRows_[static_cast<size_t>(entry)];
    if (iconReads_.size() < 256)
    {
        iconReads_.push_back(row);
        QVariantList reads;
        for (int read : iconReads_)
            reads.push_back(read);
        setProperty("iconReads", reads);
    }
    QtPanelIconReader::Thumbnail made;
    if (row >= 0 && row < static_cast<int>(rowIcons_.size()) && rowIcons_[static_cast<size_t>(row)].thumbnail == entry &&
        iconReader_ != nullptr && iconReader_->ThumbnailOf(generation, entry, made))
    {
        QVariantList names = property("thumbnails").toList();
        const QString name = QString::fromStdWString(model_.Row(row).name);
        if (!names.contains(name))
            names.push_back(name);
        setProperty("thumbnails", names);
    }
    update();
}

bool QtPanelItemsBox::RowIconImage(int row, SalIconPixels& image) const
{
    const int icon = IconSize();
    const PaneRowValue& value = model_.Row(row);
    const bool file = value.kind == PaneRowKind::File;
    if (pluginView_ != nullptr && value.kind != PaneRowKind::UpDir && pluginView_->Icon(value.name, !file, icon, image) && image.size == icon)
        return true;
    if (row >= 0 && row < static_cast<int>(rowIcons_.size()))
    {
        const RowIcon& r = rowIcons_[static_cast<size_t>(row)];
        if (r.source == QtPaneIconSource::Type && QtPaneTypeIcon(r.typeKey, icon, image))
            return true;
        if (r.source == QtPaneIconSource::Own && r.entry >= 0 && iconReader_ != nullptr &&
            iconReader_->Icon(iconGeneration_, r.entry, image))
            return true;
    }
    if (!file)
        return false;
    if (QtPaneIconFallback(PaneIconName(value), icon, image))
        return true;
    const SalIconPixels& stock = icon == 48 ? colors_.fileIcon48 : icon == 32 ? colors_.fileIcon32 : colors_.fileIcon;
    if (!stock.IsValid() || stock.size != icon)
        return false;
    image = stock;
    return true;
}

void QtPanelItemsBox::LoadPluginIcons()
{
    if (pluginIconsTimed_ || pluginView_ == nullptr || !pluginView_->IconsWanted())
        return;
    pluginIconsTimed_ = true;
    QTimer::singleShot(0, this, [this] {
        pluginIconsTimed_ = false;
        if (pluginView_ != nullptr && pluginView_->LoadNextIcon())
            update();
        else if (pluginView_ != nullptr && pluginView_->IconsWanted())
            QTimer::singleShot(50, this, [this] { LoadPluginIcons(); });
    });
}

void QtPanelItemsBox::IconsChanged()
{
    QtDropPaneIcons();
    StartIcons(false);
    update();
}

void QtPanelItemsBox::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ThemeChange)
        IconsChanged();
}

void QtPanelItemsBox::SetSort(const PaneSortOptions& sort)
{
    EndQuickSearch();
    CancelQuickRename();
    sort_ = sort;
    setProperty("sortType", static_cast<int>(sort_.type));
    setProperty("sortReverse", sort_.reverse);
    std::vector<std::size_t> order;
    model_.SetGeneration(SortedGeneration(model_.Generation(), sort_, &order));
    std::vector<unsigned char> selected(selected_.size(), 0);
    int caret = caret_;
    for (std::size_t i = 0; i < order.size() && i < selected.size(); i++)
    {
        if (order[i] < selected_.size())
            selected[i] = selected_[order[i]];
        if (static_cast<int>(order[i]) == caret_)
            caret = static_cast<int>(i);
    }
    selected_ = std::move(selected);
    caret_ = caret;
    if (rowIcons_.size() == order.size())
    {
        std::vector<RowIcon> icons(order.size());
        std::vector<int> rowOf(order.size(), -1);
        for (std::size_t i = 0; i < order.size(); i++)
        {
            icons[i] = std::move(rowIcons_[order[i]]);
            rowOf[order[i]] = static_cast<int>(i);
        }
        rowIcons_ = std::move(icons);
        for (int& row : entryRows_)
            row = row >= 0 && row < static_cast<int>(rowOf.size()) ? rowOf[static_cast<size_t>(row)] : -1;
    }
    EnsureVisible(caret_, false);
    TellVisibleIcons(true);
    header_->SetColumns(HeaderColumnsSortedBy(columns_, sort_.type, sort_.reverse));
    MeasureColumns();
    update();
}

void QtPanelItemsBox::ChangeSortType(CSortType type, bool reverse)
{
    PaneSortOptions sort = sort_;
    if (!PaneChangeSort(sort, type, reverse))
        return;
    SetSort(sort);
    if (sortChanged_)
        sortChanged_(sort_);
}

PaneSelectionRows QtPanelItemsBox::SelectionRows()
{
    PaneSelectionRows rows;
    rows.count = static_cast<int>(selected_.size());
    rows.upDirFirst = rows.count > 0 && model_.Row(0).kind == PaneRowKind::UpDir;
    rows.get = [this](int i) { return selected_[static_cast<size_t>(i)] != 0; };
    rows.set = [this](int i, bool select) { selected_[static_cast<size_t>(i)] = select ? 1 : 0; };
    return rows;
}

void QtPanelItemsBox::SetRowSelected(int row, bool selected)
{
    if (row < 0 || row >= model_.RowCount() || model_.Row(row).kind == PaneRowKind::UpDir || Selected(row) == selected)
        return;
    selected_[static_cast<size_t>(row)] = selected ? 1 : 0;
    PaneSelectionChange change;
    change.delta = selected ? 1 : -1;
    Changed(change);
}

void QtPanelItemsBox::Changed(const PaneSelectionChange& change)
{
    selectedCount_ += change.delta;
    update();
    if (selectionChanged_)
        selectionChanged_();
}

void QtPanelItemsBox::FocusName(const std::wstring& name)
{
    nextFocusName_.clear();
    const int found = PaneFindFocusName(
        name, -1, model_.RowCount(), 0, [this](int i) { return model_.Row(i).name; },
        [](const std::wstring& a, const std::wstring& b) {
            return PaneCompareText(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()), true, nullptr,
                                   CWideCollationOptions{}) == 0;
        });
    if (found >= 0)
        MoveCaret(found);
}

void QtPanelItemsBox::MoveCaret(int row, bool partialOk)
{
    if (row >= 0 && row < model_.RowCount() && row != caret_)
    {
        caret_ = row;
        update();
        if (selectionChanged_)
            selectionChanged_();
    }
    EnsureVisible(row, partialOk);
}

int QtPanelItemsBox::RowHeight() const
{
    if (brief_ && briefHeight_ > 0)
        return briefHeight_;
    if (icons_)
        return iconsHeight_;
    return FileListItemHeight(text_.Metrics().height, 16);
}

int QtPanelItemsBox::RowAt(const QPoint& point) const
{
    const int y = point.y() - 1 - layout_.files.top;
    if (y < 0 || point.y() - 1 >= layout_.files.bottom)
        return -1;
    int row = -1;
    if (icons_)
    {
        const int x = point.x() - 1 - layout_.files.left;
        if (x < 0 || point.x() - 1 >= layout_.files.right)
            return -1;
        row = PaneGridIndexAt(x, y, top_, GridMetrics(), model_.RowCount(), iconsWidth_, iconsHeight_, false);
        if (row < 0)
            return -1;
        if (tiles_)
        {
            const TilesItem t = TilesTexts(row);
            return PaneTilesHit(x % iconsWidth_, (y + top_) % iconsHeight_, iconsHeight_, 48, text_.Metrics().height,
                                t.widthNeeded, t.count)
                       ? row
                       : -1;
        }
        const PaneIconsLabel label = IconsLabel(row);
        const bool upDir = model_.Row(row).kind == PaneRowKind::UpDir;
        if (thumbs_)
            return PaneThumbnailsHit(x % iconsWidth_, (y + top_) % iconsHeight_, iconsWidth_, thumbnailSize_, text_.Metrics().height,
                                     label.maxWidth, label.line2Length > 0 || label.line2Ellipsis, upDir)
                       ? row
                       : -1;
        return PaneIconsHit(x % iconsWidth_, (y + top_) % iconsHeight_, iconsWidth_, text_.Metrics().height,
                            label.maxWidth, label.line2Length > 0 || label.line2Ellipsis, upDir)
                   ? row
                   : -1;
    }
    if (brief_)
    {
        const int x = point.x() - 1 - layout_.files.left;
        if (x < 0 || point.x() - 1 >= layout_.files.right)
            return -1;
        row = PaneBriefIndexAt(x, y, top_, BriefMetrics().entireItemsInColumn, briefWidth_, RowHeight(), false, false);
        if (row < 0 || row >= model_.RowCount())
            return -1;
        const PaneRowValue& value = model_.Row(row);
        const bool upDir = value.kind == PaneRowKind::UpDir;
        const int label = PaneLabelWidth(false, upDir, 16, upDir ? 0 : text_.PlainWidth(ShownName(value)), 0, briefWidth_);
        return x % std::max(1, briefWidth_) < label ? row : -1;
    }
    const int x = point.x() - 1 - layout_.files.left;
    if (!PaneDetailedRowAt(x, y, top_, xOffset_, RowHeight(), ItemWidth(), false, row) || row < 0 || row >= model_.RowCount())
        return -1;
    const PaneRowValue& value = model_.Row(row);
    const bool upDir = value.kind == PaneRowKind::UpDir;
    const int label = PaneLabelWidth(true, upDir, 16, upDir ? 0 : text_.PlainWidth(ShownName(value)), widths_[0], ItemWidth());
    return x + xOffset_ < label ? row : -1;
}

void QtPanelItemsBox::ShiftPressed()
{
    PaneSelectionRows rows = SelectionRows();
    shiftRange_ = PaneShiftBegin(rows, caret_);
    shiftPolarity_ = shiftRange_.polarity;
}

bool QtPanelItemsBox::SelectionKey(int key, Qt::KeyboardModifiers modifiers)
{
    const bool shift = (modifiers & Qt::ShiftModifier) != 0;
    const bool ctrl = (modifiers & Qt::ControlModifier) != 0;
    const bool alt = (modifiers & Qt::AltModifier) != 0;
    const bool keypad = (modifiers & Qt::KeypadModifier) != 0;
    const int count = model_.RowCount();
    PaneSelectionRows rows = SelectionRows();
    const int dirCount = static_cast<int>(model_.Generation().rows.dirCount);
    static const struct
    {
        int key;
        PaneMoveKey move;
    } moves[] = {{Qt::Key_Up, PaneMoveKey::Up},           {Qt::Key_Down, PaneMoveKey::Down},
                 {Qt::Key_PageUp, PaneMoveKey::PageUp},   {Qt::Key_PageDown, PaneMoveKey::PageDown},
                 {Qt::Key_Home, PaneMoveKey::Home},       {Qt::Key_End, PaneMoveKey::End},
                 {Qt::Key_Left, PaneMoveKey::Left},       {Qt::Key_Right, PaneMoveKey::Right}};
    if (alt && !ctrl && !shift && key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        const int digit = key - Qt::Key_0;
        SetViewTemplate(digit == 0 ? 9 : digit - 1);
        return true;
    }
    for (const auto& m : moves)
    {
        if (m.key != key)
            continue;
        if (count == 0)
            return true;
        if (ctrl && !shift && !alt && (m.move == PaneMoveKey::Up || m.move == PaneMoveKey::Down))
        {
            if (!brief_)
                ScrollRows(m.move == PaneMoveKey::Up ? PaneScroll::LineUp : PaneScroll::LineDown);
            return true;
        }
        if (ctrl && !shift && !alt && (m.move == PaneMoveKey::Left || m.move == PaneMoveKey::Right))
        {
            for (int i = 0; i < (brief_ ? 1 : 5); i++)
                ScrollColumns(m.move == PaneMoveKey::Left ? PaneScroll::LineUp : PaneScroll::LineDown);
            return true;
        }
        if (ctrl && !shift && !alt && m.move != PaneMoveKey::Home)
            return true;
        PaneMoveGeometry geometry;
        geometry.entireItemsInColumn = std::max(1, (layout_.files.bottom - layout_.files.top) / RowHeight());
        if (brief_)
        {
            const PaneBriefMetrics bm = BriefMetrics();
            geometry.view = PaneViewKind::Brief;
            geometry.entireItemsInColumn = bm.entireItemsInColumn;
            geometry.entireColumns = bm.entireColumnsCount;
        }
        else if (icons_)
        {
            const PaneGridMetrics gm = GridMetrics();
            geometry.view = PaneViewKind::Icons;
            geometry.entireItemsInColumn = gm.entireRows;
            geometry.entireColumns = gm.columns;
            geometry.columns = gm.columns;
        }
        const PaneCaretMoveResult move = PaneCaretMove(m.move, shift, ctrl, alt, caret_, count, dirCount, geometry,
                                                       [&rows](int from, bool next, bool skip) { return PaneFindSelected(rows, from, next, skip); });
        if (move.caret != caret_ || move.forced)
        {
            if (shift)
                Changed(PaneShiftMove(rows, shiftRange_, caret_, move.caret, move.edge));
            MoveCaret(move.caret);
        }
        for (int i = 0; i < std::abs(move.scrollColumns); i++)
            ScrollColumns(move.scrollColumns < 0 ? PaneScroll::LineUp : PaneScroll::LineDown);
        return true;
    }
    PaneSelectionChange change;
    const bool plain = !shift && !ctrl && !alt;
    if (key == Qt::Key_Space && plain && count > 0)
    {
        const int row = caret_;
        const bool was = rows.get(row);
        const int next = PaneToggleAndAdvance(rows, row, change);
        Changed(change);
        const PaneRowValue& value = model_.Row(row);
        if (!was && value.kind == PaneRowKind::Dir && countFolder_ && !model_.Generation().path.empty())
        {
            const std::wstring name = value.name;
            const std::wstring folder = model_.Generation().path;
            QPointer<QtPanelItemsBox> self(this);
            countFolder_(name, [self, name, folder](std::optional<std::uint64_t> size) {
                if (self == nullptr)
                    return;
                if (size && self->model_.Generation().path == folder)
                    self->SetFolderSize(name, *size);
                const int at = self->FolderRow(name);
                const int from = at >= 0 ? at : self->caret_;
                if (from + 1 < self->model_.RowCount())
                    self->MoveCaret(from + 1);
                else
                    self->update();
            });
            return true;
        }
        MoveCaret(next);
        return true;
    }
    if (key == Qt::Key_Insert && plain)
    {
        const int next = PaneToggleAndAdvance(rows, caret_, change);
        Changed(change);
        MoveCaret(next);
        return true;
    }
    if (ctrl && !shift && !alt && (key == Qt::Key_A || key == Qt::Key_D || (keypad && (key == Qt::Key_Plus || key == Qt::Key_Minus))))
    {
        Changed(PaneSetSelAll(rows, key == Qt::Key_A || key == Qt::Key_Plus));
        return true;
    }
    if (keypad && key == Qt::Key_Asterisk && !shift && !alt)
    {
        Changed(PaneInvertSel(rows, ctrl || includeDirs_ ? 0 : dirCount));
        return true;
    }
    if (keypad && shift && !alt && (key == Qt::Key_Plus || key == Qt::Key_Minus) && caret_ < count)
    {
        const bool byName = ctrl;
        auto part = [this, byName](int i) {
            const PaneRowValue& r = model_.Row(i);
            const bool dir = r.kind != PaneRowKind::File;
            const std::size_t dot = dir ? std::wstring::npos : r.name.rfind(L'.');
            if (byName)
                return QString::fromStdWString(dot == std::wstring::npos ? r.name : r.name.substr(0, dot)).toCaseFolded();
            return dir || dot == std::wstring::npos ? QString() : QString::fromStdWString(r.name.substr(dot + 1)).toCaseFolded();
        };
        const QString key0 = part(caret_);
        const bool caretIsDir = model_.Row(caret_).kind != PaneRowKind::File;
        if (byName || !caretIsDir)
            Changed(PaneSetSelWhere(rows, key == Qt::Key_Plus, dirCount, [&](int i) { return part(i) == key0; }));
        return true;
    }
    return false;
}

bool QtPanelItemsBox::SelectByMask(bool select, const MaskGroup& mask, const MaskFolds& folds)
{
    PaneSelectionRows rows = SelectionRows();
    const int dirCount = static_cast<int>(model_.Generation().rows.dirCount);
    bool matched = false;
    const PaneSelectionChange change = PaneSetSelWhere(
        rows, select, includeDirs_ ? 0 : dirCount, [&](int i) { return mask.Agree(model_.Row(i).name.c_str(), nullptr, folds); }, &matched);
    Changed(change);
    return matched;
}

std::vector<std::pair<bool, std::wstring>> QtPanelItemsBox::SelectedNames() const
{
    std::vector<std::pair<bool, std::wstring>> names;
    for (int i = 0; i < model_.RowCount(); i++)
        if (Selected(i))
        {
            const PaneRowValue& row = model_.Row(i);
            names.emplace_back(row.kind != PaneRowKind::File, row.name);
        }
    return names;
}

void QtPanelItemsBox::ApplySelection(const std::function<bool(bool, const std::wstring&, bool)>& wanted)
{
    PaneSelectionRows rows = SelectionRows();
    PaneSelectionChange change;
    for (int i = 0; i < rows.count; i++)
    {
        const PaneRowValue& row = model_.Row(i);
        change.Merge(PaneSetSel(rows, wanted(row.kind != PaneRowKind::File, row.name, rows.get(i)), i));
    }
    Changed(change);
}

std::wstring QtPanelItemsBox::CaretInformation(const std::wstring& noFilesFound,
                                               std::vector<sally::unicode::WideTextRange>* placements) const
{
    if (placements != nullptr)
        placements->clear();
    const QtPaneGeneration& generation = model_.Generation();
    if (generation.rows.status == DiskListingStatus::Failed)
        return std::wstring();
    const bool empty = model_.RowCount() == 0;
    if (!empty && (caret_ < 0 || caret_ >= model_.RowCount() || formats_ == nullptr))
        return std::wstring();
    if (pluginView_ != nullptr)
    {
        const PaneRowValue* shown = empty ? nullptr : &model_.Row(caret_);
        std::wstring own;
        std::vector<sally::unicode::WideTextRange> hot;
        if (pluginView_->InfoLine(leftPanel_, shown != nullptr ? shown->name : std::wstring(), shown != nullptr && shown->kind != PaneRowKind::File,
                                  shown != nullptr && shown->kind == PaneRowKind::UpDir, 0, 0, true, 0, own, hot))
        {
            if (placements != nullptr)
                *placements = std::move(hot);
            return own;
        }
    }
    if (empty)
        return noFilesFound;
    const PaneRowValue& row = model_.Row(caret_);
    PaneInfoItem item;
    item.isDir = row.kind != PaneRowKind::File;
    item.name = row.name;
    item.dosName = row.dosName;
    item.size = row.size;
    item.sizeValid = row.sizeValid;
    item.lastWrite = row.lastWrite;
    item.attributes = row.attributes;
    std::wstring text;
    PaneInfoLineExpand(infoLine_.c_str(), item, *formats_,
                       [this](const std::wstring& name, bool isDir) { return AlterFileNameW(name.c_str(), nameFormat_, 0, isDir); },
                       text, placements);
    return text;
}

int QtPanelItemsBox::FolderRow(const std::wstring& name) const
{
    const int dirs = static_cast<int>(model_.Generation().rows.dirCount);
    for (int i = 0; i < dirs && i < model_.RowCount(); i++)
        if (model_.Row(i).kind == PaneRowKind::Dir && model_.Row(i).name == name)
            return i;
    return -1;
}

void QtPanelItemsBox::SetFolderSize(const std::wstring& name, std::uint64_t size)
{
    SetFolderSizes({{name, size}});
}

void QtPanelItemsBox::SetFolderSizes(const std::vector<std::pair<std::wstring, std::uint64_t>>& sizes)
{
    std::vector<std::pair<std::size_t, std::uint64_t>> rows;
    for (const auto& [name, size] : sizes)
    {
        const int row = FolderRow(name);
        if (row >= 0)
            rows.emplace_back(static_cast<std::size_t>(row), size);
    }
    if (rows.empty())
        return;
    model_.SetGeneration(GenerationWithFolderSizes(model_.Generation(), rows, formats_.get()));
    MeasureColumns();
    CorrectBoundaries();
    if (selectionChanged_)
        selectionChanged_();
    update();
}

std::wstring QtPanelItemsBox::SelectionSummary() const
{
    if (selectedCount_ <= 0)
        return std::wstring();
    int files = 0, dirs = 0;
    bool sizeKnown = true;
    std::uint64_t bytes = 0;
    for (int i = 0; i < model_.RowCount() && i < static_cast<int>(selected_.size()); i++)
    {
        if (!selected_[static_cast<size_t>(i)])
            continue;
        const PaneRowValue& r = model_.Row(i);
        if (r.kind == PaneRowKind::File)
        {
            files++;
            bytes += r.size;
        }
        else
        {
            dirs++;
            if (r.sizeValid)
                bytes += r.size;
            else
                sizeKnown = false;
        }
    }
    if (pluginView_ != nullptr)
    {
        std::wstring text;
        std::vector<sally::unicode::WideTextRange> hot;
        if (pluginView_->InfoLine(leftPanel_, std::wstring(), false, false, files, dirs, sizeKnown, bytes, text, hot))
            return text;
    }
    if (sizeKnown)
        return ExpandPluralBytesCountsW(bytes, PaneGroupedNumber(bytes, thousands_), files, dirs, names_.selectedBytesFiles.c_str(),
                                        names_.selectedBytesDirs.c_str(), names_.selectedBytesBoth.c_str());
    return ExpandPluralCountsW(files, dirs, names_.selectedFiles.c_str(), names_.selectedDirs.c_str(), names_.selectedBoth.c_str());
}

void QtPanelItemsBox::ExpectFolder(const std::wstring& path, const std::wstring& focusName, int focusIndex, int top)
{
    expected_ = Expected{path, focusName, focusIndex, top};
}

void QtPanelItemsBox::SetHeld(bool held)
{
    held_ = held;
    if (held)
        return;
    std::vector<std::unique_ptr<QEvent>> events;
    events.swap(heldMouse_);
    for (std::unique_ptr<QEvent>& e : events)
    {
        if (held_)
        {
            heldMouse_.push_back(std::move(e));
            continue;
        }
        QCoreApplication::sendEvent(this, e.get());
    }
}

bool QtPanelItemsBox::Hold(QEvent* event)
{
    if (!held_)
        return false;
    heldMouse_.emplace_back(event->clone());
    return true;
}

void QtPanelItemsBox::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton)
        rightPress_ = event->position().toPoint();
    if (Hold(event))
        return;
    KillQuickRenameTimer();
    CancelQuickRename();
    if (event->button() != Qt::LeftButton)
        return QWidget::mouseDoubleClickEvent(event);
    if (pressed_)
        pressed_();
    const int row = RowAt(event->position().toPoint());
    if (row < 0)
        return;
    boxArmed_ = false;
    MoveCaret(row, true);
    const Qt::KeyboardModifiers held = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
    if (held == Qt::AltModifier)
    {
        if (propertiesAsked_)
            propertiesAsked_();
    }
    else if (opened_)
        opened_(row);
}

void QtPanelItemsBox::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton)
        rightPress_ = event->position().toPoint();
    if (Hold(event))
        return;
    KillQuickRenameTimer();
    if (event->button() == Qt::LeftButton && pressedForRename_ && !pressedForRename_())
        return;
    if (event->button() != Qt::LeftButton)
        CancelQuickRename();
    EndQuickSearch();
    if (event->button() == Qt::LeftButton && model_.RowCount() == 0 && emptyPressed_)
        emptyPressed_();
    {
        const int row = RowAt(event->position().toPoint());
        singleClickAnchor_ = singleClick_ && event->button() == Qt::LeftButton ? row : -1;
        const Qt::KeyboardModifiers m = event->modifiers();
        const bool plain = (m & (Qt::ShiftModifier | Qt::ControlModifier)) == 0;
        const bool upDir = row == 0 && model_.RowCount() > 0 && model_.Row(0).kind == PaneRowKind::UpDir;
        renameClick_ = event->button() == Qt::LeftButton && row >= 0 && !upDir;
        renameFocusedSince_ = row >= 0 && row == caret_ && (!plain || focusVisible_);
        renamePress_ = event->position().toPoint();
    }
    if (pressed_ && (event->button() == Qt::LeftButton || event->button() == Qt::RightButton))
        pressed_();
    const int row = RowAt(event->position().toPoint());
    const Qt::KeyboardModifiers m = event->modifiers();
    const bool shift = (m & Qt::ShiftModifier) != 0, ctrl = (m & Qt::ControlModifier) != 0, alt = (m & Qt::AltModifier) != 0;
    PaneSelectionRows rows = SelectionRows();
    const bool onUpDir = row == 0 && model_.RowCount() > 0 && model_.Row(0).kind == PaneRowKind::UpDir;
    if (event->button() == Qt::LeftButton && (row < 0 || (onUpDir && !shift && !ctrl)))
    {
        if (onUpDir)
        {
            MoveCaret(row);
            boxArmed_ = true;
            pressPoint_ = event->position().toPoint();
            return;
        }
        boxSelecting_ = true;
        boxAnchor_ = boxPoint_ = FilesPoint(event->position().toPoint());
        if (PaneBoxStartClears(shift, ctrl))
            Changed(PaneSetSelAll(rows, false));
        BeginAutoScroll(event->position().toPoint());
        update();
        return;
    }
    if (event->button() == Qt::LeftButton && row >= 0)
    {
        dragArmed_ = Qt::LeftButton;
        dragPress_ = event->position().toPoint();
        dragPressTime_ = QDateTime::currentMSecsSinceEpoch();
        if (shift && !ctrl && !alt)
            Changed(PaneShiftClick(rows, shiftPolarity_, caret_, row));
        else if (ctrl && !shift && !alt)
            Changed(PaneSetSel(rows, !Selected(row), row));
        MoveCaret(row, true);
        return;
    }
    if (event->button() == Qt::RightButton && row >= 0)
    {
        if (PaneRightButtonSelects(ctrl, primaryContextMenu_) && !alt)
        {
            if (shift)
                Changed(PaneSetSelRange(rows, !Selected(caret_), caret_, row));
            else
            {
                shiftPolarity_ = !Selected(row);
                Changed(PaneSetSel(rows, shiftPolarity_, row));
                dragSelecting_ = true;
                BeginAutoScroll(event->position().toPoint());
            }
            MoveCaret(row);
            return;
        }
        if (selectedCount_ > 0 && !Selected(row))
            Changed(PaneSetSelAll(rows, false));
        if (!onUpDir)
        {
            dragArmed_ = Qt::RightButton;
            dragPress_ = event->position().toPoint();
            dragPressTime_ = QDateTime::currentMSecsSinceEpoch();
        }
        return;
    }
    QWidget::mousePressEvent(event);
}

void QtPanelItemsBox::TryDrag(const QPoint& point)
{
    const Qt::MouseButton button = dragArmed_;
    const QPoint global = mapToGlobal(point);
    QWidget* under = QApplication::topLevelAt(global);
    const bool outside = under == nullptr || under != window();
    const int elapsed = static_cast<int>(QDateTime::currentMSecsSinceEpoch() - dragPressTime_);
    if (!PaneDragMayStart(dragUseMinTime_, dragMinTime_, elapsed, outside))
    {
        if (dragRetry_ == nullptr)
        {
            dragRetry_ = new QTimer(this);
            dragRetry_->setSingleShot(true);
            QObject::connect(dragRetry_, &QTimer::timeout, this, [this] {
                if (dragArmed_ != Qt::NoButton && (QGuiApplication::mouseButtons() & dragArmed_))
                    TryDrag(mapFromGlobal(QCursor::pos()));
            });
        }
        if (!dragRetry_->isActive())
            dragRetry_->start(PaneDragRetryDelay(dragMinTime_, elapsed));
        return;
    }
    EndDrag();
    renameClick_ = false;
    KillQuickRenameTimer();
    const int pressed = RowAt(dragPress_);
    if (button == Qt::RightButton && pressed >= 0)
        MoveCaret(pressed);
    if (!Selected(caret_) && selectedCount_ > 0)
    {
        PaneSelectionRows rows = SelectionRows();
        Changed(PaneSetSelAll(rows, false));
    }
    if (dragStart_)
    {
        auto start = dragStart_;
        QTimer::singleShot(0, this, [start, button] { start(button); });
    }
}

void QtPanelItemsBox::EndDrag()
{
    dragArmed_ = Qt::NoButton;
    if (dragRetry_ != nullptr)
        dragRetry_->stop();
}

void QtPanelItemsBox::SetDropTarget(int row)
{
    if (row == dropTarget_)
        return;
    dropTarget_ = row;
    setProperty("dropTarget", row >= 0 && row < model_.RowCount() ? QString::fromStdWString(model_.Row(row).name) : QString());
    update();
}

void QtPanelItemsBox::dragEnterEvent(QDragEnterEvent* event)
{
    if (dropOver_)
        dropOver_(event, RowAt(event->position().toPoint()), false);
    if (!event->isAccepted() && dropOver_ && event->mimeData() != nullptr && event->mimeData()->hasUrls())
    {
        event->setDropAction(Qt::IgnoreAction);
        event->accept();
    }
}

void QtPanelItemsBox::dragMoveEvent(QDragMoveEvent* event)
{
    if (dropOver_)
        dropOver_(event, RowAt(event->position().toPoint()), false);
}

void QtPanelItemsBox::dragLeaveEvent(QDragLeaveEvent* event)
{
    event->accept();
    SetDropTarget(-1);
    if (dropLeft_)
        dropLeft_();
}

void QtPanelItemsBox::dropEvent(QDropEvent* event)
{
    if (dropOver_)
        dropOver_(event, RowAt(event->position().toPoint()), true);
    SetDropTarget(-1);
}

void QtPanelItemsBox::RightDragTo(const QPoint& point)
{
    if (model_.RowCount() == 0 || RowHeight() <= 0)
        return;
    const int y = std::clamp(point.y() - 1 - layout_.files.top, 0, std::max(0, FilesHeight() - 1));
    const int x = std::clamp(point.x() - 1 - layout_.files.left, 0, std::max(0, FilesWidth() - 1));
    int row = top_ + y / RowHeight();
    if (brief_)
        row = PaneBriefIndexAt(x, y, top_, BriefMetrics().entireItemsInColumn, briefWidth_, RowHeight(), true, false);
    else if (icons_)
        row = PaneGridIndexAt(x, y, top_, GridMetrics(), model_.RowCount(), iconsWidth_, iconsHeight_, true);
    row = std::min(row, model_.RowCount() - 1);
    if (row >= 0 && row < model_.RowCount() && (row != caret_ || Selected(row) != shiftPolarity_))
    {
        PaneSelectionRows rows = SelectionRows();
        Changed(PaneSetSelRange(rows, shiftPolarity_, caret_, row));
        MoveCaret(row);
    }
}

void QtPanelItemsBox::BeginAutoScroll(const QPoint& point)
{
    lastDragPoint_ = point;
    if (autoScroll_ == nullptr)
    {
        autoScroll_ = new QTimer(this);
        QObject::connect(autoScroll_, &QTimer::timeout, this, [this] { AutoScrollTick(); });
    }
    autoScrollTicks_.Begin(false, 0, 0);
    autoScroll_->start(PaneAutoScrollInterval(AutoScrollView()));
    AutoScrollTick();
}

void QtPanelItemsBox::EndAutoScroll()
{
    if (autoScroll_ != nullptr)
        autoScroll_->stop();
}

void QtPanelItemsBox::AutoScrollTick()
{
    if (!boxSelecting_ && !dragSelecting_)
    {
        EndAutoScroll();
        return;
    }
    if (!autoScrollTicks_.Tick(lastDragPoint_.x(), lastDragPoint_.y()))
        return;
    const QPoint p = lastDragPoint_ - QPoint(1, 1);
    const PaneAutoScrollView view = AutoScrollView();
    const PaneAutoScrollDelta delta = PaneAutoScrollDeltaAt(
        false, p.x(), p.y(), {layout_.files.left, layout_.files.top, layout_.files.right, layout_.files.bottom}, view,
        RowHeight());
    if (delta.x == 0 && delta.y == 0)
        return;
    const PaneAutoScrollStep step =
        PaneAutoScrollStepFor(view, delta, top_, xOffset_, brief_ ? BriefMetrics().entireItemsInColumn : 0);
    if (step.horizontal)
        ScrollColumns(PaneScroll::Position, step.hPos);
    if (step.vertical)
        ScrollRows(PaneScroll::Position, step.vPos);
    if (boxSelecting_)
        BoxTo(lastDragPoint_);
    else
        RightDragTo(lastDragPoint_);
}

PaneAutoScrollView QtPanelItemsBox::AutoScrollView() const
{
    return brief_ ? PaneAutoScrollView::Brief : icons_ ? PaneAutoScrollView::Icons : PaneAutoScrollView::Detailed;
}

QPoint QtPanelItemsBox::FilesPoint(const QPoint& point) const
{
    const int x = std::clamp(point.x() - 1, layout_.files.left, layout_.files.right) - layout_.files.left;
    const int y = std::clamp(point.y() - 1, layout_.files.top, layout_.files.bottom) - layout_.files.top;
    if (brief_)
        return QPoint(x + briefWidth_ * (top_ / std::max(1, BriefMetrics().entireItemsInColumn)), y);
    if (icons_)
        return QPoint(x, y + top_);
    return QPoint(x + xOffset_, y + top_ * RowHeight());
}

QPoint QtPanelItemsBox::BoxOffset() const
{
    if (brief_)
        return QPoint(briefWidth_ * (top_ / std::max(1, BriefMetrics().entireItemsInColumn)), 0);
    if (icons_)
        return QPoint(0, top_);
    return QPoint(0, top_ * RowHeight());
}

bool QtPanelItemsBox::RowInBox(int row, const QRect& box) const
{
    if (brief_ || icons_)
    {
        int col = 0, cell = 0, mapWidth = 0;
        if (brief_)
        {
            const int rows = std::max(1, BriefMetrics().entireItemsInColumn);
            col = row / rows;
            cell = row % rows;
            const PaneRowValue& value = model_.Row(row);
            mapWidth = 16 + 2 + (value.kind == PaneRowKind::UpDir ? 0 : text_.PlainWidth(ShownName(value))) + 4;
        }
        else
        {
            const int columns = std::max(1, GridMetrics().columns);
            col = row % columns;
            cell = row / columns;
        }
        const PaneBoxView view = brief_  ? PaneBoxView::Brief
                                 : tiles_  ? PaneBoxView::Tiles
                                 : thumbs_ ? PaneBoxView::Thumbnails
                                           : PaneBoxView::Icons;
        const int square = thumbs_ ? thumbnailSize_ + 2 : IconSize();
        return PaneBoxCovers(view, {box.left(), box.top(), box.right(), box.bottom()}, 0, col, cell, ItemWidth(), RowHeight(),
                             mapWidth, square, square);
    }
    const int h = RowHeight();
    if (row * h > box.bottom() || (row + 1) * h - 1 < box.top())
        return false;
    const int nameRight = FileListNameBoxRight(0, 16, text_.PlainWidth(ShownName(model_.Row(row))));
    return box.left() <= nameRight;
}

void QtPanelItemsBox::BoxTo(const QPoint& point)
{
    const QRect before = QRect(boxAnchor_, boxPoint_).normalized();
    boxPoint_ = FilesPoint(point);
    const QRect after = QRect(boxAnchor_, boxPoint_).normalized();
    const bool ctrl = (QGuiApplication::keyboardModifiers() & Qt::ControlModifier) != 0;
    PaneSelectionRows rows = SelectionRows();
    PaneSelectionChange change;
    for (int i = 0; i < model_.RowCount(); i++)
    {
        const bool selected = Selected(i);
        const bool now = PaneBoxStep(ctrl, selected, RowInBox(i, before), RowInBox(i, after));
        if (now != selected)
            change.Merge(PaneSetSel(rows, now, i));
    }
    Changed(change);
}

void QtPanelItemsBox::mouseMoveEvent(QMouseEvent* event)
{
    if (Hold(event))
        return;
    if (dragArmed_ != Qt::NoButton && (event->buttons() & dragArmed_) &&
        (std::abs(event->position().toPoint().x() - dragPress_.x()) > QApplication::startDragDistance() ||
         std::abs(event->position().toPoint().y() - dragPress_.y()) > QApplication::startDragDistance()))
    {
        TryDrag(event->position().toPoint());
        return;
    }
    if (renameClick_ && (event->buttons() & Qt::LeftButton) &&
        (std::abs(event->position().toPoint().x() - renamePress_.x()) > 4 ||
         std::abs(event->position().toPoint().y() - renamePress_.y()) > 4))
        renameClick_ = false;
    if (boxArmed_ && (event->buttons() & Qt::LeftButton) &&
        (event->position().toPoint() - pressPoint_).manhattanLength() >= QApplication::startDragDistance())
    {
        boxArmed_ = false;
        boxSelecting_ = true;
        boxAnchor_ = boxPoint_ = FilesPoint(pressPoint_);
        BeginAutoScroll(event->position().toPoint());
        const Qt::KeyboardModifiers m = event->modifiers();
        if (PaneBoxStartClears((m & Qt::ShiftModifier) != 0, (m & Qt::ControlModifier) != 0))
        {
            PaneSelectionRows rows = SelectionRows();
            Changed(PaneSetSelAll(rows, false));
        }
    }
    if (boxSelecting_ && (event->buttons() & Qt::LeftButton))
    {
        lastDragPoint_ = event->position().toPoint();
        BoxTo(lastDragPoint_);
        return;
    }
    if (dragSelecting_ && (event->buttons() & Qt::RightButton))
    {
        lastDragPoint_ = event->position().toPoint();
        RightDragTo(lastDragPoint_);
        return;
    }
    if (singleClick_)
    {
        const QPoint at = event->position().toPoint();
        const int row = RowAt(at);
        SetSingleClickIndex(row >= 0 && row < model_.RowCount() ? row : -1, at);
    }
    QWidget::mouseMoveEvent(event);
}

void QtPanelItemsBox::mouseReleaseEvent(QMouseEvent* event)
{
    if (Hold(event))
        return;
    if (event->button() == dragArmed_)
        EndDrag();
    if (event->button() == Qt::LeftButton)
    {
        const QPoint at = event->position().toPoint();
        const int row = RowAt(at);
        const PaneQuickRenameRect label = row >= 0 ? LabelRect(row) : PaneQuickRenameRect();
        const bool onCaretLabel = row >= 0 && row == caret_ && at.x() >= label.left && at.x() < label.right &&
                                  at.y() >= label.top && at.y() < label.bottom;
        if (singleClick_ && singleClickAnchor_ >= 0 && row == singleClickAnchor_ && !boxSelecting_)
        {
            singleClickAnchor_ = -1;
            SetSingleClickIndex(-1, at);
            if (opened_)
                opened_(row);
            return;
        }
        if (renames_ && renames_() &&
            PaneQuickRenameArms(renameClick_, renameFocusedSince_, true, singleClick_, onCaretLabel))
        {
            if (renameTimer_ == nullptr)
            {
                renameTimer_ = new QTimer(this);
                renameTimer_->setSingleShot(true);
                QObject::connect(renameTimer_, &QTimer::timeout, this, [this] {
                    if (window()->isActiveWindow() && focusVisible_)
                        BeginQuickRename(caret_);
                });
            }
            renameLabel_ = label;
            renameTimer_->start(PaneQuickRenameDelay(QApplication::doubleClickInterval()));
        }
        renameClick_ = false;
    }
    if (event->button() == Qt::LeftButton && (boxSelecting_ || boxArmed_))
    {
        boxSelecting_ = boxArmed_ = false;
        EndAutoScroll();
        update();
        return;
    }
    if (event->button() == Qt::RightButton)
    {
        if (dragSelecting_)
            EndAutoScroll();
        const QPoint moved = event->position().toPoint() - rightPress_;
        const int slop = QApplication::startDragDistance();
        const bool menu = !dragSelecting_ && std::abs(moved.x()) <= slop && std::abs(moved.y()) < slop;
        dragSelecting_ = false;
        if (menu)
        {
            const int row = RowAt(event->position().toPoint());
            if (row >= 0)
                MoveCaret(row);
            else if (!PaneRightButtonSelects((event->modifiers() & Qt::ControlModifier) != 0, primaryContextMenu_))
            {
                if (selectedCount_ > 0)
                {
                    PaneSelectionRows rows = SelectionRows();
                    Changed(PaneSetSelAll(rows, false));
                }
            }
            else
                return;
            if (contextMenuRequested_)
                contextMenuRequested_(row, event->globalPosition().toPoint());
        }
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void QtPanelItemsBox::SetColumns(const QtHeaderColumns& columns)
{
    columns_ = columns;
    widths_.clear();
    minWidths_.clear();
    fixed_.clear();
    labels_.clear();
    standard_.clear();
    for (const QtHeaderColumns::Column& c : columns.columns)
    {
        constexpr int defaults[] = {ViewColumnName, ViewColumnSize, ViewColumnDate, ViewColumnTime, ViewColumnAttr};
        const size_t at = standard_.size();
        standard_.push_back(c.standard >= 0                                         ? c.standard
                            : columns.columns.size() == 5 && at < std::size(defaults) ? defaults[at]
                                                                                    : -1);
        const int minWidth = header_->MinimumWidth(c,columns.extLabel);
        widths_.push_back(std::max(c.width, minWidth));
        minWidths_.push_back(minWidth);
        fixed_.push_back(c.fixedWidth);
        labels_.push_back(c.label);
    }
    model_.SetColumnCount(static_cast<int>(columns.columns.size()));
    model_.SetColumnKinds(standard_);
    header_->SetFixed(fixed_);
    update();
}

bool QtPanelItemsBox::ColumnFixed(int index) const
{
    return index >= 0 && static_cast<size_t>(index) < fixed_.size() && fixed_[static_cast<size_t>(index)];
}

bool QtPanelItemsBox::SmartModeChecked() const
{
    return ::SmartModeChecked(ColumnFixed(0), smartMode_);
}

void QtPanelItemsBox::ToggleAutomaticWidth(int index)
{
    if (index < 0 || static_cast<size_t>(index) >= fixed_.size())
        return;
    const size_t i = static_cast<size_t>(index);
    int others = 0;
    for (size_t c = 1; c < widths_.size(); c++)
        others += widths_[c];
    const bool name = index == 0;
    const ColumnWidthToggle t = AutomaticColumnWidthToggled(
        name, fixed_[i], widths_[i], name && !fixed_[i] ? NameColumnResidual(FilesWidth(), others, 0, widths_[0]) : 0);
    fixed_[i] = t.fixed;
    if (t.setWidth)
        widths_[i] = t.width;
    if (t.smartModeOff)
        smartMode_ = false;
    StoreTemplateColumns();
    MeasureColumns();
    ColumnsChanged();
}

void QtPanelItemsBox::ToggleSmartMode()
{
    const SmartModeToggle t = SmartModeToggled(ColumnFixed(0), smartMode_);
    smartMode_ = t.smartMode;
    if (t.nameAutomatic)
        fixed_[0] = false;
    StoreTemplateColumns();
    MeasureColumns();
    ColumnsChanged();
}

void QtPanelItemsBox::DragColumn(int index, int width, bool done)
{
    if (index < 0 || static_cast<size_t>(index) >= widths_.size())
        return;
    widths_[static_cast<size_t>(index)] = width;
    (void)done;
    StoreTemplateColumns();
    ColumnsChanged();
}

void QtPanelItemsBox::ColumnsChanged()
{
    header_->SetFixed(fixed_);
    header_->SetWidths(widths_);
    CorrectBoundaries();
    update();
}

void QtPanelItemsBox::MeasureColumns()
{
    if (brief_)
    {
        MeasureBrief();
        return;
    }
    if (icons_)
    {
        MeasureIcons();
        return;
    }
    const size_t count = widths_.size();
    if (count == 0 || standard_.size() != count || formats_ == nullptr)
        return;
    if (std::all_of(fixed_.begin(), fixed_.end(), [](bool f) { return f; }))
    {
        header_->SetWidths(widths_);
        return;
    }
    int at[ViewStandardColumnsCount];
    std::fill(std::begin(at), std::end(at), -1);
    for (size_t i = 0; i < count; i++)
        if (standard_[i] >= 0 && standard_[i] < ViewStandardColumnsCount)
            at[standard_[i]] = static_cast<int>(i);
    const bool extColumn = at[ViewColumnExt] >= 0;
    const int rows = model_.RowCount();
    const int space = FileListSpaceWidth;
    std::vector<int> measured(count, 0), nameRows;
    auto widen = [&](int column, int width) {
        if (column >= 0)
            measured[static_cast<size_t>(column)] = std::max(measured[static_cast<size_t>(column)], width);
    };
    std::uint64_t largest = 0;
    int largestRow = -1;
    bool anyDir = false;
    std::set<std::uint32_t> attributes;
    for (int i = 0; i < rows; i++)
    {
        const PaneRowValue& row = model_.Row(i);
        const std::wstring shown = ShownName(row);
        const std::wstring ext = extColumn && !QtPaneModel::SeparateExtension(row).empty() ? shown.substr(row.extOffset) : std::wstring();
        const int nameText = ext.empty() ? text_.PlainWidth(shown) : text_.PlainWidth(shown.substr(0, row.extOffset - 1));
        const int name = nameText + 1 + 16 + 1 + 2 + space;
        nameRows.push_back(name);
        measured[0] = std::max(measured[0], name);
        if (!ext.empty())
            widen(at[ViewColumnExt], text_.PlainWidth(ext) + space);
        if (row.kind != PaneRowKind::File)
            anyDir = true;
        if ((row.kind == PaneRowKind::File || row.sizeValid) && (largestRow < 0 || row.size > largest))
        {
            largest = row.size;
            largestRow = i;
        }
        if (rows <= 20 && at[ViewColumnDate] >= 0)
            widen(at[ViewColumnDate], text_.PlainWidth(model_.CellText(i, at[ViewColumnDate])) + space);
        if (at[ViewColumnAttr] >= 0 && attributes.insert(row.attributes).second)
            widen(at[ViewColumnAttr], text_.PlainWidth(model_.CellText(i, at[ViewColumnAttr])) + space);
        if (at[ViewColumnType] >= 0)
            widen(at[ViewColumnType], text_.PlainWidth(model_.CellText(i, at[ViewColumnType])) + space);
        if (at[ViewColumnDosName] >= 0)
            widen(at[ViewColumnDosName], text_.PlainWidth(model_.CellText(i, at[ViewColumnDosName])) + space);
        for (size_t c = 1; c < count; c++)
            if (standard_[c] >= PanePluginColumnBase && !fixed_[c])
            {
                const std::wstring text = model_.CellText(i, static_cast<int>(c));
                if (!text.empty())
                    widen(static_cast<int>(c), text_.PlainWidth(text) + space);
            }
    }
    if (at[ViewColumnSize] >= 0)
    {
        if (anyDir)
            widen(at[ViewColumnSize], text_.PlainWidth(formats_->dirText) + space);
        if (largestRow >= 0)
            widen(at[ViewColumnSize], text_.PlainWidth(model_.CellText(largestRow, at[ViewColumnSize])) + space);
    }
    SYSTEMTIME st = {};
    if (rows > 20 && formats_->date && at[ViewColumnDate] >= 0)
    {
        st.wYear = 2000;
        st.wMonth = 12;
        st.wDay = 24;
        measured[static_cast<size_t>(at[ViewColumnDate])] = text_.PlainWidth(formats_->date(st)) + space;
    }
    if (formats_->time && at[ViewColumnTime] >= 0)
    {
        st = {};
        st.wYear = 2000;
        st.wMonth = 1;
        st.wDay = 1;
        st.wDayOfWeek = 6;
        st.wMinute = 59;
        st.wSecond = 59;
        for (WORD hour : {WORD(10), WORD(23)})
        {
            st.wHour = hour;
            widen(at[ViewColumnTime], text_.PlainWidth(formats_->time(st)) + space);
        }
    }
    fullName_ = measured[0];
    mostNames_ = fixed_[0] || nameRows.empty() ? fullName_ : NameColumnMostWidth(nameRows, fullName_);
    std::vector<DetailedColumn> columns;
    for (size_t i = 0; i < count; i++)
        columns.push_back({fixed_[i] ? widths_[i] : measured[i], minWidths_[i], fixed_[i]});
    const DetailedColumnWidthsResult result = DetailedColumnWidths(columns, mostNames_, smartMode_, FilesWidth());
    widths_ = result.widths;
    header_->SetWidths(widths_);
}

void QtPanelItemsBox::SmartNameOnResize()
{
    if (!smartMode_ || widths_.empty() || fixed_.empty() || fixed_[0] || fullName_ == 0 || FilesWidth() <= 0)
        return;
    int others = 0;
    for (size_t i = 1; i < widths_.size(); i++)
        others += widths_[i];
    const int name = SmartNameColumnWidth(NameColumnResidual(FilesWidth(), others, fullName_, widths_[0]), mostNames_,
                                          minWidths_[0], FilesWidth());
    if (name != widths_[0])
    {
        widths_[0] = name;
        header_->SetWidths(widths_);
        CorrectBoundaries();
        update();
    }
}

void QtPanelItemsBox::SetFrameDotted(bool dotted)
{
    if (frameDotted_ != dotted)
    {
        frameDotted_ = dotted;
        setProperty("frameDotted", dotted);
        update();
    }
}

void QtPanelItemsBox::PaintFocusFrame(QPainter& painter, int x, int y, int w, int h, bool selected) const
{
    const FileListColors& c = colors_.fileList;
    if (!frameDotted_)
    {
        const QColor frame = ToQColor(selected ? c.FocusFrameSelected : c.FocusFrame);
        painter.fillRect(x, y, w, 1, frame);
        painter.fillRect(x, y + h - 1, w, 1, frame);
        painter.fillRect(x, y, 1, h, frame);
        painter.fillRect(x + w - 1, y, 1, h, frame);
        return;
    }
    const QColor dash = ToQColor(selected ? c.FocusInactiveFrameSelected : c.FocusInactiveFrame);
    const QColor gap = ToQColor(selected ? c.FocusInactiveBkSelected : c.FocusInactiveBk);
    GdiDottedRectanglePixels(x, y, x + w, y + h, [&](int px, int py, bool on) { painter.fillRect(px, py, 1, 1, on ? dash : gap); });
}

void QtPanelItemsBox::SetFocusVisible(bool visible)
{
    if (focusVisible_ != visible)
    {
        focusVisible_ = visible;
        if (visible && (QApplication::keyboardModifiers() & Qt::ShiftModifier) != 0)
            ShiftPressed();
        setProperty("focusVisible", visible);
        update();
    }
}

std::wstring QtPanelItemsBox::ShownName(const PaneRowValue& row) const
{
    return nameFormat_ == NameAsOnDisk || row.kind == PaneRowKind::UpDir
               ? row.name
               : AlterFileNameW(row.name.c_str(), nameFormat_, 0, row.kind != PaneRowKind::File);
}

void QtPanelItemsBox::SetNameFormat(int format)
{
    if (format == nameFormat_)
        return;
    nameFormat_ = format;
    if (model_.RowCount() == 0)
        return;
    EndQuickSearch();
    MeasureColumns();
    CorrectBoundaries();
    if (selectionChanged_)
        selectionChanged_();
    update();
}

void QtPanelItemsBox::SetInfoLineContent(const std::wstring& content)
{
    if (content == infoLine_)
        return;
    infoLine_ = content;
    if (selectionChanged_)
        selectionChanged_();
}

void QtPanelItemsBox::SetSingleClick(bool on)
{
    if (!on)
        SetSingleClickIndex(-1, QPoint());
    singleClick_ = on;
    if (on)
        setMouseTracking(true);
}

void QtPanelItemsBox::SetSingleClickIndex(int index, const QPoint& at)
{
    if (singleClickIndex_ != index)
    {
        singleClickIndex_ = index;
        update();
        if (index != -1)
        {
            if (at != singleClickMoved_)
            {
                if (singleClickTimer_ == nullptr)
                {
                    singleClickTimer_ = new QTimer(this);
                    singleClickTimer_->setSingleShot(true);
                    QObject::connect(singleClickTimer_, &QTimer::timeout, this, [this] {
                        const QPoint p = singleClickMoved_;
                        if (!singleClick_ || singleClickIndex_ < 0 || !rect().contains(p))
                            return;
                        const int row = RowAt(p);
                        if (row < 0)
                            return;
                        MoveCaret(row, true);
                        if (!hasFocus())
                            setFocus(Qt::MouseFocusReason);
                    });
                }
                singleClickTimer_->start(400);
            }
        }
        else if (singleClickTimer_ != nullptr)
            singleClickTimer_->stop();
    }
    singleClickMoved_ = at;
}

void QtPanelItemsBox::leaveEvent(QEvent* event)
{
    if (singleClick_)
        SetSingleClickIndex(-1, QPoint());
    QWidget::leaveEvent(event);
}

int QtPanelItemsBox::AccessibleChildCount() const
{
    return model_.RowCount();
}

SalAccessibleNode QtPanelItemsBox::AccessibleChild(int index) const
{
    const int rowHeight = FileListItemHeight(text_.Metrics().height, 16);
    std::vector<std::pair<std::wstring, std::wstring>> cells;
    for (size_t i = 1; i < labels_.size(); i++)
        cells.emplace_back(labels_[i], model_.CellText(index, static_cast<int>(i)));
    if (icons_)
    {
        int x = 0, y = 0;
        PaneGridItemOrigin(index, top_, GridMetrics().columns, iconsWidth_, iconsHeight_, x, y);
        const int left = 1 + layout_.files.left + x, top = 1 + layout_.files.top + y;
        return AccessibleFileRow(ShownName(model_.Row(index)), cells, index == caret_ && focusVisible_, Selected(index),
                                 {left, top, left + iconsWidth_, top + iconsHeight_});
    }
    if (brief_)
    {
        int x = 0, y = 0;
        PaneBriefItemOrigin(index, top_, BriefMetrics().entireItemsInColumn, briefWidth_, RowHeight(), x, y);
        const int left = 1 + layout_.files.left + x, top = 1 + layout_.files.top + y;
        return AccessibleFileRow(ShownName(model_.Row(index)), cells, index == caret_ && focusVisible_, Selected(index),
                                 {left, top, left + briefWidth_, top + RowHeight()});
    }
    const int top = 1 + layout_.files.top + (index - top_) * rowHeight;
    return AccessibleFileRow(ShownName(model_.Row(index)), cells, index == caret_ && focusVisible_, Selected(index),
                             {1 + layout_.files.left - xOffset_, top, 1 + layout_.files.right, top + rowHeight});
}

QPoint QtPanelItemsBox::ContextMenuPoint() const
{
    const QRect files(1 + layout_.files.left, 1 + layout_.files.top, layout_.files.right - layout_.files.left,
                      layout_.files.bottom - layout_.files.top);
    QRect row;
    if (icons_)
    {
        int x = 0, y = 0;
        PaneGridItemOrigin(caret_, top_, GridMetrics().columns, iconsWidth_, iconsHeight_, x, y);
        row = QRect(files.left() + x, files.top() + y, iconsWidth_, iconsHeight_);
    }
    else if (brief_)
    {
        int x = 0, y = 0;
        PaneBriefItemOrigin(caret_, top_, BriefMetrics().entireItemsInColumn, briefWidth_, RowHeight(), x, y);
        row = QRect(files.left() + x, files.top() + y, briefWidth_, RowHeight());
    }
    else
    {
        const int rowHeight = FileListItemHeight(text_.Metrics().height, 16);
        row = QRect(files.left(), files.top() + (caret_ - top_) * rowHeight, files.width(), rowHeight);
    }
    if (!row.intersects(files))
        return mapToGlobal(QPoint(0, 0));
    return mapToGlobal(QPoint(row.left() + 18, row.top() + row.height()));
}

SalAccessibleNode QtPanelItemsBox::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::List, name_, {1, 1, width() - 1, height() - 1});
}

void QtPanelItemsBox::SetStatusLineVisible(bool visible)
{
    statusLineVisible_ = visible;
    update();
}

void QtPanelItemsBox::SetHeaderLineVisible(bool visible)
{
    if (lines_.headerLine == visible)
        return;
    lines_.headerLine = visible;
    LayoutChildren();
    update();
}

void QtPanelItemsBox::paintEvent(QPaintEvent* event)
{
    const auto icons = qScopeGuard([this] { LoadPluginIcons(); });
    const PerfMarkScope perf("paint.begin", "paint.end");
    (void)event;
    TellVisibleIcons(false);
    setProperty("topIndex", top_);
    setProperty("entireRows", EntireRows());
    setProperty("xOffset", xOffset_);
    UpdateScrollBars();
    const int w = width(), h = height();
    if (w <= 0 || h <= 0)
    {
        return;
    }
    const qreal dpr = devicePixelRatioF();
    if (!MatchesPaintImage(backBuffer_, size(), dpr))
        backBuffer_ = MakePaintImage(size(), dpr);
    QImage& image = backBuffer_;
    image.fill(ToQColor(colors_.fileList.NormalBk));
    PaintRows(image);
    setProperty("missingGlyphs", paintedMissingGlyphs_);
    setProperty("clippedCells", paintedClippedCells_);
    setProperty("ellipsisCells", paintedEllipsisCells_);
    if (quickSearch_ && caretShown_ && !window()->property("windowCapture").toBool())
    {
        const QRect caret = QuickSearchCaretRect().intersected(
            QRect(1 + layout_.files.left, 1 + layout_.files.top, FilesWidth(), FilesHeight()));
        for (int y = caret.top(); y <= caret.bottom(); y++)
            for (int x = caret.left(); x <= caret.right(); x++)
                InvertLogicalPixel(image, x, y);
    }
    QPainter painter(&image);
    const HeaderLineRect& bar = layout_.bottomBar;
    if (bar.right > bar.left)
    {
        painter.fillRect(1 + bar.right - colors_.vScrollWidth, 1 + bar.top, colors_.vScrollWidth, bar.bottom - bar.top,
                         colors_.bottomBarFace);
    }
    painter.fillRect(0, 0, 1, h, colors_.frameShadow);
    painter.fillRect(0, 0, w - 1, 1, colors_.frameShadow);
    painter.fillRect(w - 1, 0, 1, h - 1, colors_.frameHighlight);
    painter.fillRect(0, h - 1, w, 1, colors_.frameHighlight);
    if (statusLineVisible_)
    {
        painter.fillRect(0, h - 1, 1, 1, colors_.frameCorner);
    }
    painter.end();
    QPainter(this).drawImage(0, 0, image);
}

void QtPanelItemsBox::SetHighlightRules(const std::vector<sally::colors::HighlightRule>& rules, bool dark)
{
    highlight_ = std::make_shared<const sally::colors::HighlightMatcher>(rules, QtPlatformMaskFolds());
    highlightDark_ = dark;
    update();
}

const FileListColors& QtPanelItemsBox::RowColors(const PaneRowValue& row, FileListColors& ruled) const
{
    if (highlight_ == nullptr || row.kind == PaneRowKind::UpDir)
        return colors_.fileList;
    const sally::colors::HighlightRule* rule = highlight_->Match(row.name, nullptr, static_cast<DWORD>(row.attributes));
    if (rule == nullptr)
        return colors_.fileList;
    ruled = sally::colors::WithRule(colors_.fileList, *rule, highlightDark_);
    return ruled;
}

void QtPanelItemsBox::PaintRowsInto(QImage& area, int from, int to, int nameWidth, bool cells) const
{
    const int fontHeight = text_.Metrics().height;
    const int icon = 16;
    const int rowHeight = RowHeight();
    const int areaHeight = LogicalImageSize(area).height();
    QPainter painter(&area);
    for (int i = from; i < to; i++)
    {
        const PaneRowValue& row = model_.Row(i);
        const int top = (i - from) * rowHeight;
        if (top >= areaHeight)
            break;
        FileListColors ruled;
        const FileListColors& c = RowColors(row, ruled);
        const bool focused = i == caret_ && focusVisible_;
        const bool selected = Selected(i);
        const int y = FileListTextY(top, top + rowHeight, fontHeight);
        painter.fillRect(0, top, FileListIconCellWidth(icon), rowHeight, ToQColor(c.NormalBk));
        const bool isUpDir = row.kind == PaneRowKind::UpDir;
        const std::uint32_t state = PaneIconStateOf(row.hidden, CutToClip(row.name), selected, focused, isUpDir, row.link, row.offline,
                                                    row.kind == PaneRowKind::Dir && row.shared);
        const SalRgb* tint = !colors_.iconTincture                                 ? nullptr
                             : (state & PaneIconFocused) && (state & PaneIconSelected) ? &c.IconFocSel
                             : (state & PaneIconFocused)                             ? &c.IconFocused
                             : (state & PaneIconSelected)                            ? &c.IconSelected
                                                                                     : nullptr;
        const bool ghost = colors_.iconTincture && (state & PaneIconHidden) != 0;
        const SalIconPixels* image = nullptr;
        SalIconPixels rowIcon;
        if (isUpDir && colors_.upDirIcon.IsValid() && colors_.upDirIcon.size == icon)
            image = &colors_.upDirIcon;
        else if (!isUpDir && RowIconImage(i, rowIcon) && rowIcon.size == icon)
            image = &rowIcon;
        else if (row.kind != PaneRowKind::File)
            image = colors_.folderIcon.IsValid() && colors_.folderIcon.size == icon ? &colors_.folderIcon : nullptr;
        if (image != nullptr)
        {
            painter.end();
            DrawRowIcon(area, 1, FileListIconTop(top, rowHeight, icon), *image, c.NormalBk, tint, ghost);
            painter.begin(&area);
        }
        const SalIconPixels* const shell = ShellOverlay(i, icon);
        const SalIconPixels* overlay = shell != nullptr             ? shell
                                       : (state & PaneIconShared)   ? &colors_.sharedOverlay
                                       : (state & PaneIconShortcut) ? &colors_.shortcutOverlay
                                       : (state & PaneIconOffline)  ? &colors_.offlineOverlay
                                                                    : nullptr;
        if (overlay != nullptr && overlay->IsValid() && overlay->size == icon)
        {
            painter.end();
            DrawRowOverlay(area, 1, FileListIconTop(top, rowHeight, icon), *overlay);
            painter.begin(&area);
        }
        std::wstring shownName = isUpDir ? std::wstring() : ShownName(row);
        if (cells && ExtColumn() && !QtPaneModel::SeparateExtension(row).empty())
            shownName.resize(row.extOffset - 1);
        int textWidth = text_.PlainWidth(shownName);
        const int boxLeft = FileListIconCellWidth(icon);
        int boxRight = isUpDir ? (cells ? nameWidth : nameWidth - 10) : FileListNameBoxRight(0, icon, textWidth);
        if (!isUpDir && boxRight > nameWidth)
        {
            const int room = FileListNameTextRoom(nameWidth, icon);
            const std::vector<int> widths = text_.CumulativeWidths(shownName);
            const int fit = FileListEllipsisFit(
                static_cast<int>(shownName.size()),
                [&widths](int n) { return n <= 0 ? 0 : widths[static_cast<size_t>(n - 1)]; }, room,
                text_.PlainWidth(L"..."));
            shownName = fit > 0 ? shownName.substr(0, static_cast<size_t>(fit)) + L"..." : shownName.substr(0, 1) + L".";
            boxRight = nameWidth;
        }
        const bool dropMark = i == dropTarget_;
        const bool framed = focused || dropMark;
        const QColor boxBk = ToQColor(selected ? (focused ? c.FocSelBk : c.SelectedBk) : framed ? c.FocusedBk : c.NormalBk);
        const bool hot = singleClick_ && i == singleClickIndex_;
        const QColor nameText = ToQColor(hot ? c.HotPanel : selected ? (focused ? c.FocSelText : c.SelectedText)
                                                          : focused ? c.FocusedText : c.NormalText);
        painter.fillRect(boxLeft, top + (framed ? 1 : 0), boxRight - boxLeft, rowHeight - (framed ? 2 : 0), boxBk);
        painter.end();
        text_.DrawPlain(area, FileListNameTextX(0, icon), y, shownName, nameText);
        if (hot)
        {
            QPainter underline(&area);
            underline.fillRect(FileListNameTextX(0, icon), y + fontHeight - 2, text_.PlainWidth(shownName), 1, nameText);
        }
        paintedMissingGlyphs_ += text_.MissingGlyphs(shownName);
        painter.begin(&area);
        const bool fullRowHighlight = focused && !brief_;
        const QColor cellBk = ToQColor(fullRowHighlight ? c.HighlightBk : c.NormalBk);
        const QColor cellText = ToQColor(fullRowHighlight ? c.HighlightText : c.NormalText);
        if (boxRight < nameWidth)
            painter.fillRect(boxRight, top, nameWidth - boxRight, rowHeight, cellBk);
        if (cells)
        {
            int x = nameWidth;
            for (size_t col = 1; col < widths_.size(); col++)
            {
                const int cw = widths_[col];
                painter.fillRect(x, top, cw, rowHeight, cellBk);
                std::wstring cell = model_.CellText(i, static_cast<int>(col));
                if (col == 1 && !cell.empty() && ExtColumn() && !QtPaneModel::SeparateExtension(row).empty())
                    cell = ShownName(row).substr(row.extOffset);
                if (!cell.empty())
                {
                    painter.end();
                    int cellWidth = text_.PlainWidth(cell);
                    const int kind = col < standard_.size() ? standard_[col] : -1;
                    const bool leftAligned =
                        kind >= PanePluginColumnBase
                            ? static_cast<size_t>(kind - PanePluginColumnBase) < pluginColumns_.size() &&
                                  pluginColumns_[static_cast<size_t>(kind - PanePluginColumnBase)].leftAlignment
                            : kind == ViewColumnExt || kind == ViewColumnDosName || kind == ViewColumnType;
                    int textX = FileListCellTextX(x, x + cw, cellWidth, leftAligned);
                    const int room = cw - FileListSpaceWidth;
                    if (fixed_[col] && cellWidth > room)
                    {
                        const std::vector<int> widths = text_.CumulativeWidths(cell);
                        const int fit = FileListEllipsisFit(
                            static_cast<int>(cell.size()),
                            [&widths](int n) { return n <= 0 ? 0 : widths[static_cast<size_t>(n - 1)]; }, room,
                            text_.PlainWidth(L"..."));
                        cell = fit > 0 ? cell.substr(0, static_cast<size_t>(fit)) + L"..." : cell.substr(0, 1) + L".";
                        cellWidth = text_.PlainWidth(cell);
                        textX = x + FileListSpaceWidth / 2;
                        paintedEllipsisCells_++;
                    }
                    text_.DrawPlain(area, textX, y, cell, cellText);
                    paintedMissingGlyphs_ += text_.MissingGlyphs(cell);
                    paintedClippedCells_ += textX + cellWidth > x + cw ? 1 : 0;
                    painter.begin(&area);
                }
                x += cw;
            }
        }
        if (framed)
            PaintFocusFrame(painter, boxLeft, top, boxRight - boxLeft, rowHeight, selected);
    }
    painter.end();
}

void QtPanelItemsBox::PaintRows(QImage& image) const
{
    const FileListColors& c = colors_.fileList;
    const int fontHeight = text_.Metrics().height;
    const int icon = 16;
    const int rowHeight = RowHeight();
    (void)icon;
    paintedMissingGlyphs_ = 0;
    paintedClippedCells_ = 0;
    paintedEllipsisCells_ = 0;
    const HeaderLineRect& files = layout_.files;
    if (files.right <= files.left || widths_.empty())
    {
        return;
    }
    const std::wstring& noItems = ownNoItems_.empty() ? names_.noItems : ownNoItems_;
    if (model_.RowCount() == 0 && !noItems.empty())
    {
        QPainter fill(&image);
        const int textTop = 1 + files.top;
        const QColor bk = ToQColor(focusVisible_ ? c.FocusedBk : c.NormalBk);
        fill.fillRect(1 + files.left, textTop, files.right - files.left, fontHeight + 4, bk);
        fill.end();
        const int width = text_.PlainWidth(noItems);
        const int x = 1 + files.left + (files.right - files.left - width) / 2;
        const int y = textTop + (fontHeight + 4 - fontHeight) / 2;
        text_.DrawPlain(image, x, y, noItems, ToQColor(focusVisible_ ? c.FocusedText : c.NormalText));
        return;
    }
    const int shownWidth = files.right - files.left;
    const qreal dpr = image.devicePixelRatio();
    const QSize areaSize(brief_ || icons_ ? shownWidth : std::max(shownWidth + xOffset_, ItemWidth()),
                         files.bottom - files.top);
    if (!MatchesPaintImage(areaBuffer_, areaSize, dpr))
        areaBuffer_ = MakePaintImage(areaSize, dpr);
    QImage& area = areaBuffer_;
    area.fill(ToQColor(c.NormalBk));
    if (tiles_)
        PaintTiles(area);
    else if (thumbs_)
        PaintThumbnails(area);
    else if (icons_)
        PaintIcons(area);
    else if (brief_)
    {
        const PaneBriefMetrics m = BriefMetrics();
        const QSize colSize(briefWidth_, m.entireItemsInColumn * rowHeight);
        if (!MatchesPaintImage(columnBuffer_, colSize, dpr))
            columnBuffer_ = MakePaintImage(colSize, dpr);
        for (int first = top_, x = 0; first < model_.RowCount() && x < shownWidth;
             first += m.entireItemsInColumn, x += briefWidth_)
        {
            columnBuffer_.fill(ToQColor(c.NormalBk));
            PaintRowsInto(columnBuffer_, first, std::min(first + m.entireItemsInColumn, model_.RowCount()), briefWidth_, false);
            QPainter(&area).drawImage(x, 0, columnBuffer_);
        }
    }
    else
        PaintRowsInto(area, top_, model_.RowCount(), widths_[0], true);
    if (boxSelecting_)
    {
        const QRect box = QRect(boxAnchor_, boxPoint_).normalized().translated(-BoxOffset());
        const QSize areaLogical = LogicalImageSize(area);
        auto invert = [&area, areaLogical](int x, int y) {
            if (x >= 0 && y >= 0 && x < areaLogical.width() && y < areaLogical.height() && (x + y) % 2 == 0)
                InvertLogicalPixel(area, x, y);
        };
        for (int x = box.left(); x < box.right(); x++)
        {
            invert(x, box.top());
            if (box.bottom() - 1 > box.top())
                invert(x, box.bottom() - 1);
        }
        for (int y = box.top() + 1; y < box.bottom() - 1; y++)
        {
            invert(box.left(), y);
            if (box.right() - 1 > box.left())
                invert(box.right() - 1, y);
        }
    }
    QPainter blit(&image);
    BlitLogicalImage(blit, QRect(1 + files.left, 1 + files.top, shownWidth, files.bottom - files.top), area,
                     QRect(xOffset_, 0, shownWidth, files.bottom - files.top));
}

void QtPanelItemsBox::PaintIcons(QImage& area) const
{
    const FileListColors& c = colors_.fileList;
    const int fontHeight = text_.Metrics().height;
    const int icon = 32;
    const PaneGridMetrics m = GridMetrics();
    const int count = model_.RowCount();
    const int areaHeight = LogicalImageSize(area).height();
    for (int index = std::max(0, top_ / std::max(1, iconsHeight_)) * m.columns; index < count; index++)
    {
        int x = 0, y = 0;
        PaneGridItemOrigin(index, top_, m.columns, iconsWidth_, iconsHeight_, x, y);
        if (y >= areaHeight)
            break;
        const PaneRowValue& row = model_.Row(index);
        const bool focused = index == caret_ && focusVisible_;
        const bool selected = Selected(index);
        const bool isUpDir = row.kind == PaneRowKind::UpDir;

        PaneIconsLabel label;
        if (isUpDir)
            label.maxWidth = label.line1Width = 32;
        else
            label = IconsLabel(index);
        const bool twoLines = label.line2Length > 0 || label.line2Ellipsis;
        const PaneIconsCell cell = PaneIconsCellLayout(iconsWidth_, icon, icon, fontHeight, label.maxWidth, twoLines);

        const std::uint32_t state = PaneIconStateOf(row.hidden, CutToClip(row.name), selected, focused, isUpDir, row.link, row.offline,
                                                    row.kind == PaneRowKind::Dir && row.shared);
        const SalRgb* tint = !colors_.iconTincture                                 ? nullptr
                             : (state & PaneIconFocused) && (state & PaneIconSelected) ? &c.IconFocSel
                             : (state & PaneIconFocused)                             ? &c.IconFocused
                             : (state & PaneIconSelected)                            ? &c.IconSelected
                                                                                     : nullptr;
        const SalIconPixels* image = nullptr;
        SalIconPixels rowIcon;
        if (isUpDir && colors_.upDirIcon32.IsValid() && colors_.upDirIcon32.size == icon)
            image = &colors_.upDirIcon32;
        else if (!isUpDir && RowIconImage(index, rowIcon) && rowIcon.size == icon)
            image = &rowIcon;
        else if (row.kind != PaneRowKind::File && colors_.folderIcon32.IsValid() && colors_.folderIcon32.size == icon)
            image = &colors_.folderIcon32;
        if (image != nullptr)
            DrawRowIcon(area, x + cell.iconX, y + cell.iconY, *image, c.NormalBk, tint,
                        colors_.iconTincture && (state & PaneIconHidden) != 0);
        if (const SalIconPixels* overlay = GridOverlay(index, state))
            DrawRowOverlay(area, x + cell.iconX, y + cell.iconY, *overlay);

        const QColor boxBk = ToQColor(selected ? (focused ? c.FocSelBk : c.SelectedBk) : focused ? c.FocusedBk : c.NormalBk);
        const QColor nameText =
            ToQColor(selected ? (focused ? c.FocSelText : c.SelectedText) : focused ? c.FocusedText : c.NormalText);
        const QRect box(x + cell.boxLeft, y + cell.boxTop, cell.boxRight - cell.boxLeft, cell.boxBottom - cell.boxTop);
        const QRect inside = focused ? box.adjusted(1, 1, -1, -1) : box;
        const QRect shown = inside.intersected(LogicalImageRect(area));
        if (!shown.isEmpty())
        {
            QImage text = MakePaintImage(shown.size(), area.devicePixelRatio());
            text.fill(boxBk);
            const std::wstring line1 = isUpDir ? std::wstring() : PaneIconsLabelLine(ShownName(row).c_str(), 0, label.line1Length, label.line1Ellipsis);
            const int textY = y + cell.textY - shown.top();
            if (!line1.empty())
                text_.DrawPlain(text, x + (iconsWidth_ - label.line1Width) / 2 - shown.left(), textY, line1, nameText);
            if (twoLines)
            {
                const std::wstring line2 =
                    PaneIconsLabelLine(ShownName(row).c_str(), label.line2Start, label.line2Length, label.line2Ellipsis);
                text_.DrawPlain(text, x + (iconsWidth_ - label.line2Width) / 2 - shown.left(), textY + fontHeight, line2, nameText);
            }
            paintedMissingGlyphs_ += text_.MissingGlyphs(row.name);
            QPainter(&area).drawImage(shown.topLeft(), text);
        }
        if (focused)
        {
            QPainter painter(&area);
            PaintFocusFrame(painter, box.left(), box.top(), box.width(), box.height(), selected);
        }
    }
}

void QtPanelItemsBox::PaintThumbnails(QImage& area) const
{
    const FileListColors& c = colors_.fileList;
    const int fontHeight = text_.Metrics().height;
    const int icon = PaneThumbnailIconSize;
    const PaneGridMetrics m = GridMetrics();
    const int count = model_.RowCount();
    const int areaHeight = LogicalImageSize(area).height();
    for (int index = std::max(0, top_ / std::max(1, iconsHeight_)) * m.columns; index < count; index++)
    {
        int x = 0, y = 0;
        PaneGridItemOrigin(index, top_, m.columns, iconsWidth_, iconsHeight_, x, y);
        if (y >= areaHeight)
            break;
        const PaneRowValue& row = model_.Row(index);
        const bool focused = index == caret_ && focusVisible_;
        const bool selected = Selected(index);
        const bool isUpDir = row.kind == PaneRowKind::UpDir;

        PaneIconsLabel label;
        if (isUpDir)
            label.maxWidth = label.line1Width = thumbnailSize_;
        else
            label = IconsLabel(index);
        const bool twoLines = label.line2Length > 0 || label.line2Ellipsis;

        QImage thumbnail;
        const bool hasThumbnail = !isUpDir && row.kind == PaneRowKind::File && RowThumbnail(index, thumbnail);
        const int imageWidth = hasThumbnail ? thumbnail.width() : icon, imageHeight = hasThumbnail ? thumbnail.height() : icon;
        const PaneThumbnailsCell cell = PaneThumbnailsCellLayout(iconsWidth_, iconsHeight_, 43, thumbnailSize_, imageWidth, imageHeight,
                                                                 fontHeight, label.maxWidth, twoLines, selected || focused);

        const SalRgb& pen = selected ? (focused ? c.ThumbnailFocSel : c.ThumbnailSelected) : focused ? c.ThumbnailFocused : c.ThumbnailNormal;
        {
            QPainter painter(&area);
            auto outline = [&painter, &pen](int l, int t, int r, int b) {
                if (r <= l || b <= t)
                    return;
                const QColor color = ToQColor(pen);
                painter.fillRect(QRect(l, t, r - l, 1), color);
                painter.fillRect(QRect(l, b - 1, r - l, 1), color);
                painter.fillRect(QRect(l, t, 1, b - t), color);
                painter.fillRect(QRect(r - 1, t, 1, b - t), color);
            };
            outline(x + cell.frameLeft, y + cell.frameTop, x + cell.frameRight, y + cell.frameBottom);
            if (cell.thick)
                outline(x + cell.frameLeft + 1, y + cell.frameTop + 1, x + cell.frameRight - 1, y + cell.frameBottom - 1);
            if (hasThumbnail)
                painter.drawImage(x + cell.imageX, y + cell.imageY, thumbnail);
        }
        if (!hasThumbnail)
        {
            const SalIconPixels* image = nullptr;
            SalIconPixels rowIcon;
            if (isUpDir && colors_.upDirIcon48.IsValid() && colors_.upDirIcon48.size == icon)
                image = &colors_.upDirIcon48;
            else if (!isUpDir && RowIconImage(index, rowIcon) && rowIcon.size == icon)
                image = &rowIcon;
            else if (row.kind != PaneRowKind::File && colors_.folderIcon48.IsValid() && colors_.folderIcon48.size == icon)
                image = &colors_.folderIcon48;
            if (image != nullptr)
                DrawRowIcon(area, x + cell.imageX, y + cell.imageY, *image, c.NormalBk, nullptr);
        }
        {
            const std::uint32_t state = PaneIconStateOf(row.hidden, CutToClip(row.name), selected, focused, isUpDir, row.link,
                                                        row.offline, row.kind == PaneRowKind::Dir && row.shared);
            const SalIconPixels* const shell = ShellOverlay(index, 48);
            const SalIconPixels* overlay = shell != nullptr             ? shell
                                           : (state & PaneIconShared)   ? &colors_.sharedOverlay48
                                           : (state & PaneIconShortcut) ? &colors_.shortcutOverlay48
                                           : (state & PaneIconOffline)  ? &colors_.offlineOverlay48
                                                                        : nullptr;
            const int inset = cell.thick ? 2 : 1;
            if (overlay != nullptr && overlay->IsValid() && overlay->size == 48)
                DrawRowOverlay(area, x + cell.frameLeft + inset, y + cell.frameBottom - inset - 48, *overlay);
        }

        const QColor boxBk = ToQColor(selected ? (focused ? c.FocSelBk : c.SelectedBk) : focused ? c.FocusedBk : c.NormalBk);
        const QColor nameText =
            ToQColor(selected ? (focused ? c.FocSelText : c.SelectedText) : focused ? c.FocusedText : c.NormalText);
        const QRect box(x + cell.boxLeft, y + cell.boxTop, cell.boxRight - cell.boxLeft, cell.boxBottom - cell.boxTop);
        const QRect inside = focused ? box.adjusted(1, 1, -1, -1) : box;
        const QRect shown = inside.intersected(LogicalImageRect(area));
        if (!shown.isEmpty())
        {
            QImage text = MakePaintImage(shown.size(), area.devicePixelRatio());
            text.fill(boxBk);
            const std::wstring line1 = isUpDir ? std::wstring() : PaneIconsLabelLine(ShownName(row).c_str(), 0, label.line1Length, label.line1Ellipsis);
            const int textY = y + cell.textY - shown.top();
            if (!line1.empty())
                text_.DrawPlain(text, x + (iconsWidth_ - label.line1Width) / 2 - shown.left(), textY, line1, nameText);
            if (twoLines)
            {
                const std::wstring line2 =
                    PaneIconsLabelLine(ShownName(row).c_str(), label.line2Start, label.line2Length, label.line2Ellipsis);
                text_.DrawPlain(text, x + (iconsWidth_ - label.line2Width) / 2 - shown.left(), textY + fontHeight, line2, nameText);
            }
            paintedMissingGlyphs_ += text_.MissingGlyphs(row.name);
            QPainter(&area).drawImage(shown.topLeft(), text);
        }
        if (focused)
        {
            QPainter painter(&area);
            PaintFocusFrame(painter, box.left(), box.top(), box.width(), box.height(), selected);
        }
    }
}

bool QtPanelItemsBox::RowThumbnail(int row, QImage& image) const
{
    if (row < 0 || row >= static_cast<int>(rowIcons_.size()) || iconReader_ == nullptr)
        return false;
    QtPanelIconReader::Thumbnail t;
    if (rowIcons_[static_cast<size_t>(row)].thumbnail < 0 ||
        !iconReader_->ThumbnailOf(iconGeneration_, rowIcons_[static_cast<size_t>(row)].thumbnail, t))
        return false;
    image = QImage(t.width, t.height, QImage::Format_RGB32);
    for (int y = 0; y < t.height; y++)
    {
        QRgb* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < t.width; x++)
            line[x] = 0xFF000000u | (t.pixels[static_cast<size_t>(y) * t.width + x] & 0xFFFFFFu);
    }
    return true;
}

void QtPanelItemsBox::SetThumbnailLoaders(std::function<bool(const std::wstring&)> loader, QtPanelIconReader::ReadThumbnail make)
{
    thumbnailLoader_ = std::move(loader);
    thumbnailMake_ = std::move(make);
}

void QtPanelItemsBox::SetThumbnailSize(int size)
{
    size = PaneThumbnailSizeValid(size);
    if (size == thumbnailSize_)
        return;
    thumbnailSize_ = size;
    setProperty("thumbnailSize", thumbnailSize_);
    if (!thumbs_)
        return;
    MeasureIcons();
    top_ = PaneGridEnsureVisibleTop(top_, std::max(0, caret_), GridMetrics().columns, iconsHeight_, FilesHeight(), false);
    CorrectBoundaries();
    UpdateScrollBars();
    StartIcons(false);
    TellVisibleIcons(true);
    update();
}

const SalIconPixels* QtPanelItemsBox::ShellOverlay(int row, int size) const
{
    if (const std::uint32_t mark = model_.Row(row).mark; mark != 0)
        return QtProviderMarkImage(mark, size);
    return iconReader_ != nullptr && QtHasIconOverlays() ? QtIconOverlayImage(iconReader_->Overlay(iconGeneration_, row), size) : nullptr;
}

const SalIconPixels* QtPanelItemsBox::GridOverlay(int row, std::uint32_t state) const
{
    if (const SalIconPixels* shell = ShellOverlay(row, 32))
        return shell;
    const SalIconPixels* overlay = (state & PaneIconShared)     ? &colors_.sharedOverlay32
                                   : (state & PaneIconShortcut) ? &colors_.shortcutOverlay32
                                   : (state & PaneIconOffline)  ? &colors_.offlineOverlay32
                                                                : nullptr;
    return overlay != nullptr && overlay->IsValid() && overlay->size == 32 ? overlay : nullptr;
}

void QtPanelItemsBox::PaintTiles(QImage& area) const
{
    const FileListColors& c = colors_.fileList;
    const int fontHeight = text_.Metrics().height;
    const int icon = 48;
    const PaneGridMetrics m = GridMetrics();
    const int count = model_.RowCount();
    const int areaHeight = LogicalImageSize(area).height();
    for (int index = std::max(0, top_ / std::max(1, iconsHeight_)) * m.columns; index < count; index++)
    {
        int x = 0, y = 0;
        PaneGridItemOrigin(index, top_, m.columns, iconsWidth_, iconsHeight_, x, y);
        if (y >= areaHeight)
            break;
        const PaneRowValue& row = model_.Row(index);
        const bool focused = index == caret_ && focusVisible_;
        const bool selected = Selected(index);
        const bool isUpDir = row.kind == PaneRowKind::UpDir;
        const TilesItem t = TilesTexts(index);
        const PaneTilesCell cell = PaneTilesCellLayout(iconsHeight_, icon, fontHeight, t.widthNeeded, t.count, focused);

        const std::uint32_t state = PaneIconStateOf(row.hidden, CutToClip(row.name), selected, focused, isUpDir, row.link, row.offline,
                                                    row.kind == PaneRowKind::Dir && row.shared);
        const SalRgb* tint = !colors_.iconTincture                                 ? nullptr
                             : (state & PaneIconFocused) && (state & PaneIconSelected) ? &c.IconFocSel
                             : (state & PaneIconFocused)                             ? &c.IconFocused
                             : (state & PaneIconSelected)                            ? &c.IconSelected
                                                                                     : nullptr;
        const SalIconPixels* image = nullptr;
        SalIconPixels rowIcon;
        if (isUpDir && colors_.upDirIcon48.IsValid() && colors_.upDirIcon48.size == icon)
            image = &colors_.upDirIcon48;
        else if (!isUpDir && RowIconImage(index, rowIcon) && rowIcon.size == icon)
            image = &rowIcon;
        else if (row.kind != PaneRowKind::File && colors_.folderIcon48.IsValid() && colors_.folderIcon48.size == icon)
            image = &colors_.folderIcon48;
        if (image != nullptr)
            DrawRowIcon(area, x + cell.iconX, y + cell.iconY, *image, c.NormalBk, tint,
                        colors_.iconTincture && (state & PaneIconHidden) != 0);
        if (const SalIconPixels* overlay = GridOverlay(index, state))
            DrawRowOverlay(area, x + cell.iconX, y + cell.iconY + 48 - 32, *overlay);

        const QColor boxBk = ToQColor(selected ? (focused ? c.FocSelBk : c.SelectedBk) : focused ? c.FocusedBk : c.NormalBk);
        const QColor ink = ToQColor(selected ? (focused ? c.FocSelText : c.SelectedText) : focused ? c.FocusedText : c.NormalText);
        std::vector<std::wstring> shown = {isUpDir ? std::wstring() : PaneTilesLineText(t.texts.name, t.lines[0])};
        if (!t.texts.size.empty())
            shown.push_back(PaneTilesLineText(t.texts.size, t.lines[1]));
        if (!t.texts.dateTime.empty())
            shown.push_back(PaneTilesLineText(t.texts.dateTime, t.lines[2]));
        auto fill = [&area](const QRect& r, const QColor& color) { QPainter(&area).fillRect(r, color); };
        int bandTop = cell.insideTop;
        for (size_t line = 0; line < shown.size(); line++)
        {
            fill(QRect(QPoint(x + cell.insideLeft, y + bandTop), QPoint(x + cell.insideRight - 1, y + cell.bandBottom[line] - 1)), boxBk);
            if (!shown[line].empty())
                text_.DrawPlain(area, x + cell.textX, y + cell.textY + static_cast<int>(line) * fontHeight, shown[line], ink);
            bandTop = cell.bandBottom[line];
        }
        paintedMissingGlyphs_ += text_.MissingGlyphs(row.name);
        if (focused)
        {
            QPainter painter(&area);
            PaintFocusFrame(painter, x + cell.boxLeft, y + cell.boxTop, cell.boxRight - cell.boxLeft, cell.boxBottom - cell.boxTop,
                            selected);
        }
    }
}

void QtPanel::SetLiveInformation(const std::wstring& noFilesFound)
{
    liveInformation_ = true;
    noFilesFound_ = noFilesFound;
}

void QtPanel::SetInformation(const std::wstring& text, bool assigned)
{
    information_ = text;
    informationAssigned_ = assigned;
    if (items_->SelectedCount() == 0)
        statusLine_->SetText(text, assigned);
}

QtPanel::QtPanel(const QtPanelSpec& spec, const QtPanelColors& colors, const std::wstring& name,
                 const QtAccessibleNames& names, QWidget* parent)
    : QWidget(parent),
      spec_(spec),
      colors_(colors),
      name_(name)
{
    statusLine_ = new QtInformationLine(colors.directoryLine, colors.envFont, names.informationLine, this);
    directoryLine_ = new QtDirectoryLine(colors.directoryLine, colors.envFont, names, this);
    tabStrip_ = new QtPanelTabStrip(colors.directoryLine, colors.envFont, this);
    spec_.directoryLineHeight = directoryLine_->NeededHeight();
    spec_.statusLineHeight = statusLine_->NeededHeight();
    items_ = new QtPanelItemsBox(colors, names, this);
    items_->SetAccessibleName(names.fileList);
    statusLine_->setObjectName("statusLine");
    items_->SetSelectionChanged([this]() {
        if (syncError_ && !syncError_->isHidden())
            return;
        const std::wstring summary = items_->SelectionSummary();
        if (!summary.empty())
            statusLine_->SetText(summary, true);
        else if (liveInformation_)
        {
            std::vector<sally::unicode::WideTextRange> placements;
            const std::wstring text = items_->CaretInformation(noFilesFound_, &placements);
            statusLine_->SetText(text, true, placements);
        }
        else
            statusLine_->SetText(information_, informationAssigned_);
    });
    directoryLine_->setObjectName("directoryLine");
    items_->setObjectName("items");
    statusLine_->setVisible(spec.statusLine);
    directoryLine_->setVisible(spec.directoryLine);
    items_->SetStatusLineVisible(spec.statusLine);
    items_->SetHeaderLineVisible(spec.headerLine);
}

PanelLines QtPanel::Lines() const
{
    return {spec_.directoryLine, items_->HeaderLineVisible(), spec_.statusLine};
}

void QtPanel::SetLines(const PanelLines& lines)
{
    const bool relayout = spec_.directoryLine != lines.directoryLine || spec_.statusLine != lines.statusLine;
    spec_.directoryLine = lines.directoryLine;
    spec_.statusLine = lines.statusLine;
    directoryLine_->setVisible(lines.directoryLine);
    statusLine_->setVisible(lines.statusLine);
    items_->SetStatusLineVisible(lines.statusLine);
    items_->SetHeaderLineVisible(lines.headerLine);
    if (relayout)
    {
        LayoutRows();
        update();
    }
}

void QtPanel::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    LayoutRows();
}

void QtPanel::RefreshTabStrip(bool alwaysShow)
{
    const auto& active = tabStrip_->tabs.ActiveTab();
    const bool show = alwaysShow || tabStrip_->tabs.Count() > 1 || active.Role == tabs::TabRole::Tree || active.PairKey;
    if (show == tabStrip_->isHidden())
    {
        tabStrip_->setVisible(show);
        LayoutRows();
        update();
    }
    tabStrip_->Refresh();
}

void QtPanel::LayoutRows()
{
    const int tabs = tabStrip_->isHidden() ? 0 : tabStrip_->NeededHeight();
    const PanelLayout layout =
        ComputePanelLayout(height() - tabs, spec_.directoryLine ? spec_.directoryLineHeight : 0,
                           spec_.statusLine ? spec_.statusLineHeight : 0);
    const int w = width();
    tabStrip_->setGeometry(0, 0, w, tabs);
    directoryLine_->setGeometry(0, tabs + layout.directoryLine.y, w, layout.directoryLine.height);
    items_->setGeometry(0, tabs + layout.items.y, w, layout.items.height);
    if (tree_)
        tree_->setGeometry(items_->geometry());
    if (syncError_)
        syncError_->setGeometry(items_->geometry());
    statusLine_->setGeometry(0, tabs + layout.statusLine.y, w, layout.statusLine.height);
}

QtFolderTreePane* QtPanel::ShowTreePane()
{
    if (!tree_)
        tree_ = new QtFolderTreePane(colors_, this);
    tree_->setGeometry(items_->geometry());
    items_->hide();
    tree_->show();
    return tree_;
}

QtSyncErrorPane* QtPanel::ShowSyncError()
{
    if (!syncError_)
        syncError_ = new QtSyncErrorPane(colors_.envFont, this);
    items_->setEnabled(false);
    items_->hide();
    syncError_->setGeometry(items_->geometry());
    syncError_->show();
    return syncError_;
}

void QtPanel::HideSyncError()
{
    if (!syncError_ || syncError_->isHidden())
        return;
    syncError_->hide();
    items_->setEnabled(true);
    items_->setVisible(!tree_ || tree_->isHidden());
    const auto summary = items_->SelectionSummary();
    std::vector<sally::unicode::WideTextRange> placements;
    const auto value = summary.empty() ? items_->CaretInformation(noFilesFound_, &placements) : summary;
    statusLine_->SetText(value, true, placements);
}

void QtPanel::HideTreePane()
{
    if (tree_ && !tree_->isHidden())
    {
        const bool focused = tree_->hasFocus();
        tree_->hide();
        tree_->Park();
        items_->show();
        if (focused)
            window()->setFocus(Qt::OtherFocusReason);
    }
}

void QtPanel::paintEvent(QPaintEvent* event)
{
    (void)event;
    if (!spec_.directoryLine)
    {
        QPainter painter(this);
        painter.fillRect(0, tabStrip_->isHidden() ? 0 : tabStrip_->NeededHeight(), width(), HiddenDirectoryLineStrip, colors_.dialogFace);
    }
}

PaneQuickSearchRows QtPanelItemsBox::QuickSearchRows() const
{
    PaneQuickSearchRows rows;
    rows.count = model_.RowCount();
    rows.dirCount = static_cast<int>(model_.Generation().rows.dirCount);
    rows.name = [this](int i) { return model_.Row(i).kind == PaneRowKind::UpDir ? L".." : model_.Row(i).name.c_str(); };
    rows.hasExtension = [this, rows](int i) {
        const std::wstring& name = model_.Row(i).name;
        if (i < rows.dirCount)
            return name.find(L'.') != std::wstring::npos;
        const size_t dot = name.rfind(L'.');
        return dot != std::wstring::npos && dot > 0 && dot + 1 < name.size();
    };
    return rows;
}

bool QtPanelItemsBox::QuickSearchKey(QKeyEvent* event)
{
    const Qt::KeyboardModifiers m = event->modifiers();
    const bool shift = (m & Qt::ShiftModifier) != 0, ctrl = (m & Qt::ControlModifier) != 0,
               alt = (m & Qt::AltModifier) != 0, keypad = (m & Qt::KeypadModifier) != 0;
    const int key = event->key();
    std::wstring typed;
    const QString text = event->text();
    if (!ctrl && !alt && !keypad && !text.isEmpty() &&
        !(shift && ((key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9))))
    {
        typed = text.toStdWString();
        for (wchar_t c : typed)
            if (c < 0x20 || c == 0x7F)
                typed.clear();
    }
    if (redirectTyping_)
    {
        std::wstring held = typed;
        if (alt && !ctrl)
        {
            held = text.toStdWString();
            if (held.empty() && key >= Qt::Key_A && key <= Qt::Key_Z)
                held = std::wstring(1, static_cast<wchar_t>((shift ? L'A' : L'a') + (key - Qt::Key_A)));
            if (!shift && key >= Qt::Key_0 && key <= Qt::Key_9)
                return false;
        }
        if (RedirectTyped(held, ctrl, alt))
            return true;
    }
    if (!quickSearch_)
        return QuickSearchTyped(typed);
    const MaskFolds folds = QtPlatformMaskFolds();
    const PaneQuickSearchRows rows = QuickSearchRows();
    int row = caret_;
    switch (key)
    {
    case Qt::Key_Escape:
        EndQuickSearch();
        return true;
    case Qt::Key_Insert:
        EndQuickSearch();
        return false;
    case Qt::Key_Backspace:
        if (shift || ctrl)
            return false;
        PaneQuickSearchBackspace(rows, quickSearchState_, caret_, folds.foldChar);
        QuickSearchMoved(caret_);
        return true;
    case Qt::Key_Left:
    case Qt::Key_Right:
        if (alt)
        {
            EndQuickSearch();
            return false;
        }
        if (key == Qt::Key_Left)
            PaneQuickSearchLeft(quickSearchState_);
        else if (caret_ >= 0 && caret_ < model_.RowCount())
            PaneQuickSearchRight(quickSearchState_, rows.name(caret_), model_.Row(caret_).kind == PaneRowKind::UpDir);
        QuickSearchMoved(caret_);
        return true;
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        if (ctrl)
            return false;
        [[fallthrough]];
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
    {
        PaneQuickSearchMoveInput move;
        move.key = key == Qt::Key_Up       ? PaneQuickSearchKey::Up
                   : key == Qt::Key_Down     ? PaneQuickSearchKey::Down
                   : key == Qt::Key_PageUp   ? PaneQuickSearchKey::PageUp
                   : key == Qt::Key_PageDown ? PaneQuickSearchKey::PageDown
                   : key == Qt::Key_Home     ? PaneQuickSearchKey::Home
                                             : PaneQuickSearchKey::End;
        move.shift = shift;
        move.ctrl = ctrl;
        move.alt = alt;
        move.caret = caret_;
        move.count = model_.RowCount();
        if (brief_)
        {
            const PaneBriefMetrics m = BriefMetrics();
            move.pageSpan = std::max(1, m.entireColumnsCount) * std::max(1, m.entireItemsInColumn);
        }
        else if (icons_)
        {
            const PaneGridMetrics m = GridMetrics();
            move.pageSpan = std::max(1, m.columns) * std::max(1, m.entireRows);
        }
        else
            move.pageSpan = EntireRows();
        move.find = [&](int from, bool next, bool skip) {
            return PaneQuickSearchFind(rows, quickSearchState_, from, next, skip, false, folds.foldChar);
        };
        PaneSelectionRows selection = SelectionRows();
        PaneSelectionChange marked;
        move.mark = [&](int r) {
            if (!(r == 0 && selection.upDirFirst) && selection.get(r) != shiftPolarity_)
                marked.Merge(PaneSetSel(selection, shiftPolarity_, r));
        };
        move.notify = [] {};
        move.selected = [this](int r) { return Selected(r); };
        row = PaneQuickSearchMove(move);
        if (marked.Changed())
            Changed(marked);
        QuickSearchMoved(row);
        return true;
    }
    default:
        break;
    }
    if (!typed.empty())
        return QuickSearchTyped(typed);
    return false;
}

bool QtPanelItemsBox::RedirectTyped(const std::wstring& typed, bool ctrl, bool alt)
{
    const bool redirect = redirectTyping_ != nullptr && (!redirectAvailable_ || redirectAvailable_());
    switch (PaneQuickSearchRoute(redirect, ctrl, alt, quickSearch_, typed, model_.RowCount() > 0))
    {
    case PaneTypedKeyRoute::CommandLine:
        redirectTyping_(typed);
        return true;
    case PaneTypedKeyRoute::QuickSearch:
        QuickSearchTyped(typed);
        return true;
    default:
        return false;
    }
}

bool QtPanelItemsBox::QuickSearchTyped(const std::wstring& typed)
{
    for (wchar_t c : typed)
        if (c < 0x20 || c == 0x7F)
            return false;
    if (typed.empty() || model_.RowCount() == 0 || (!quickSearch_ && typed == L" "))
        return false;
    const MaskFolds folds = QtPlatformMaskFolds();
    const int index = PaneQuickSearchType(QuickSearchRows(), quickSearchState_, caret_, typed, folds.foldChar);
    if (!quickSearch_)
    {
        if (xOffset_ != 0)
        {
            xOffset_ = 0;
            header_->SetXOffset(0);
        }
        quickSearch_ = true;
        if (caretBlink_ == nullptr)
        {
            caretBlink_ = new QTimer(this);
            QObject::connect(caretBlink_, &QTimer::timeout, this, [this] {
                caretShown_ = !caretShown_;
                update();
            });
        }
        caretBlink_->start(std::max(100, QApplication::cursorFlashTime() / 2));
    }
    QuickSearchMoved(index >= 0 ? index : caret_);
    return true;
}

void QtPanelItemsBox::QuickSearchMoved(int row)
{
    MoveCaret(row);
    caretShown_ = true;
    if (caretBlink_ != nullptr && caretBlink_->isActive())
        caretBlink_->start();
    PublishQuickSearch();
    update();
}

void QtPanelItemsBox::EndQuickSearch()
{
    if (!quickSearch_)
        return;
    quickSearch_ = false;
    quickSearchState_ = PaneQuickSearchState();
    if (caretBlink_ != nullptr)
        caretBlink_->stop();
    PublishQuickSearch();
    update();
}

void QtPanelItemsBox::PublishQuickSearch()
{
    setProperty("quickSearch", quickSearch_);
    setProperty("quickSearchMask", QString::fromStdWString(quickSearchState_.mask));
    setProperty("quickSearchMatched", QString::fromStdWString(quickSearchState_.matched));
    const QRect r = quickSearch_ ? QuickSearchCaretRect() : QRect();
    setProperty("quickSearchCaret", QVariantList{r.left(), r.top(), r.left() + r.width(), r.top() + r.height()});
    if (quickSearch_ && !r.isEmpty())
    {
        PlaceSystemCaret(this, r);
        NotifyAccessibleTextCaret(this, caret_, static_cast<int>(quickSearchState_.matched.size()));
    }
    else
        RemoveSystemCaret(this);
}

bool QtPanelItemsBox::AccessibleTextCaret(int index, std::wstring& text, int& offset, SalAccessibleRect& caret) const
{
    if (!quickSearch_ || index != caret_ || index < 0 || index >= model_.RowCount())
        return false;
    const QRect r = QuickSearchCaretRect();
    if (r.isEmpty())
        return false;
    text = ShownName(model_.Row(index));
    offset = static_cast<int>(quickSearchState_.matched.size());
    caret = SalAccessibleRect{r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
    return true;
}

QRect QtPanelItemsBox::QuickSearchCaretRect() const
{
    if (caret_ < 0 || caret_ >= model_.RowCount() || widths_.empty())
        return QRect();
    const PaneRowValue& row = model_.Row(caret_);
    if (icons_)
    {
        const std::wstring name = row.kind == PaneRowKind::UpDir ? std::wstring() : ShownName(row);
        const size_t matched = std::min(quickSearchState_.matched.size(), name.size());
        const int width = text_.PlainWidth(name.substr(0, matched));
        int itemX = 0, itemY = 0, x = 0, y = 0;
        PaneGridItemOrigin(caret_, top_, GridMetrics().columns, iconsWidth_, iconsHeight_, itemX, itemY);
        if (tiles_)
            PaneTilesQuickSearchCaret(itemX, itemY, 48, PaneTilesMaxTextWidth(iconsWidth_, 48), text_.Metrics().height,
                                      TilesTexts(caret_).count, width, x, y);
        else
            PaneIconsQuickSearchCaret(itemX, itemY, iconsWidth_, thumbs_ ? 3 + thumbnailSize_ + 2 : 2 + 32,
                                      IconsLabel(caret_).line1Width, width, x, y);
        return QRect(1 + layout_.files.left + x, 1 + layout_.files.top + y, 2, text_.Metrics().height);
    }
    const std::wstring name = row.kind == PaneRowKind::UpDir ? std::wstring() : ShownName(row);
    const int icon = 16;
    const int nameWidth = brief_ ? briefWidth_ : widths_[0];
    const PaneQuickSearchCaretText t = PaneQuickSearchCaretMeasure(
        row.kind != PaneRowKind::File, false, !brief_, false, static_cast<int>(name.size()), static_cast<int>(name.size()),
        false, static_cast<int>(std::min(quickSearchState_.matched.size(), name.size())), nameWidth, icon);
    const int width = text_.PlainWidth(name.substr(static_cast<size_t>(t.from), static_cast<size_t>(t.count)));
    int itemX = 0, itemY = (caret_ - top_) * RowHeight();
    if (brief_)
        PaneBriefItemOrigin(caret_, top_, BriefMetrics().entireItemsInColumn, briefWidth_, RowHeight(), itemX, itemY);
    const int x = PaneQuickSearchCaretX(itemX, icon, width, t, !brief_, nameWidth, xOffset_);
    const int y = itemY + 2;
    return QRect(1 + layout_.files.left + x, 1 + layout_.files.top + y, 2, text_.Metrics().height);
}

void QtPanelItemsBox::SetQuickRename(std::function<void(int, const std::wstring&, RenameDone)> commit,
                                     std::function<bool()> renames, std::function<void(bool)> editing)
{
    renameCommit_ = std::move(commit);
    renames_ = std::move(renames);
    renameEditing_ = std::move(editing);
}

void QtPanelItemsBox::KillQuickRenameTimer()
{
    if (renameTimer_ != nullptr)
        renameTimer_->stop();
}

PaneQuickRenameRect QtPanelItemsBox::LabelRect(int row) const
{
    PaneQuickRenameRect r;
    if (row < 0 || row >= model_.RowCount() || widths_.empty())
        return r;
    if (icons_)
    {
        int x = 0, y = 0, left = 0, top = 0, right = 0, bottom = 0;
        PaneGridItemOrigin(row, top_, GridMetrics().columns, iconsWidth_, iconsHeight_, x, y);
        if (tiles_)
        {
            const TilesItem t = TilesTexts(row);
            const PaneTilesCell c = PaneTilesCellLayout(iconsHeight_, 48, text_.Metrics().height, t.widthNeeded, t.count, false);
            left = c.boxLeft, top = c.boxTop, right = c.boxRight, bottom = c.boxBottom;
        }
        else if (thumbs_)
        {
            const PaneIconsLabel label = IconsLabel(row);
            const PaneThumbnailsCell c =
                PaneThumbnailsCellLayout(iconsWidth_, iconsHeight_, 43, thumbnailSize_, 48, 48, text_.Metrics().height,
                                         label.maxWidth, label.line2Length > 0 || label.line2Ellipsis, false);
            left = c.boxLeft, top = c.boxTop, right = c.boxRight, bottom = c.boxBottom;
        }
        else
        {
            const PaneIconsLabel label = IconsLabel(row);
            const PaneIconsCell c = PaneIconsCellLayout(iconsWidth_, 32, 32, text_.Metrics().height, label.maxWidth,
                                                        label.line2Length > 0 || label.line2Ellipsis);
            left = c.boxLeft, top = c.boxTop, right = c.boxRight, bottom = c.boxBottom;
        }
        r.left = 1 + layout_.files.left + x + left;
        r.top = 1 + layout_.files.top + y + top;
        r.right = 1 + layout_.files.left + x + right;
        r.bottom = 1 + layout_.files.top + y + bottom;
        return r;
    }
    const int icon = 16;
    const PaneRowValue& value = model_.Row(row);
    const bool upDir = value.kind == PaneRowKind::UpDir;
    const int width = PaneLabelWidth(!brief_, upDir, icon, upDir ? 0 : text_.PlainWidth(ShownName(value)),
                                     brief_ ? briefWidth_ : widths_[0], ItemWidth());
    int x = 0, y = (row - top_) * RowHeight();
    if (brief_)
        PaneBriefItemOrigin(row, top_, BriefMetrics().entireItemsInColumn, briefWidth_, RowHeight(), x, y);
    r.top = 1 + layout_.files.top + y;
    r.bottom = r.top + RowHeight();
    r.left = 1 + layout_.files.left + x + icon + 2 - xOffset_;
    r.right = r.left + width - icon - 2;
    return r;
}

void QtPanelItemsBox::BeginQuickRename(int row)
{
    const bool firstIsUpDir = model_.RowCount() > 0 && model_.Row(0).kind == PaneRowKind::UpDir;
    if (renameEdit_ != nullptr || !PaneQuickRenameCanBegin(renames_ && renames_(), row, model_.RowCount(), firstIsUpDir))
        return;
    if (renameElsewhere_ && renameElsewhere_(row))
        return;
    const PaneRowValue& value = model_.Row(row);
    const std::wstring name = ShownName(value);
    const int selectionEnd = PaneRenameFirstSelectionEnd(name, value.kind != PaneRowKind::File, renameSelectAll_);
    renameLabel_ = LabelRect(row);
    PaneQuickRenameRect r = renameLabel_;
    PaneQuickRenameEditorRect(r, text_.PlainWidth(name), text_.Metrics().height, renameLabel_.right - renameLabel_.left + 2,
                              1 + layout_.files.left, 1 + layout_.files.right);
    renameEdit_ = new QtQuickRenameEdit(*this, text_.Gdi());
    renameEdit_->setObjectName("quickRename");
    renameEdit_->setGeometry(r.left, r.top, r.right - r.left, r.bottom - r.top);
    if (renameEditing_)
        renameEditing_(true);
    renameEdit_->Start(name, selectionEnd);
    renameEdit_->show();
    renameFocusWas_ = focusVisible_;
    SetFocusVisible(false);
    setProperty("quickRename", true);
}

void QtPanelItemsBox::AdjustQuickRename()
{
    if (renameEdit_ == nullptr)
        return;
    const QRect g = renameEdit_->geometry();
    PaneQuickRenameRect r{g.left(), g.top(), g.left() + g.width(), g.top() + g.height()};
    PaneQuickRenameEditorRect(r, text_.PlainWidth(renameEdit_->Text()), text_.Metrics().height,
                              renameLabel_.right - renameLabel_.left + 2, 1 + layout_.files.left, 1 + layout_.files.right);
    renameEdit_->resize(r.right - r.left, g.height());
    renameEdit_->Layout();
}

bool QtPanelItemsBox::CommitQuickRename()
{
    if (renameEdit_ == nullptr)
        return true;
    if (renamePending_)
        return false;
    if (!renameCommit_)
    {
        EndQuickRename();
        return true;
    }
    renamePending_ = true;
    renameCloseEnabled_ = false;
    renameInCommit_ = true;
    renameResult_ = -1;
    renameCommit_(caret_, renameEdit_->Text(), [this](bool close) { RenameCommitted(close); });
    renameInCommit_ = false;
    return renameResult_ == 1;
}

void QtPanelItemsBox::RenameCommitted(bool close)
{
    renamePending_ = false;
    renameCloseEnabled_ = true;
    if (renameInCommit_)
        renameResult_ = close ? 1 : 0;
    if (renameEdit_ == nullptr)
        return;
    if (close)
        EndQuickRename();
    else
        renameEdit_->setFocus(Qt::OtherFocusReason);
}

void QtPanelItemsBox::CancelQuickRename()
{
    if (renameEdit_ != nullptr && renameCloseEnabled_)
        EndQuickRename();
}

void QtPanelItemsBox::EndQuickRename()
{
    QtQuickRenameEdit* edit = renameEdit_;
    renameEdit_ = nullptr;
    edit->hide();
    edit->deleteLater();
    setProperty("quickRename", false);
    if (renameFocusWas_)
        SetFocusVisible(true);
    if (renameEditing_)
        renameEditing_(false);
}

QtQuickRenameEdit::QtQuickRenameEdit(QtPanelItemsBox& box, const QtGdiText& font)
    : QWidget(&box),
      box_(box),
      font_(font)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setCursor(Qt::IBeamCursor);
}

void QtQuickRenameEdit::Layout()
{
    const int average =
        DialogBaseUnitsFromFont(font_.PlainWidth(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"), 0).x;
    leftMargin_ = rightMargin_ = average / 2;
    if (width() < leftMargin_ + rightMargin_ + average * 2)
        leftMargin_ = rightMargin_ = 0;
    if (leftMargin_ < 2)
        leftMargin_ = 2;
    inset_ = 2;
    top_ = height() >= font_.Metrics().height + 4 ? 2 : 0;
    line_.SetLayout(&font_, leftMargin_, rightMargin_, width() - 2 * inset_);
}

void QtQuickRenameEdit::Start(const std::wstring& text, int selectionEnd)
{
    Layout();
    line_.SetText(text);
    line_.SetSelection(0, selectionEnd);
    setFocus(Qt::OtherFocusReason);
    Publish();
    update();
}

void QtQuickRenameEdit::Publish()
{
    box_.setProperty("quickRenameText", QString::fromStdWString(line_.Text()));
    box_.setProperty("quickRenameSelection", QVariantList{line_.SelectionStart(), line_.SelectionEnd()});
    const QRect g = geometry();
    box_.setProperty("quickRenameRect", QVariantList{g.left(), g.top(), g.left() + g.width(), g.top() + g.height()});
}

bool QtQuickRenameEdit::event(QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride)
    {
        event->accept();
        return true;
    }
    return QWidget::event(event);
}

void QtQuickRenameEdit::keyPressEvent(QKeyEvent* event)
{
    event->accept();
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
    {
        box_.CommitQuickRename();
        return;
    }
    if (event->key() == Qt::Key_Escape)
    {
        box_.CancelQuickRename();
        return;
    }
    bool changed = false;
    line_.KeyPress(event->key(), event->modifiers(), event->text().toStdWString(), changed);
    if (changed)
        box_.AdjustQuickRename();
    Publish();
    update();
}

void QtQuickRenameEdit::mousePressEvent(QMouseEvent* event)
{
    event->accept();
    if (event->button() == Qt::LeftButton)
    {
        line_.Press(event->position().toPoint().x() - inset_);
        Publish();
        update();
    }
}

void QtQuickRenameEdit::mouseMoveEvent(QMouseEvent* event)
{
    if (line_.Selecting() && (event->buttons() & Qt::LeftButton))
    {
        line_.Move(event->position().toPoint().x() - inset_);
        Publish();
        update();
    }
}

void QtQuickRenameEdit::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
        line_.Release();
}

void QtQuickRenameEdit::focusInEvent(QFocusEvent* event)
{
    QWidget::focusInEvent(event);
    update();
}

void QtQuickRenameEdit::focusOutEvent(QFocusEvent* event)
{
    QWidget::focusOutEvent(event);
    update();
}

void QtQuickRenameEdit::paintEvent(QPaintEvent*)
{
    const QtControlColors& c = QtControls().Colors();
    QImage image = MakePaintImage(size(), devicePixelRatioF());
    image.fill(QColor(c.windowFrame.R, c.windowFrame.G, c.windowFrame.B));
    {
        QPainter painter(&image);
        painter.fillRect(1, 1, width() - 2, height() - 2, QColor(c.systemWindow.R, c.systemWindow.G, c.systemWindow.B));
    }
    const QRect format(inset_, top_, width() - 2 * inset_, height() - 2 * top_);
    line_.Paint(image, format, top_,
                {QColor(c.systemWindowText.R, c.systemWindowText.G, c.systemWindowText.B),
                 QColor(c.grayText.R, c.grayText.G, c.grayText.B), QColor(c.highlight.R, c.highlight.G, c.highlight.B),
                 QColor(c.highlightText.R, c.highlightText.G, c.highlightText.B)},
                hasFocus(), true);
    QPainter(this).drawImage(0, 0, image);
}

}
