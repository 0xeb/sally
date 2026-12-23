// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtIconTextBar.h"
#include "../platform/QtDpiImage.h"

#include "QtMenuPopup.h"
#include "QtSalSvg.h"
#include "../platform/QtShellIcons.h"
#include "common/ui/ToolBarLayout.h"

#include <QByteArray>
#include <QCursor>
#include <QFile>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace sally::qt
{
namespace
{
constexpr int IconSize = 16;

QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

SalIconPixels IcoFile(const QString& path)
{
    QFile file(path);
    const QByteArray data = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    SalIconPixels icon;
    ReadIcoFrame(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<size_t>(data.size()), IconSize,
                 icon);
    return icon;
}

SalIconPixels ItemIcon(const QtIconTextBarSpec::Item& item);
}

SalIconPixels QtIconTextBarItemIcon(const QtIconTextBarSpec::Item& item)
{
    return ItemIcon(item);
}

namespace
{
SalIconPixels ItemIcon(const QtIconTextBarSpec::Item& item)
{
    SalIconPixels icon;
    if (!item.stock.empty())
        return IcoFile(QStringLiteral(":/sally/stock/") + QString::fromStdString(item.stock));
    std::wstring file;
    int index = 0;
    if (SplitUserMenuIcon(item.ownIcon, file, index) && QtFileOwnIcon(file, index, 16, icon))
        return icon;
    if (QtShellFileIcon(item.command, icon))
        return icon;
    if (item.iconFile.empty())
        return IcoFile(QStringLiteral(":/sally/stock/file"));
    return IcoFile(QString::fromStdString(item.iconFile));
}
}

QtIconTextBar::QtIconTextBar(const QtIconTextBarSpec& spec, const QtToolBarColors& colors,
                             const QtMenuFontSpec& envFont, QWidget* parent)
    : QWidget(parent),
      spec_(spec),
      colors_(colors),
      text_(envFont)
{
    setMouseTracking(true);
    hover_.SetOwner(this);
    setAttribute(Qt::WA_OpaquePaintEvent);
    QFile svg(QStringLiteral(":/sally/arrow-down"));
    const QByteArray arrowSvg = svg.open(QIODevice::ReadOnly) ? svg.readAll() : QByteArray();
    arrow_ = QtSalSvg::Rasterize(arrowSvg, colors.arrow);
    arrowGrayed_ = QtSalSvg::Rasterize(arrowSvg, colors.arrowGrayed);
    SetItems(spec_.items);
}

void QtIconTextBar::SetItems(const std::vector<QtIconTextBarSpec::Item>& items)
{
    hover_.Dismiss();
    if (hover_.Down())
        hover_.Release(-1);
    hover_.Leave();
    pressed_ = -1;
    spec_.items = items;
    items_.clear();
    const ToolBarPaddingSpec padding =
        spec_.kind == QtIconTextBarSpec::Kind::HotPaths ? HotPathsBarPadding() : UserMenuBarPadding();
    const int barHeight = NeededHeight();
    int offset = 0;
    for (const QtIconTextBarSpec::Item& s : spec_.items)
    {
        Item item;
        item.spec = s;
        item.offset = offset;
        if (s.separator)
        {
            item.width = ToolBarSeparatorWidth;
            item.height = barHeight;
        }
        else
        {
            ToolBarItemSpec in;
            in.image = true;
            in.imageWidth = IconSize;
            in.imageHeight = IconSize;
            in.text = spec_.labels && !s.name.empty();
            if (in.text)
            {
                std::wstring escaped;
                escaped.reserve(s.name.size());
                for (wchar_t ch : s.name)
                {
                    if (ch == L'&')
                        escaped.push_back(L'&');
                    escaped.push_back(ch);
                }
                in.textWidth = text_.TextWidth(escaped);
            }
            else
                in.textWidth = 0;
            in.fontHeight = text_.Metrics().height;
            in.innerDropDown = s.submenu;
            in.dropDownWidth = arrow_.width();
            const ToolBarItemLayout l = ComputeToolBarItem(in, padding);
            item.width = l.width;
            item.height = l.height;
            item.iconX = l.iconX;
            item.textX = l.textX;
            item.innerX = l.innerX;
            item.icon = ItemIcon(s);
        }
        offset += item.width;
        items_.push_back(item);
    }
    update();
}

void QtIconTextBar::SetUnavailable(bool unavailable)
{
    if (unavailable_ == unavailable)
        return;
    unavailable_ = unavailable;
    if (unavailable && hover_.Down())
        hover_.Release(-1);
    update();
}

int QtIconTextBar::NeededHeight() const
{
    return std::max(ToolBarNeededHeight(spec_.labels, text_.Metrics().height, false, 0, true, IconSize, 0),
                    ToolBarImageMargin + IconSize + ToolBarImageMargin);
}

void QtIconTextBar::paintEvent(QPaintEvent* event)
{
    (void)event;
    const int w = width(), h = height();
    if (w <= 0 || h <= 0)
        return;
    const qreal dpr = devicePixelRatioF();
    QImage image = MakePaintImage(size(), dpr);
    image.fill(ToQColor(colors_.face));
    for (size_t index = 0; index < items_.size(); index++)
    {
        const Item& item = items_[index];
        if (item.offset >= w)
            break;
        QImage cell = MakePaintImage(item.width, h, dpr);
        cell.fill(ToQColor(colors_.face));
        if (item.spec.separator)
        {
            const int x = ToolBarSeparatorX(item.width);
            QPainter painter(&cell);
            painter.fillRect(x, 1, 1, h - 2, ToQColor(colors_.separatorDark));
            if (!colors_.dark)
                painter.fillRect(x + 1, 1, 1, h - 2, ToQColor(colors_.separatorLight));
        }
        else
        {
            const int top = ToolBarItemTop(h, item.height);
            const ToolBarItemLook look = ToolBarItemLookFor(static_cast<int>(index) == hover_.Hot(), false,
                                                            static_cast<int>(index) == pressed_ || hover_.Pressed(static_cast<int>(index)), false, unavailable_, false,
                                                            false);
            const bool bodyDown = look.bodyDown;
            const int down = bodyDown ? 1 : 0;
            if (look.body != ToolBarFrame::None)
                QtDrawToolBarFrame(cell, 0, top, item.width, top + item.height, colors_, look.body);
            if (item.icon.IsValid())
            {
                const int x0 = item.iconX + down, y0 = ToolBarImageY(top, item.height, IconSize, bodyDown);
                const QSize cellLogical = LogicalImageSize(cell);
                std::vector<SalRgb> pixels(static_cast<size_t>(IconSize) * IconSize);
                for (int y = 0; y < IconSize; y++)
                    for (int x = 0; x < IconSize; x++)
                    {
                        const QRgb p = x0 + x < cellLogical.width() && y0 + y < cellLogical.height()
                                           ? LogicalPixel(cell, x0 + x, y0 + y)
                                           : 0;
                        pixels[static_cast<size_t>(y) * IconSize + x] = {static_cast<unsigned char>(qRed(p)),
                                                                         static_cast<unsigned char>(qGreen(p)),
                                                                         static_cast<unsigned char>(qBlue(p))};
                    }
                if (QtDrawIcon(item.icon, pixels))
                    for (int y = 0; y < IconSize; y++)
                        for (int x = 0; x < IconSize; x++)
                            if (x0 + x < cellLogical.width() && y0 + y < cellLogical.height())
                            {
                                const SalRgb& p = pixels[static_cast<size_t>(y) * IconSize + x];
                                SetLogicalPixel(cell, x0 + x, y0 + y, qRgb(p.R, p.G, p.B));
                            }
            }
            if (spec_.labels && !item.spec.name.empty())
            {
                const int y = top + down + item.height / 2 - text_.Metrics().height / 2;
                if (unavailable_)
                    text_.DrawPlain(cell, item.textX + 1, y + 1, item.spec.name, ToQColor(colors_.textHilight));
                text_.DrawPlain(cell, item.textX + down, y, item.spec.name, ToQColor(unavailable_ ? colors_.textShadow : colors_.text));
            }
            if (item.spec.submenu)
                QtSalSvg::Blend(cell, item.innerX + down, ToolBarDropDownY(top, item.height, arrow_.height()) + down,
                                unavailable_ ? arrowGrayed_ : arrow_);
        }
        QPainter(&image).drawImage(item.offset, 0, cell);
    }
    QPainter(this).drawImage(0, 0, image);
}

int QtIconTextBar::AccessibleItem(int index) const
{
    int found = -1;
    for (size_t i = 0; i < items_.size(); i++)
        if (!items_[i].spec.separator && ++found == index)
            return static_cast<int>(i);
    return -1;
}

SalAccessibleNode QtIconTextBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, spec_.accessibleName, {0, 0, width(), height()});
}

int QtIconTextBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

SalAccessibleNode QtIconTextBar::AccessibleChild(int index) const
{
    const int i = AccessibleItem(index);
    if (i < 0)
        return SalAccessibleNode();
    const Item& item = items_[static_cast<size_t>(i)];
    const int top = ToolBarItemTop(height(), item.height);
    const SalAccessibleRect rect = {item.offset, top, item.offset + item.width, top + item.height};
    if (spec_.kind == QtIconTextBarSpec::Kind::HotPaths)
        return AccessibleHotPathButton(item.spec.name, item.spec.command, spec_.press, rect);
    return AccessibleUserMenuButton(item.spec.name, item.spec.submenu ? std::wstring() : item.spec.command, spec_.press,
                                    unavailable_, rect);
}

void QtIconTextBar::SetPressed(int item)
{
    pressed_ = item;
    if (item == -1)
        hover_.Rehover(ItemAt(mapFromGlobal(QCursor::pos())));
    update();
}

int QtIconTextBar::ItemAt(const QPoint& local) const
{
    if (local.y() < 0 || local.y() >= height())
        return -1;
    for (size_t i = 0; i < items_.size(); i++)
        if (!items_[i].spec.separator && local.x() >= items_[i].offset && local.x() < items_[i].offset + items_[i].width)
            return static_cast<int>(i);
    return -1;
}

