// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace sally::dpi
{

constexpr int ScalePercentForDpi(int dpi)
{
    return dpi <= 96    ? 100
           : dpi <= 120 ? 125
           : dpi <= 144 ? 150
           : dpi <= 192 ? 200
           : dpi <= 240 ? 250
           : dpi <= 288 ? 300
           : dpi <= 384 ? 400
                        : 500;
}

constexpr int kBaseIconSizes[3] = {16, 32, 48};

constexpr int IconSizeForDpi(int sizeIndex, int dpi)
{
    return sizeIndex < 0 || sizeIndex >= 3 ? 16 : kBaseIconSizes[sizeIndex] * ScalePercentForDpi(dpi) / 100;
}

constexpr int FontHeightForDpi(int points, int dpi)
{
    return -(points * dpi) / 72;
}

}
