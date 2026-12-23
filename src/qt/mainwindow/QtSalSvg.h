// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/MainFramePalette.h"

#include <QByteArray>
#include <QImage>

namespace sally::qt
{
class QtSalSvg
{
public:
    static QImage Rasterize(const QByteArray& svg, SalRgb color, float dpi = 96.0f);
    static QImage RasterizeHeight(const QByteArray& svg, SalRgb color, int height);
    static QImage RasterizeOwnColors(const QByteArray& svg, int size, float dpi = 96.0f);
    static QImage RasterizeFit(const QByteArray& svg, int width, int height);
    static void Blend(QImage& target, int x, int y, const QImage& sprite);
};
}