void QtIconTextBar::mouseMoveEvent(QMouseEvent* event)
{
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (hover_.Move(this, hit, [this](unsigned i) { return i < items_.size() ? items_[i].spec.command : std::wstring(); }))
        update();
    QWidget::mouseMoveEvent(event);
}

void QtIconTextBar::leaveEvent(QEvent* event)
{
    if (hover_.Leave())
        update();
    QWidget::leaveEvent(event);
}

void QtIconTextBar::mousePressEvent(QMouseEvent* event)
{
    hover_.Dismiss();
    if (QtMenuPopup::SwallowedPress(event) || unavailable_)
        return;
    const int x = mapFromGlobal(event->globalPosition().toPoint()).x();
    for (const Item& item : items_)
        if (item.spec.submenu && x >= item.offset && x < item.offset + item.width && dropDown_)
        {
            SetPressed(static_cast<int>(&item - &items_[0]));
            const int top = ToolBarItemTop(height(), item.height);
            dropDown_(item.spec, QRect(mapToGlobal(QPoint(item.offset, top)), QSize(item.width, item.height)));
            return;
        }
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (event->button() == Qt::LeftButton && hit != -1)
    {
        hover_.Press(hit);
        update();
        return;
    }
    QWidget::mousePressEvent(event);
}

void QtIconTextBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && hover_.Down())
    {
        const int clicked = hover_.Release(ItemAt(mapFromGlobal(event->globalPosition().toPoint())));
        update();
        if (clicked >= 0 && command_)
            command_(items_[static_cast<size_t>(clicked)].spec.id);
        return;
    }
    QWidget::mouseReleaseEvent(event);
}
}
