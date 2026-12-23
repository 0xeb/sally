// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtToolBarImages.h"
#include "../platform/QtDpiImage.h"

#include "QtSalSvg.h"
#include "../platform/QtShellIcons.h"
#include "common/ui/MainToolBarButtons.h"
#include "common/ui/PngPixels.h"
#include "common/ui/ToolBarLayout.h"

#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QPainter>

namespace sally::qt
{
namespace
{
QByteArray ReadWhole(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QString SvgResource(const wchar_t* name)
{
    static const QHash<QString, QString> byLowerName = [] {
        QHash<QString, QString> map;
        QDirIterator it(QStringLiteral(":/sally/toolbars"));
        while (it.hasNext())
        {
            const QString path = it.next();
            map.insert(path.section('/', -1).chopped(4).toLower(), path);
        }
        return map;
    }();
    return byLowerName.value(QString::fromWCharArray(name).toLower());
}
}

QtToolBarImages QtToolBarImages::Build(SalRgb face, int iconSize)
{
    QtToolBarImages images;
    images.size_ = iconSize;
    images.face_ = face;
    const QByteArray png = ReadWhole(QStringLiteral(":/sally/toolbar-strip"));
    int width = 0, height = 0;
    std::vector<std::uint32_t> pixels;
    if (!DecodePngPixels(png.constData(), static_cast<size_t>(png.size()), 0, width, height, pixels) || height <= 0)
        return images;
    int appended = 0;
    for (const MainToolBarButtonLook& look : MainToolBarButtons)
        if (look.Icon != MainToolBarIcon::Strip)
            appended++;
    const int stripCells = width / 16;
    images.count_ = stripCells + appended;
    const int size = iconSize;
    QImage color(size * images.count_, size, QImage::Format_RGB32);
    color.fill(Qt::black);
    for (int y = 0; y < size && y < height; y++)
        for (int x = 0; x < stripCells * size && x < width; x++)
            color.setPixel(x, y, 0xFF000000u | (pixels[static_cast<size_t>(y) * width + x] & 0xFFFFFFu));
    for (const MainToolBarButtonLook& look : MainToolBarButtons)
    {
        if (look.SVGName == nullptr || look.ImageIndex >= images.count_)
            continue;
        const QString resource = SvgResource(look.SVGName);
        if (resource.isEmpty())
            continue;
        const int x = size * look.ImageIndex;
        QPainter(&color).fillRect(x, 0, size, size, QColor(face.R, face.G, face.B));
        QtSalSvg::Blend(color, x, 0, QtSalSvg::RasterizeOwnColors(ReadWhole(resource), size));
    }
    const SalRgb magenta = {255, 0, 255};
    QPainter(&color).fillRect(stripCells * size, 0, appended * size, size, QColor(255, 0, 255));
    for (const MainToolBarButtonLook& look : MainToolBarButtons)
    {
        StockIcon stock;
        if (!MainToolBarStockIcon(look.Icon, stock) || look.ImageIndex >= images.count_)
            continue;
        const QByteArray ico = ReadWhole(QStringLiteral(":/sally/stock/") + QLatin1String(StockIconFileName(stock)));
        std::vector<SalRgb> cell;
        if (!QtDrawStockIconCell(reinterpret_cast<const unsigned char*>(ico.constData()), static_cast<size_t>(ico.size()),
                                 size, face, magenta, cell))
            continue;
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++)
            {
                const SalRgb& p = cell[static_cast<size_t>(y) * size + x];
                color.setPixel(size * look.ImageIndex + x, y, qRgb(p.R, p.G, p.B));
            }
    }
    images.Finish(color, magenta);
    return images;
}

QtToolBarImages QtToolBarImages::BuildHeader(SalRgb face, int iconSize)
{
    QtToolBarImages images;
    images.size_ = iconSize;
    images.face_ = face;
    QImage strip(QStringLiteral(":/sally/edtlbtb"));
    if (strip.isNull())
        return images;
    strip = strip.convertToFormat(QImage::Format_RGB32);
    images.count_ = strip.width() / 16;
    const int size = iconSize;
    QImage color = strip.scaled(size * images.count_, size);
    static const wchar_t* const svgNames[] = {L"Modify", L"New_Insert", L"Delete", L"SortByName", L"MoveItemUp", L"MoveItemDown"};
    for (int i = 0; i < 6 && i < images.count_; i++)
    {
        const QString resource = SvgResource(svgNames[i]);
        if (resource.isEmpty())
            continue;
        const int x = size * i;
        QPainter(&color).fillRect(x, 0, size, size, QColor(face.R, face.G, face.B));
        QtSalSvg::Blend(color, x, 0, QtSalSvg::RasterizeOwnColors(ReadWhole(resource), size));
    }
    images.Finish(color, {255, 0, 255});
    return images;
}

void QtToolBarImages::Finish(const QImage& color, SalRgb magenta)
{
    QtToolBarImages& images = *this;
    const int size = size_;
    const SalRgb face = face_;
    QImage gray = color;
    images.mask_.assign(static_cast<size_t>(color.width()) * size, 0);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < color.width(); x++)
        {
            const QRgb c = color.pixel(x, y);
            const SalRgb pixel = {static_cast<unsigned char>(qRed(c)), static_cast<unsigned char>(qGreen(c)),
                                  static_cast<unsigned char>(qBlue(c))};
            if (ToolBarImageTransparent(pixel, magenta, face))
            {
                images.mask_[static_cast<size_t>(y) * color.width() + x] = 1;
                continue;
            }
            const int g = ToolBarGrayImagePixel(pixel, face);
            gray.setPixel(x, y, qRgb(g, g, g));
        }
    images.color_ = color;
    images.gray_ = gray;
}

std::vector<unsigned char> QtToolBarImages::Ink(int index) const
{
    std::vector<unsigned char> ink(static_cast<size_t>(size_) * size_, 0);
    if (index < 0 || index >= count_)
        return ink;
    for (int row = 0; row < size_; row++)
        for (int col = 0; col < size_; col++)
        {
            const int sx = index * size_ + col;
            const bool masked = mask_[static_cast<size_t>(row) * color_.width() + sx] != 0;
            ink[static_cast<size_t>(row) * size_ + col] = !masked;
        }
    return ink;
}

void QtToolBarImages::Draw(QImage& target, int index, int x, int y, bool grayed, bool transparent) const
{
    if (index < 0 || index >= count_)
        return;
    const QImage& source = grayed ? gray_ : color_;
    const QSize logical = LogicalImageSize(target);
    for (int row = 0; row < size_; row++)
    {
        if (y + row < 0 || y + row >= logical.height())
            continue;
        for (int col = 0; col < size_; col++)
        {
            if (x + col < 0 || x + col >= logical.width())
                continue;
            const int sx = index * size_ + col;
            const bool masked = mask_[static_cast<size_t>(row) * color_.width() + sx] != 0;
            if (masked && transparent)
                continue;
            SetLogicalPixel(target, x + col, y + row, masked ? qRgb(face_.R, face_.G, face_.B) : source.pixel(sx, row));
        }
    }
}
}
