// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginsBar.h"

#include "QtDriveBar.h"
#include "QtMenuPopup.h"
#include "QtSalSvg.h"
#include "../platform/QtShellIcons.h"
#include "common/ui/ToolBarLayout.h"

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
}

QtPluginsBar::QtPluginsBar(const QtPluginBarSpec& spec, const QtToolBarColors& colors, QWidget* parent)
    : QWidget(parent),
      spec_(spec),
      colors_(colors)
{
    setMouseTracking(true);
    hover_.SetOwner(this);
    setAttribute(Qt::WA_OpaquePaintEvent);
    QFile svg(QStringLiteral(":/sally/arrow-down"));
    arrow_ = QtSalSvg::Rasterize(svg.open(QIODevice::ReadOnly) ? svg.readAll() : QByteArray(), colors.arrow);
    const ToolBarPaddingSpec padding;
    int offset = 0;
    for (const QtPluginBarSpec::Item& s : spec_.items)
    {
        ToolBarItemSpec in;
        in.image = true;
        in.imageWidth = IconSize;
        in.imageHeight = IconSize;
        in.innerDropDown = true;
        in.dropDownWidth = arrow_.width();
        const ToolBarItemLayout l = ComputeToolBarItem(in, padding);
        Item item;
        item.spec = s;
        item.offset = offset;
        item.width = l.width;
        item.height = l.height;
        item.iconX = l.iconX;
        item.innerX = l.innerX;
        if (s.defaultIcon)
        {
            QFile ico(QStringLiteral(":/sally/plugin-default"));
            const QByteArray data = ico.open(QIODevice::ReadOnly) ? ico.readAll() : QByteArray();
            QtLoadIcon(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<size_t>(data.size()),
                       IconSize, item.icon);
            item.viaIconList = false;
        }
        else if (s.pixels.IsValid())
            item.icon = s.pixels;
        else
            item.icon = LoadQtPluginIcon(s.png, s.index);
        offset += item.width;
        items_.push_back(item);
    }
}

int QtPluginsBar::NeededHeight() const
{
    return std::max(ToolBarNeededHeight(false, 0, true, IconSize, false, IconSize, 0),
                    ToolBarImageMargin + IconSize + ToolBarImageMargin);
}

void QtPluginsBar::paintEvent(QPaintEvent* event)
{
    (void)event;
    const int w = width(), h = height();
    if (w <= 0 || h <= 0)
        return;
    QImage image(size(), QImage::Format_RGB32);
    image.fill(ToQColor(colors_.face));
    for (const Item& item : items_)
    {
        if (item.offset >= w)
            break;
        QImage cell(item.width, h, QImage::Format_RGB32);
        cell.fill(ToQColor(colors_.face));
        const int top = ToolBarItemTop(h, item.height);
        const int index = static_cast<int>(&item - items_.data());
        const ToolBarItemLook look = ToolBarItemLookFor(index == hover_.Hot(), false, index == pressed_, false, false,
                                                        false, false);
        const bool bodyDown = look.bodyDown;
        const int down = bodyDown ? 1 : 0;
        if (look.body != ToolBarFrame::None)
            QtDrawToolBarFrame(cell, 0, top, item.width, top + item.height, colors_, look.body);
        if (item.icon.IsValid())
        {
            const int x0 = item.iconX + down, y0 = ToolBarImageY(top, item.height, IconSize, bodyDown);
            std::vector<SalRgb> pixels(static_cast<size_t>(IconSize) * IconSize);
            for (int y = 0; y < IconSize; y++)
                for (int x = 0; x < IconSize; x++)
                {
                    const QRgb p = x0 + x < cell.width() && y0 + y < cell.height() ? cell.pixel(x0 + x, y0 + y) : 0;
                    pixels[static_cast<size_t>(y) * IconSize + x] = {static_cast<unsigned char>(qRed(p)),
                                                                     static_cast<unsigned char>(qGreen(p)),
                                                                     static_cast<unsigned char>(qBlue(p))};
                }
            if (QtDrawAlphaListIcon(item.icon, item.viaIconList, pixels))
                for (int y = 0; y < IconSize; y++)
                    for (int x = 0; x < IconSize; x++)
                        if (x0 + x < cell.width() && y0 + y < cell.height())
                        {
                            const SalRgb& p = pixels[static_cast<size_t>(y) * IconSize + x];
                            cell.setPixel(x0 + x, y0 + y, qRgb(p.R, p.G, p.B));
                        }
        }
        QtSalSvg::Blend(cell, item.innerX + down, ToolBarDropDownY(top, item.height, arrow_.height()) + down, arrow_);
        QPainter(&image).drawImage(item.offset, 0, cell);
    }
    QPainter(this).drawImage(0, 0, image);
}

void QtPluginsBar::SetPressed(int index)
{
    if (pressed_ != index)
    {
        pressed_ = index;
        if (index == -1)
            hover_.Rehover(ItemAt(mapFromGlobal(QCursor::pos())));
        update();
    }
}

int QtPluginsBar::ItemAt(const QPoint& local) const
{
    if (local.y() < 0 || local.y() >= height())
        return -1;
    for (size_t i = 0; i < items_.size(); i++)
        if (local.x() >= items_[i].offset && local.x() < items_[i].offset + items_[i].width)
            return static_cast<int>(i);
    return -1;
}

void QtPluginsBar::mouseMoveEvent(QMouseEvent* event)
{
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (hover_.Move(this, hit, [this](unsigned i) { return i < items_.size() ? items_[i].spec.name : std::wstring(); }))
        update();
    QWidget::mouseMoveEvent(event);
}

void QtPluginsBar::leaveEvent(QEvent* event)
{
    if (hover_.Leave())
        update();
    QWidget::leaveEvent(event);
}

void QtPluginsBar::mousePressEvent(QMouseEvent* event)
{
    hover_.Dismiss();
    if (QtMenuPopup::SwallowedPress(event))
        return;
    const int x = mapFromGlobal(event->globalPosition().toPoint()).x();
    for (size_t i = 0; i < items_.size(); i++)
    {
        const Item& item = items_[i];
        if (x >= item.offset && x < item.offset + item.width && dropDown_)
        {
            SetPressed(static_cast<int>(i));
            const int top = ToolBarItemTop(height(), item.height);
            dropDown_(item.spec, QRect(mapToGlobal(QPoint(item.offset, top)), QSize(item.width, item.height)));
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

SalAccessibleNode QtPluginsBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, spec_.accessibleName, {0, 0, width(), height()});
}

int QtPluginsBar::AccessibleChildCount() const
{
    return static_cast<int>(items_.size());
}

SalAccessibleNode QtPluginsBar::AccessibleChild(int index) const
{
    if (index < 0 || index >= static_cast<int>(items_.size()))
        return SalAccessibleNode();
    const Item& item = items_[static_cast<size_t>(index)];
    const int top = ToolBarItemTop(height(), item.height);
    return AccessibleToolBarButton(item.spec.name, std::wstring(), spec_.press, false,
                                   {item.offset, top, item.offset + item.width, top + item.height});
}
}
