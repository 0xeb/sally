// SPDX-FileCopyrightText: Wine Project Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

// A scroll bar control's geometry as Wine computes it (dlls/win32u/scroll.c: get_scroll_bar_rect,
// get_thumb_val, the hit detection, SetScrollInfo's clamps), toolkit-neutral: the arrows' size, the
// thumb's place and size from the range, the page and the position, which part a point is over,
// and the position a dragged thumb stands for. Where native Sally runs under Wine its panels'
// scroll bars are laid out so; the Qt frontend's bars follow the same arithmetic.

#include <algorithm>

struct ScrollBarInfo
{
    int min = 0;
    int max = 0;
    int page = 0;
    int pos = 0;
    bool disabled = false; // SIF_DISABLENOSCROLL with a page holding the whole range: ESB_DISABLE_BOTH
};

// SetScrollInfo's clamps: the page at most the range, the position within min .. max - (page - 1);
// SIF_DISABLENOSCROLL disables a bar whose page holds the whole range
inline ScrollBarInfo ScrollBarNormalized(int min, int max, int page, int pos, bool disableNoScroll)
{
    ScrollBarInfo info;
    info.min = min;
    info.max = max < min ? min : max;
    // the range in 64 bits: a full range (0 .. INT_MAX, a hex view's) has INT_MAX + 1 positions
    const long long range = static_cast<long long>(info.max) - info.min + 1;
    info.page = static_cast<int>(std::clamp<long long>(page, 0, range));
    const int top = info.max - std::max(info.page - 1, 0);
    info.pos = std::clamp(pos, info.min, std::max(info.min, top));
    info.disabled = disableNoScroll && info.page >= range;
    return info;
}

struct ScrollBarParts
{
    int arrowSize = 0; // each arrow button's length along the bar
    int thumbPos = 0;  // the thumb's start along the bar (0 with no thumb)
    int thumbSize = 0; // 0: no thumb (too short, or disabled)
};

constexpr int ScrollBarMinRect = 4;    // SCROLL_MIN_RECT
constexpr int ScrollBarMinThumb96 = 17; // SCROLL_MIN_THUMB at 96 DPI

inline int ScrollBarMulDiv(int a, int b, long long c) // c in 64 bits: a full int range's INT_MAX + 1 positions
{
    if (c == 0)
        return -1;
    const long long p = static_cast<long long>(a) * b;
    const long long half = (c < 0 ? -c : c) / 2;
    const long long m = ((p < 0 ? -p : p) + half) / (c < 0 ? -c : c);
    return static_cast<int>(((p < 0) != (c < 0)) ? -m : m);
}

// get_scroll_bar_rect: 'length' the bar's pixels along it, 'arrowMetric' SM_CXVSCROLL, 'minThumb'
// SCROLL_MIN_THUMB at the window's DPI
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
        parts.thumbPos = parts.thumbSize = 0; // too short, or disabled: no thumb
        return parts;
    }
    const int max = info.max - std::max(info.page - 1, 0);
    parts.thumbPos = info.min >= max ? parts.arrowSize
                                     : parts.arrowSize + ScrollBarMulDiv(pixels, info.pos - info.min, max - info.min);
    return parts;
}

// get_thumb_val: the position a thumb whose start is 'pos' pixels along the bar stands for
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

// SCROLL_HITTEST
enum class ScrollBarHit
{
    Nowhere,
    TopArrow,    // the up or left arrow
    TopTrack,    // the track before the thumb
    Thumb,
    BottomTrack, // the track after the thumb
    BottomArrow, // the down or right arrow
};

// the hit detection (scroll.c), inside the bar: 'at' pixels along it
inline ScrollBarHit ScrollBarHitTest(int length, const ScrollBarParts& parts, int at)
{
    if (at < 0 || at >= length)
        return ScrollBarHit::Nowhere;
    if (at < parts.arrowSize)
        return ScrollBarHit::TopArrow;
    if (at >= length - parts.arrowSize)
        return ScrollBarHit::BottomArrow;
    if (parts.thumbPos == 0)
        return ScrollBarHit::TopTrack; // no thumb: the whole track pages up (Wine's rule)
    if (at < parts.thumbPos)
        return ScrollBarHit::TopTrack;
    if (at >= parts.thumbPos + parts.thumbSize)
        return ScrollBarHit::BottomTrack;
    return ScrollBarHit::Thumb;
}

constexpr int ScrollBarFirstDelayMs = 200;  // SCROLL_FIRST_DELAY: the first repeat
constexpr int ScrollBarRepeatDelayMs = 50;  // SCROLL_REPEAT_DELAY: the next ones
