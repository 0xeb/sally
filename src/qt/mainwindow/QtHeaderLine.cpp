// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtHeaderLine.h"
#include "../platform/QtDpiImage.h"

#include "QtMainFrameSpec.h"

#include <QBitmap>
#include <QCursor>
#include <QFile>
#include <QMouseEvent>
#include <QPainter>

namespace sally::qt
{
QCursor QtCursorFromFile(const QString& path, Qt::CursorShape fallback)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QCursor(fallback);
    const QByteArray data = file.readAll();
    const auto* b = reinterpret_cast<const unsigned char*>(data.constData());
    const size_t n = static_cast<size_t>(data.size());
    auto u16 = [b](size_t at) { return static_cast<unsigned>(b[at] | b[at + 1] << 8); };
    auto u32 = [&u16](size_t at) { return static_cast<std::uint32_t>(u16(at) | u16(at + 2) << 16); };
    if (n < 22 || u16(2) != 2 || u16(4) < 1)
        return QCursor(fallback);
    const int hotX = static_cast<int>(u16(10)), hotY = static_cast<int>(u16(12));
    const size_t h = u32(18);
    if (h + 40 > n || u32(h) != 40 || u16(h + 14) != 1)
        return QCursor(fallback);
    const int w = static_cast<int>(u32(h + 4)), height = static_cast<int>(u32(h + 8)) / 2;
    const size_t stride = ((static_cast<size_t>(w) + 31) / 32) * 4;
    const size_t xorBits = h + 40 + 8, andBits = xorBits + stride * static_cast<size_t>(height);
    if (w <= 0 || height <= 0 || andBits + stride * static_cast<size_t>(height) > n)
        return QCursor(fallback);
    QImage bitmap(w, height, QImage::Format_MonoLSB), mask(w, height, QImage::Format_MonoLSB);
    bitmap.setColorCount(2);
    mask.setColorCount(2);
    bitmap.setColor(0, qRgb(255, 255, 255));
    bitmap.setColor(1, qRgb(0, 0, 0));
    mask.setColor(0, qRgb(255, 255, 255));
    mask.setColor(1, qRgb(0, 0, 0));
    for (int y = 0; y < height; y++)
        for (int x = 0; x < w; x++)
        {
            const size_t row = static_cast<size_t>(height - 1 - y) * stride;
            const bool xorBit = (b[xorBits + row + x / 8] >> (7 - x % 8)) & 1;
            const bool andBit = (b[andBits + row + x / 8] >> (7 - x % 8)) & 1;
            bitmap.setPixel(x, y, andBit ? (xorBit ? 1 : 0) : (xorBit ? 0 : 1));
            mask.setPixel(x, y, andBit ? 0 : 1);
        }
    return QCursor(QBitmap::fromImage(bitmap), QBitmap::fromImage(mask), hotX, hotY);
}

namespace
{
QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

QImage MappedArrows(const QtHeaderLineColors& colors)
{
    QImage source(QStringLiteral(":/sally/header-sort"));
    QImage mapped = source.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < mapped.height(); y++)
    {
        QRgb* line = reinterpret_cast<QRgb*>(mapped.scanLine(y));
        for (int x = 0; x < mapped.width(); x++)
        {
            const QRgb c = line[x] & 0xFFFFFF;
            if (c == 0xFF00FF)
                line[x] = colors.arrowFace.rgb();
            else if (c == 0xFFFFFF)
                line[x] = colors.arrowHighlight.rgb();
            else if (c == 0x808080)
                line[x] = colors.arrowShadow.rgb();
        }
    }
    return mapped;
}

QCursor SplitCursor()
{
    return QtCursorFromFile(QStringLiteral(":/sally/split-cursor"), Qt::SizeHorCursor);
}
}

QtHeaderLineColors QtHeaderLineColors::For(const MainFramePaletteColors& system, const MainFramePaletteColors& dark,
                                           SalRgb buttonText, bool darkTheme, SalRgb hotLight)
{
    QtHeaderLineColors c;
    c.hot = darkTheme ? QColor(120, 170, 255) : ToQColor(hotLight);
    c.face = ToQColor(darkTheme ? dark.Fill : system.Fill);
    c.highlight = ToQColor(darkTheme ? dark.LineDark : system.LineLight);
    c.shadow = ToQColor(darkTheme ? dark.LineDark : system.LineDark);
    c.text = darkTheme ? QColor(232, 232, 232) : ToQColor(buttonText);
    c.arrowFace = c.face;
    c.arrowHighlight = ToQColor(system.LineLight);
    c.arrowShadow = ToQColor(system.LineDark);
    return c;
}

