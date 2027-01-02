// SPDX-FileCopyrightText: Wine Project Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include <algorithm>

struct ScrollBarInfo
{
    int min = 0;
    int max = 0;
    int page = 0;
    int pos = 0;
    bool disabled = false;
};

inline ScrollBarInfo ScrollBarNormalized(int min, int max, int page, int pos, bool disableNoScroll)
{
    ScrollBarInfo info;
    info.min = min;
    info.max = max < min ? min : max;
    const long long range = static_cast<long long>(info.max) - info.min + 1;
    info.page = static_cast<int>(std::clamp<long long>(page, 0, range));
    const int top = info.max - std::max(info.page - 1, 0);
    info.pos = std::clamp(pos, info.min, std::max(info.min, top));
    info.disabled = disableNoScroll && info.page >= range;
    return info;
}

struct ScrollBarParts
{
    int arrowSize = 0;
    int thumbPos = 0;
    int thumbSize = 0;
};

constexpr int ScrollBarMinRect = 4;
constexpr int ScrollBarMinThumb96 = 17;

inline int ScrollBarMulDiv(int a, int b, long long c)
{
    if (c == 0)
        return -1;
    const long long p = static_cast<long long>(a) * b;
    const long long half = (c < 0 ? -c : c) / 2;
    const long long m = ((p < 0 ? -p : p) + half) / (c < 0 ? -c : c);
    return static_cast<int>(((p < 0) != (c < 0)) ? -m : m);
}

inline ScrollBarParts ScrollBarLayoutFor(int length, int arrowMetric, int minThumb, const ScrollBarInfo& info)
{
    ScrollBarParts parts;
    int pixels = length;
    if (pixels <= 2 * arrowMetric + ScrollBarMinRect)
    {
        parts.arrowSize = pixels > ScrollBarMinRect ? (pixels - ScrollBarMinRect) / 2 : 0;
        return parts;
    }
    parts.arrowSize = arrowMetric;
    pixels -= 2 * arrowMetric;
    if (info.page)
    {
        parts.thumbSize = ScrollBarMulDiv(pixels, info.page, static_cast<long long>(info.max) - info.min + 1);
        if (parts.thumbSize < minThumb)
            parts.thumbSize = minThumb;
    }
    else
        parts.thumbSize = arrowMetric;
    if ((pixels -= parts.thumbSize) < 0 || info.disabled)
    {
        parts.thumbPos = parts.thumbSize = 0;
        return parts;
    }
    const int max = info.max - std::max(info.page - 1, 0);
    parts.thumbPos = info.min >= max ? parts.arrowSize
                                     : parts.arrowSize + ScrollBarMulDiv(pixels, info.pos - info.min, max - info.min);
    return parts;
}

inline int ScrollBarThumbValue(int length, int arrowMetric, int minThumb, const ScrollBarInfo& info, int pos)
{
    int pixels = length - 2 * arrowMetric;
    int value = info.min;
    if (pixels <= 0)
        return value;
    int thumbSize;
    if (info.page)
    {
        thumbSize = ScrollBarMulDiv(pixels, info.page, static_cast<long long>(info.max) - info.min + 1);
        if (thumbSize < minThumb)
            thumbSize = minThumb;
    }
    else
        thumbSize = arrowMetric;
    if ((pixels -= thumbSize) > 0)
    {
        pos = std::max(0, pos - arrowMetric);
        if (pos > pixels)
            pos = pixels;
        const int range = info.page ? info.max - info.min - info.page + 1 : info.max - info.min;
        value = info.min + ScrollBarMulDiv(pos, range, pixels);
    }
    return value;
}

enum class ScrollBarHit
{
    Nowhere,
    TopArrow,
    TopTrack,
    Thumb,
    BottomTrack,
    BottomArrow,
};

inline ScrollBarHit ScrollBarHitTest(int length, const ScrollBarParts& parts, int at)
{
    if (at < 0 || at >= length)
        return ScrollBarHit::Nowhere;
    if (at < parts.arrowSize)
        return ScrollBarHit::TopArrow;
    if (at >= length - parts.arrowSize)
        return ScrollBarHit::BottomArrow;
    if (parts.thumbPos == 0)
        return ScrollBarHit::TopTrack;
    if (at < parts.thumbPos)
        return ScrollBarHit::TopTrack;
    if (at >= parts.thumbPos + parts.thumbSize)
        return ScrollBarHit::BottomTrack;
    return ScrollBarHit::Thumb;
}

constexpr int ScrollBarFirstDelayMs = 200;
constexpr int ScrollBarRepeatDelayMs = 50;
