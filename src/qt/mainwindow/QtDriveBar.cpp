// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDriveBar.h"
#include "../platform/QtDpiImage.h"
#include "QtDriveBarVolumes.h"

#include "../platform/QtShellIcons.h"
#include "common/ui/DriveBarSpec.h"
#include "common/ui/PngPixels.h"
#include "common/ui/ToolBarLayout.h"

#include <QFile>
#include <QMouseEvent>
#include <QPainter>

namespace sally::qt
{
namespace
{
constexpr int IconSize = 16;

QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

QByteArray ReadWhole(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

SalIconPixels StockIconPixels(const QString& name)
{
    const QByteArray ico = ReadWhole(QStringLiteral(":/sally/stock/") + name);
    SalIconPixels icon;
    ReadIcoFrame(reinterpret_cast<const unsigned char*>(ico.constData()), static_cast<size_t>(ico.size()), IconSize, icon);
    return icon;
}

void Line(QImage& image, int x0, int y0, int x1, int y1, const QColor& color)
{
    QPainter painter(&image);
    painter.fillRect(std::min(x0, x1), std::min(y0, y1), std::abs(x1 - x0) + 1, std::abs(y1 - y0) + 1, color);
}
}

SalIconPixels QtPluginFsDefaultIcon()
{
    const QByteArray ico = ReadWhole(QStringLiteral(":/sally/plugin-fs-default"));
    SalIconPixels icon;
    QtLoadIcon(reinterpret_cast<const unsigned char*>(ico.constData()), static_cast<size_t>(ico.size()), IconSize, icon);
    return icon;
}

SalIconPixels QtDriveBarItemIcon(const QtDriveBarSpec::Item& item)
{
    if (item.pixels.IsValid())
        return item.pixels;
    if (item.place == QtDriveBarSpec::Item::Place::PluginCommand)
        return QtPluginFsDefaultIcon();
    if (!item.text.empty())
    {
#ifdef _WIN32
        if (static_cast<DriveKind>(item.driveType) == DriveKind::Removable && !item.root.empty())
        {
            SalIconPixels shell;
            if (QtShellFileIcon(item.root, shell) && shell.size == IconSize)
                return shell;
        }
#endif
        return StockIconPixels(QLatin1String(StockIconFileName(
            DriveBarDriveIcon(static_cast<DriveKind>(item.driveType), true, item.holdsWindows))));
    }
    if (!item.png.empty())
        return LoadQtPluginIcon(item.png, item.index);
    if (!item.stock.empty())
        return StockIconPixels(QString::fromStdString(item.stock));
    return SalIconPixels();
}

SalIconPixels LoadQtPluginIcon(const std::string& png, int index)
{
    const QByteArray data = ReadWhole(QString::fromStdString(png));
    int width = 0, height = 0;
    std::vector<std::uint32_t> pixels;
    SalIconPixels icon;
    if (!DecodePngPixels(data.constData(), static_cast<size_t>(data.size()), PngGetAlpha, width, height, pixels) ||
        height != IconSize || (index + 1) * IconSize > width)
        return icon;
    icon.size = IconSize;
    icon.argb.resize(static_cast<size_t>(IconSize) * IconSize);
    icon.mask.resize(icon.argb.size());
    for (int y = 0; y < IconSize; y++)
        for (int x = 0; x < IconSize; x++)
        {
            const std::uint32_t p = pixels[static_cast<size_t>(y) * width + index * IconSize + x];
            icon.argb[static_cast<size_t>(y) * IconSize + x] = p;
            icon.mask[static_cast<size_t>(y) * IconSize + x] = (p >> 24) == 0 ? 1 : 0;
        }
    return icon;
}

QtDriveBar::QtDriveBar(const QtDriveBarSpec& spec, const QtToolBarColors& colors, const QtMenuFontSpec& envFont,
                       QWidget* parent)
    : QWidget(parent),
      spec_(spec),
      colors_(colors),
      text_(envFont)
{
    setMouseTracking(true);
    hover_.SetOwner(this);
    setAttribute(Qt::WA_OpaquePaintEvent);
    const ToolBarPaddingSpec padding;
    const int barHeight = NeededHeight();
    int offset = 0;
    for (const QtDriveBarSpec::Item& s : spec_.items)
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
            in.text = !s.text.empty();
            in.textWidth = in.text ? text_.PlainWidth(s.text) : 0;
            in.fontHeight = text_.Metrics().height;
            const ToolBarItemLayout l = ComputeToolBarItem(in, padding);
            item.width = l.width;
            item.height = l.height;
            item.iconX = l.iconX;
            item.textX = l.textX;
            item.icon = QtDriveBarItemIcon(s);
            item.viaIconList = s.text.empty() && (!s.png.empty() || s.pixels.IsValid());
        }
        offset += item.width;
        items_.push_back(item);
    }
}

int QtDriveBar::ItemAt(const QPoint& local) const
{
    if (local.y() < 0 || local.y() >= height())
        return -1;
    for (size_t i = 0; i < items_.size(); i++)
        if (!items_[i].spec.separator && local.x() >= items_[i].offset && local.x() < items_[i].offset + items_[i].width)
            return static_cast<int>(i);
    return -1;
}

void QtDriveBar::mouseMoveEvent(QMouseEvent* event)
{
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (hover_.Move(this, hit, [this](unsigned i) {
            if (i >= items_.size())
                return std::wstring();
            const QtDriveBarSpec::Item& s = items_[i].spec;
            return s.description.empty() ? s.name : s.description;
        }))
        update();
    QWidget::mouseMoveEvent(event);
}