QtHeaderLine::QtHeaderLine(const QtHeaderLineColors& colors, const QtMenuFontSpec& font, const QtAccessibleNames& names,
                           QWidget* parent)
    : QWidget(parent),
      colors_(colors),
      text_(font),
      fontSpec_(font),
      names_(names)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    arrows_ = MappedArrows(colors);
    setMouseTracking(true);
}

const QtGdiText& QtHeaderLine::PixelFont() const
{
    const qreal dpr=devicePixelRatioF();
    if(qFuzzyCompare(dpr,1.0)) return text_;
    if(!scaledFont_ || !qFuzzyCompare(fontDpr_,dpr))
    {
        auto font=fontSpec_;
        font.pixelSize=std::max(1,qRound(font.pixelSize*dpr));
        scaledFont_=std::make_unique<QtGdiText>(font);
        fontDpr_=dpr;
    }
    return *scaledFont_;
}

int QtHeaderLine::MinimumWidth(const QtHeaderColumns::Column& c,const std::wstring& extLabel) const
{
    const auto dpr=devicePixelRatioF();
    const auto& text=PixelFont();
    return qCeil(HeaderColumnMinWidth(text.PlainWidth(c.label),c.sortable,c.extInside,
                        c.extInside?text.PlainWidth(extLabel):0,HeaderSortPixels(qRound(96*dpr)))/dpr);
}

int QtHeaderLine::ExtSplit(const Column& c) const
{
    const auto dpr=devicePixelRatioF();
    return qCeil(HeaderExtPartLeft(PixelFont().PlainWidth(c.label),HeaderSortPixels(qRound(96*dpr)))/dpr);
}

bool QtHeaderLine::event(QEvent* event)
{
    const bool result=QWidget::event(event);
    if(event->type()==QEvent::DevicePixelRatioChange && dpiChanged) dpiChanged();
    return result;
}

void QtHeaderLine::SetColumns(const QtHeaderColumns& recording)
{
    columns_.clear();
    for (const QtHeaderColumns::Column& c : recording.columns)
    {
        Column column;
        column.label = c.label;
        column.sortable = c.sortable;
        column.sorted = c.sorted;
        column.ext = c.extInside;
        const int minWidth = MinimumWidth(c,recording.extLabel);
        column.width = std::max(c.width, minWidth);
        column.minWidth = minWidth;
        columns_.push_back(column);
    }
    extLabel_ = recording.extLabel;
    extSorted_ = recording.extSorted;
    reverse_ = recording.reverse;
    update();
}

void QtHeaderLine::SetWidths(const std::vector<int>& widths)
{
    for (size_t i = 0; i < columns_.size() && i < widths.size(); i++)
        columns_[i].width = widths[i];
    update();
}

void QtHeaderLine::SetFixed(const std::vector<bool>& fixed)
{
    fixed_ = fixed;
}

HeaderHitResult QtHeaderLine::HitTest(const QPoint& point) const
{
    std::vector<int> widths;
    std::vector<bool> fixed;
    for (size_t i = 0; i < columns_.size(); i++)
    {
        widths.push_back(columns_[i].width);
        fixed.push_back(i < fixed_.size() && fixed_[i]);
    }
    return HeaderHitTest(widths, fixed, xOffset_, point.x(), point.y(), width(), height());
}

bool QtHeaderLine::ExtPart(const HeaderHitResult& hit, int x) const
{
    if (hit.hit != HeaderHit::Item || hit.index != 0 || columns_.empty() || !columns_[0].ext)
        return false;
    return x - hit.columnLeft >= ExtSplit(columns_[0]);
}

void QtHeaderLine::Cancel()
{
    if (downIndex_ < 0 && hotIndex_ < 0)
        return;
    downIndex_ = -1;
    downVisible_ = false;
    hotIndex_ = -1;
    hotExt_ = false;
    setProperty("hot", -1);
    update();
}

void QtHeaderLine::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    if (dragIndex_ < 0)
        Cancel();
}

void QtHeaderLine::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint p = event->position().toPoint();
    if (dragIndex_ >= 0)
    {
        Column& column = columns_[static_cast<size_t>(dragIndex_)];
        const int width = HeaderDragWidth(dragLeft_, p.x(), column.minWidth);
        if (width != column.width)
        {
            column.width = width;
            update();
            if (dragged_)
                dragged_(dragIndex_, width, false);
        }
        return;
    }
    const HeaderHitResult hit = HitTest(p);
    if (downIndex_ >= 0)
    {
        const bool visible = hit.hit == HeaderHit::Item && hit.index == downIndex_;
        if (visible != downVisible_)
        {
            downVisible_ = visible;
            update();
        }
        return;
    }
    if (event->buttons() == Qt::NoButton)
        UpdateHot(p);
}

