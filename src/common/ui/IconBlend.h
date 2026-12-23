// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace sally::ui
{
inline unsigned char IconBlendNormal(unsigned channel, unsigned alpha, unsigned background)
{
    if (alpha == 0)
        return static_cast<unsigned char>(background);
    if (alpha == 255)
        return static_cast<unsigned char>(channel);
    return static_cast<unsigned char>(channel * alpha / 255 + background * (255 - alpha) / 255);
}

inline unsigned char IconBlendOver(unsigned channel, unsigned alpha, unsigned below)
{
    const unsigned value = (channel * alpha + 127) / 255 + (below * (255 - alpha) + 127) / 255;
    return static_cast<unsigned char>(value > 255 ? 255 : value);
}

inline unsigned char IconBlendTinted(unsigned channel, unsigned alpha, unsigned background, bool hasTint, unsigned tint)
{
    const unsigned alpha50 = hasTint ? alpha : alpha / 2;
    unsigned char n = static_cast<unsigned char>(channel * alpha50 / 255 + background * (255 - alpha50) / 255);
    if (hasTint && alpha > 127)
        n = static_cast<unsigned char>(n / 2 + tint / 2);
    return n;
}
}
