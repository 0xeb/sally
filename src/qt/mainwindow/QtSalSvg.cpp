// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSalSvg.h"

#include <QtMath>
#include <cstring>
#include <algorithm>
#include <memory>
#include <string>

typedef unsigned char BYTE;
#define NANOSVG_IMPLEMENTATION
#include "nanosvg/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvg/nanosvgrast.h"

namespace sally::qt
{
QImage QtSalSvg::Rasterize(const QByteArray& svg, SalRgb color, float dpi)
{
    std::string text(svg.constData(), static_cast<size_t>(svg.size()));
    std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(text.data(), "px", dpi), &nsvgDelete);
    if (!image)
    {
        return QImage();
    }
    const float scale = dpi / 96.0f;
    const int width = static_cast<int>(image->width * scale);
    const int height = static_cast<int>(image->height * scale);
    if (width <= 0 || height <= 0)
    {
        return QImage();
    }
    const unsigned fill = 0xFF000000u | (static_cast<unsigned>(color.B) << 16) | (static_cast<unsigned>(color.G) << 8) | color.R;
    for (NSVGshape* shape = image->shapes; shape != nullptr; shape = shape->next)
    {
        shape->fill.color = fill;
    }
    std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rast(nsvgCreateRasterizer(), &nsvgDeleteRasterizer);
    QImage out(width, height, QImage::Format_RGBA8888);
    out.fill(0);
    nsvgRasterize(rast.get(), image.get(), 0, 0, scale, out.bits(), width, height, static_cast<int>(out.bytesPerLine()));
    return out;
}

QImage QtSalSvg::RasterizeHeight(const QByteArray& svg, SalRgb color, int height)
{
    std::string text(svg.constData(), static_cast<size_t>(svg.size()));
    std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(text.data(), "px", 96.0f), &nsvgDelete);
    if (!image || image->height <= 0 || height <= 0)
        return QImage();
    const float scale = static_cast<float>(height) / image->height;
    const int w = static_cast<int>(image->width * scale);
    const int h = static_cast<int>(image->height * scale);
    if (w <= 0 || h <= 0)
        return QImage();
    const unsigned fill = 0xFF000000u | (static_cast<unsigned>(color.B) << 16) | (static_cast<unsigned>(color.G) << 8) | color.R;
    for (NSVGshape* shape = image->shapes; shape != nullptr; shape = shape->next)
        shape->fill.color = fill;
    std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rast(nsvgCreateRasterizer(), &nsvgDeleteRasterizer);
    QImage out(w, h, QImage::Format_RGBA8888);
    out.fill(0);
    nsvgRasterize(rast.get(), image.get(), 0, 0, scale, out.bits(), w, h, static_cast<int>(out.bytesPerLine()));
    return out;
}

QImage QtSalSvg::RasterizeOwnColors(const QByteArray& svg, int size, float dpi)
{
    std::string text(svg.constData(), static_cast<size_t>(svg.size()));
    std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(text.data(), "px", dpi * 100.0f / 96.0f),
                                                             &nsvgDelete);
    if (!image || size <= 0)
        return QImage();
    std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rast(nsvgCreateRasterizer(), &nsvgDeleteRasterizer);
    QImage out(size, size, QImage::Format_RGBA8888);
    out.fill(0);
    nsvgRasterize(rast.get(), image.get(), 0, 0, dpi / 96.0f, out.bits(), size, size, static_cast<int>(out.bytesPerLine()));
    return out;
}

QImage QtSalSvg::RasterizeFit(const QByteArray& svg, int width, int height)
{
    std::string text(svg.constData(), static_cast<size_t>(svg.size()));
    std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(text.data(), "px", 96.0f), &nsvgDelete);
    if (!image || image->width <= 0 || image->height <= 0 || (width == -1 && height == -1))
        return QImage();
    float scale = 0;
    int w = 0, h = 0;
    if (width == -1)
    {
        scale = static_cast<float>(height) / image->height;
        h = height;
        w = static_cast<int>(image->width * scale);
    }
    else if (height == -1)
    {
        scale = static_cast<float>(width) / image->width;
        w = width;
        h = static_cast<int>(image->height * scale);
    }
    else
    {
        scale = std::min(static_cast<float>(width) / image->width, static_cast<float>(height) / image->height);
        w = static_cast<int>(image->width * scale);
        h = static_cast<int>(image->height * scale);
    }
    if (w <= 0 || h <= 0)
        return QImage();
    std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rast(nsvgCreateRasterizer(), &nsvgDeleteRasterizer);
    QImage out(w, h, QImage::Format_RGBA8888);
    out.fill(0);
    nsvgRasterize(rast.get(), image.get(), 0, 0, scale, out.bits(), w, h, static_cast<int>(out.bytesPerLine()));
    return out;
}

void QtSalSvg::Blend(QImage& target, int x, int y, const QImage& sprite)
{
    const qreal targetDpr = target.devicePixelRatio();
    const qreal spriteDpr = sprite.devicePixelRatio();
    auto blendPixel = [](QRgb d, const unsigned char* p) {
        const int srcBlue = p[0], srcGreen = p[1], srcRed = p[2], alpha = p[3];
        auto channel = [alpha](int dst, int src) { return src + (dst * (255 - alpha) + 127) / 255; };
        return qRgb(channel(qRed(d), srcRed) & 0xFF, channel(qGreen(d), srcGreen) & 0xFF,
                    channel(qBlue(d), srcBlue) & 0xFF);
    };
    if (targetDpr > 1.0 && spriteDpr <= 1.0)
    {
        for (int row = 0; row < sprite.height(); row++)
        {
            const int y0 = std::max(0, qRound((y + row) * targetDpr));
            const int y1 = std::min(target.height(), qRound((y + row + 1) * targetDpr));
            if (y0 >= y1)
                continue;
            const unsigned char* s = sprite.constScanLine(row);
            for (int col = 0; col < sprite.width(); col++)
            {
                const int x0 = std::max(0, qRound((x + col) * targetDpr));
                const int x1 = std::min(target.width(), qRound((x + col + 1) * targetDpr));
                if (x0 >= x1)
                    continue;
                const unsigned char* p = s + 4 * col;
                for (int ty = y0; ty < y1; ty++)
                {
                    QRgb* line = reinterpret_cast<QRgb*>(target.scanLine(ty));
                    for (int tx = x0; tx < x1; tx++)
                        line[tx] = blendPixel(line[tx], p);
                }
            }
        }
        return;
    }
    const int ox = targetDpr > 1.0 ? qRound(x * targetDpr) : x;
    const int oy = targetDpr > 1.0 ? qRound(y * targetDpr) : y;
    for (int row = 0; row < sprite.height(); row++)
    {
        const int ty = oy + row;
        if (ty < 0 || ty >= target.height())
            continue;
        const unsigned char* s = sprite.constScanLine(row);
        QRgb* line = reinterpret_cast<QRgb*>(target.scanLine(ty));
        for (int col = 0; col < sprite.width(); col++)
        {
            const int tx = ox + col;
            if (tx < 0 || tx >= target.width())
                continue;
            line[tx] = blendPixel(line[tx], s + 4 * col);
        }
    }
}
}