void QtHeaderLine::UpdateHot(const QPoint& point)
{
    const HeaderHitResult hit = HitTest(point);
    static const QCursor split = SplitCursor();
    if (hit.hit == HeaderHit::Divider)
        setCursor(split);
    else
        unsetCursor();
    int hot = -1;
    bool hotExt = false;
    if (hit.hit == HeaderHit::Item && hit.index >= 0 && hit.index < static_cast<int>(columns_.size()) &&
        columns_[static_cast<size_t>(hit.index)].sortable)
    {
        hot = hit.index;
        hotExt = ExtPart(hit, point.x());
    }
    if (hot != hotIndex_ || hotExt != hotExt_)
    {
        hotIndex_ = hot;
        hotExt_ = hotExt;
        setProperty("hot", hot < 0 ? -1 : hot * 2 + (hotExt ? 1 : 0));
        update();
    }
}

void QtHeaderLine::mousePressEvent(QMouseEvent* event)
{
    const HeaderHitResult hit = HitTest(event->position().toPoint());
    if (event->button() == Qt::LeftButton && hit.hit == HeaderHit::Divider && dragIndex_ < 0)
    {
        dragIndex_ = hit.index;
        dragLeft_ = hit.columnLeft;
    }
    if (event->button() == Qt::LeftButton && hit.hit == HeaderHit::Item && hit.index >= 0 &&
        hit.index < static_cast<int>(columns_.size()) && columns_[static_cast<size_t>(hit.index)].sortable)
    {
        hotIndex_ = -1;
        setProperty("hot", -1);
        downIndex_ = hit.index;
        downVisible_ = true;
        setProperty("pressed", downIndex_);
        update();
    }
}

void QtHeaderLine::mouseDoubleClickEvent(QMouseEvent* event)
{
    const HeaderHitResult hit = HitTest(event->position().toPoint());
    if (event->button() == Qt::LeftButton && hit.hit == HeaderHit::Item && hit.index >= 0 &&
        hit.index < static_cast<int>(columns_.size()) && columns_[static_cast<size_t>(hit.index)].sortable)
    {
        hotIndex_ = -1;
        setProperty("hot", -1);
        downIndex_ = hit.index;
        downVisible_ = true;
        setProperty("pressed", downIndex_);
        update();
    }
}

void QtHeaderLine::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        EndDrag();
        const QPoint p = event->position().toPoint();
        const HeaderHitResult hit = HitTest(p);
        const bool click = downIndex_ >= 0 && downVisible_ && hit.hit == HeaderHit::Item && hit.index >= 0 &&
                           hit.index < static_cast<int>(columns_.size());
        const bool ext = click && ExtPart(hit, p.x());
        const int index = hit.index;
        downIndex_ = -1;
        downVisible_ = false;
        setProperty("pressed", -1);
        Cancel();
        update();
        if (click && sortClicked_)
            sortClicked_(index, ext);
        UpdateHot(p);
        return;
    }
    if (event->button() == Qt::RightButton && menu_)
    {
        const HeaderHitResult hit = HitTest(event->position().toPoint());
        menu_(hit.hit == HeaderHit::None ? -1 : hit.index, event->globalPosition().toPoint());
    }
}

void QtHeaderLine::EndDrag()
{
    if (dragIndex_ < 0)
        return;
    const int index = dragIndex_;
    dragIndex_ = -1;
    if (dragged_)
        dragged_(index, columns_[static_cast<size_t>(index)].width, true);
}

void QtHeaderLine::paintEvent(QPaintEvent* event)
{
    (void)event;
    const qreal dpr = devicePixelRatioF();
    const QSize pixels(qRound(width()*dpr),qRound(height()*dpr));
    if (backBuffer_.size()!=pixels) backBuffer_=QImage(pixels,QImage::Format_RGB32);
    QImage& image = backBuffer_;
    image.fill(colors_.face);
    int x = -xOffset_;
    for (size_t i = 0; i <= columns_.size(); i++)
    {
        PaintItem(image, static_cast<int>(i), x);
        if (i < columns_.size())
            x += columns_[i].width;
    }
    QPainter(this).drawImage(rect(),image);
}