void QtDriveBar::leaveEvent(QEvent* event)
{
    if (hover_.Leave())
        update();
    QWidget::leaveEvent(event);
}
void QtDriveBar::mousePressEvent(QMouseEvent* event)
{
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (event->button() == Qt::LeftButton && hit != -1 && true)
    {
        hover_.Press(hit);
        update();
        return;
    }
    hover_.Dismiss();
    QWidget::mousePressEvent(event);
}

void QtDriveBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && hover_.Down())
    {
        const int clicked = hover_.Release(ItemAt(mapFromGlobal(event->globalPosition().toPoint())));
        update();
        if (clicked >= 0 && chosen_)
            chosen_(clicked);
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void QtDriveBar::SetCurrentPath(const std::wstring& path, PathFlavor flavor)
{
    std::vector<QtDriveBarSpec::Item> specs;
    for (const Item& item : items_)
        specs.push_back(item.spec);
    const int holder = DriveBarHolderIndex(specs, path, flavor);
    bool changed = false;
    for (size_t i = 0; i < items_.size(); i++)
    {
        const bool checked = static_cast<int>(i) == holder;
        changed |= items_[i].spec.checked != checked;
        items_[i].spec.checked = checked;
    }
    if (changed)
        update();
}

int QtDriveBar::NeededHeight() const
{
    return DriveBarNeededHeight(ToolBarNeededHeight(true, text_.Metrics().height, true, IconSize, false, IconSize, 0),
                                IconSize);
}

void QtDriveBar::paintEvent(QPaintEvent* event)
{
    (void)event;
    const int w = width(), h = height();
    if (w <= 0 || h <= 0)
        return;
    const qreal dpr = devicePixelRatioF();
    QImage image = MakePaintImage(size(), dpr);
    image.fill(ToQColor(colors_.face));
    for (const Item& item : items_)
    {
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
            const int l = 0, t = top, r = item.width, b = top + item.height;
            const ToolBarItemLook look = ToolBarItemLookFor(static_cast<int>(&item - items_.data()) == hover_.Hot(),
                                                            item.spec.checked, hover_.Pressed(static_cast<int>(&item - items_.data())),
                                                            false, false, false, false);
            const bool bodyDown = look.bodyDown;
            if (look.dither)
            {
                for (int y = t + 1; y < b - 1; y++)
                    for (int x = l + 1; x < r - 1; x++)
                        SetLogicalPixel(cell, x, y,
                                        ToQColor(ToolBarDitherIsHighlight(x, y, t) ? colors_.ditherHighlight
                                                                                   : colors_.ditherFace)
                                            .rgb());
            }
            if (look.body != ToolBarFrame::None)
                QtDrawToolBarFrame(cell, l, t, r, b, colors_, look.body);
            const int offset = bodyDown ? 1 : 0;
            if (item.icon.IsValid())
            {
                const int x0 = item.iconX + offset, y0 = ToolBarImageY(top, item.height, IconSize, bodyDown);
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
                if (QtDrawAlphaListIcon(item.icon, item.viaIconList, pixels))
                    for (int y = 0; y < IconSize; y++)
                        for (int x = 0; x < IconSize; x++)
                            if (x0 + x < cellLogical.width() && y0 + y < cellLogical.height())
                            {
                                const SalRgb& p = pixels[static_cast<size_t>(y) * IconSize + x];
                                SetLogicalPixel(cell, x0 + x, y0 + y, qRgb(p.R, p.G, p.B));
                            }
            }
            if (!item.spec.text.empty())
            {
                const int rtop = top + offset;
                const int y = rtop + item.height / 2 - text_.Metrics().height / 2;
                text_.DrawPlain(cell, item.textX + offset, y, item.spec.text, ToQColor(colors_.text));
            }
        }
        QPainter(&image).drawImage(item.offset, 0, cell);
    }
    QPainter(this).drawImage(0, 0, image);
}

int QtDriveBar::AccessibleItem(int index) const
{
    int found = -1;
    for (size_t i = 0; i < items_.size(); i++)
        if (!items_[i].spec.separator && ++found == index)
            return static_cast<int>(i);
    return -1;
}

SalAccessibleNode QtDriveBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, spec_.accessibleName, {0, 0, width(), height()});
}

int QtDriveBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

SalAccessibleNode QtDriveBar::AccessibleChild(int index) const
{
    const int i = AccessibleItem(index);
    if (i < 0)
        return SalAccessibleNode();
    const Item& item = items_[static_cast<size_t>(i)];
    const int top = ToolBarItemTop(height(), item.height);
    const SalAccessibleRect rect = {item.offset, top, item.offset + item.width, top + item.height};
    const bool driveLetter = item.spec.text.size() == 1 && item.spec.name.size() == 2 && item.spec.name[1] == L':';
    if (!item.spec.text.empty() && !driveLetter && !item.spec.name.empty())
    {
        SalAccessibleNode node = AccessibleDriveBarButton(std::wstring(), item.spec.name, spec_.press, item.spec.checked, rect);
        node.description = item.spec.description;
        return node;
    }
    return item.spec.text.empty()
               ? AccessibleDriveBarButton(std::wstring(), item.spec.name, spec_.press, item.spec.checked, rect)
               : AccessibleDriveBarButton(item.spec.text, item.spec.description, spec_.press, item.spec.checked, rect);
}
}