void QtHeaderLine::PaintItem(QImage& image, int index, int x) const
{
    const bool first = index == 0;
    const bool last = index == static_cast<int>(columns_.size());
    const auto dpr=devicePixelRatioF();
    const int right=qRound((x+(last?width():columns_[static_cast<size_t>(index)].width))*dpr);
    x=qRound(x*dpr);
    const int w=right-x,h=image.height();
    const QSize itemSize(std::max(w, 1), std::max(h, 1));
    if(itemBuffer_.size()!=itemSize) itemBuffer_=QImage(itemSize,QImage::Format_RGB32);
    QImage& item = itemBuffer_;
    item.fill(colors_.face);
    const auto& text=PixelFont();
    const int fontHeight=text.Metrics().height;
    if (!last)
    {
        const Column& column = columns_[static_cast<size_t>(index)];
        const int labelWidth = text.PlainWidth(column.label);
        const int arrow=HeaderSortPixels(qRound(96*dpr));
        const bool hot1 = hotIndex_ == index && (index > 0 || !hotExt_);
        const bool hot2 = hotIndex_ == index && index == 0 && hotExt_;
        text.DrawPlain(item, HeaderLabelInset, HeaderLabelY(h, fontHeight), column.label, hot1 ? colors_.hot : colors_.text);
        QPainter painter(&item);
        const int arrowSource = reverse_ ? HeaderSortBitmapWidth : 0;
        if (column.sorted)
        {
            painter.drawImage(QRect(HeaderSortArrowX(labelWidth,arrow),HeaderSortArrowY(h,arrow),arrow,arrow),arrows_,
                              QRect(arrowSource,0,HeaderSortBitmapWidth,HeaderSortBitmapHeight));
        }
        if (column.ext)
        {
            const int extWidth = text.PlainWidth(extLabel_);
            painter.end();
            text.DrawPlain(item, HeaderExtLabelX(labelWidth,arrow), HeaderLabelY(h, fontHeight), extLabel_,
                            hot2 ? colors_.hot : colors_.text);
            if (extSorted_)
            {
                QPainter p2(&item);
                p2.drawImage(QRect(HeaderExtSortArrowX(labelWidth,extWidth,arrow),HeaderSortArrowY(h,arrow),arrow,arrow),arrows_,
                             QRect(arrowSource,0,HeaderSortBitmapWidth,HeaderSortBitmapHeight));
            }
        }
    }
    {
        QPainter painter(&item);
        painter.fillRect(0, 0, w, 1, colors_.highlight);
        if (first)
            painter.fillRect(0, 0, 1, h, colors_.highlight);
        else
            painter.fillRect(0, 2, 1, h - 4, colors_.highlight);
        painter.fillRect(0, h - 1, w, 1, colors_.shadow);
        if (!last)
            painter.fillRect(w - 1, 2, 1, h - 4, colors_.shadow);
    }
    if (!last && downVisible_ && downIndex_ == index)
        item.invertPixels(QImage::InvertRgb);
    QPainter p(&image);
    BlitLogicalImage(p, QRect(x, 0, w, h), item, QRect(0, 0, w, h));
}

SalAccessibleNode QtHeaderLine::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::Client, std::wstring(), {0, 0, width(), height()});
}

int QtHeaderLine::AccessibleChildCount() const
{
    int count = 0;
    for (const Column& c : columns_)
        count += c.ext ? 2 : 1;
    return count;
}

void QtHeaderLine::SetXOffset(int xOffset)
{
    if (xOffset_ != xOffset)
    {
        xOffset_ = xOffset;
        setProperty("xOffset", xOffset_);
        update();
    }
}

SalAccessibleNode QtHeaderLine::AccessibleChild(int index) const
{
    int left = -xOffset_;
    for (const Column& c : columns_)
    {
        const int split = c.ext ? left + ExtSplit(c) : left + c.width;
        auto state = [this](bool sorted) {
            return sorted ? (reverse_ ? names_.sortedDescending : names_.sortedAscending) : std::wstring();
        };
        const std::wstring press = c.sortable ? names_.press : std::wstring();
        if (index == 0)
            return AccessibleColumnHeader(c.label, state(c.sorted), press, {left, 0, split, height()});
        index--;
        if (c.ext)
        {
            if (index == 0)
                return AccessibleColumnHeader(extLabel_, state(extSorted_), press, {split, 0, left + c.width, height()});
            index--;
        }
        left += c.width;
    }
    return SalAccessibleNode();
}
}
