// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// SALLY_WINDOW_PLACEMENT_POLICY_STANDALONE lets the headless test compile this real
// translation unit without Sally's precompiled header.
#ifndef SALLY_WINDOW_PLACEMENT_POLICY_STANDALONE
#include "precomp.h"
#endif

#include "window_placement_policy.h"
#include <cstdint>
#include <climits>

bool IsValidSavedWindowPlacement(const WINDOWPLACEMENT& placement)
{
    const auto& r = placement.rcNormalPosition;
    const std::int64_t width = static_cast<std::int64_t>(r.right) - r.left;
    const std::int64_t height = static_cast<std::int64_t>(r.bottom) - r.top;
    return placement.length == sizeof(WINDOWPLACEMENT) && width > 0 && width <= INT_MAX && height > 0 && height <= INT_MAX &&
        (placement.showCmd == SW_SHOWNORMAL || placement.showCmd == SW_SHOWMINIMIZED || placement.showCmd == SW_SHOWMAXIMIZED);
}

namespace
{
std::int64_t Clamp(std::int64_t v, std::int64_t lo, std::int64_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

RECT SizedRect(long left, long top, std::int64_t width, std::int64_t height)
{
    const auto x = Clamp(left, LONG_MIN, static_cast<std::int64_t>(LONG_MAX) - width);
    const auto y = Clamp(top, LONG_MIN, static_cast<std::int64_t>(LONG_MAX) - height);
    return {static_cast<long>(x), static_cast<long>(y), static_cast<long>(x + width), static_cast<long>(y + height)};
}

std::int64_t OverlapArea(const RECT& a, const RECT& b)
{
    const auto ix = static_cast<std::int64_t>(a.right < b.right ? a.right : b.right) - (a.left > b.left ? a.left : b.left);
    const auto iy = static_cast<std::int64_t>(a.bottom < b.bottom ? a.bottom : b.bottom) - (a.top > b.top ? a.top : b.top);
    if (ix <= 0 || iy <= 0)
        return 0;
    return ix * iy;
}
} // namespace

RECT SanitizeWindowRect(RECT rect, const RECT* monitors, int monitorCount, int minW, int minH)
{
    // Normalize.
    if (rect.right < rect.left)
    {
        long t = rect.left;
        rect.left = rect.right;
        rect.right = t;
    }
    if (rect.bottom < rect.top)
    {
        long t = rect.top;
        rect.top = rect.bottom;
        rect.bottom = t;
    }

    std::int64_t w = static_cast<std::int64_t>(rect.right) - rect.left;
    std::int64_t h = static_cast<std::int64_t>(rect.bottom) - rect.top;
    const bool degenerate = (w < minW) || (h < minH);
    if (w < minW)
        w = minW;
    if (h < minH)
        h = minH;
    w = Clamp(w, 0, LONG_MAX);
    h = Clamp(h, 0, LONG_MAX);

    // No monitor info: just enforce the minimum size at the saved top-left.
    if (monitors == NULL || monitorCount <= 0)
    {
        return SizedRect(rect.left, rect.top, w, h);
    }

    // Best-overlapping monitor for the (min-sized) rect.
    RECT probe = SizedRect(rect.left, rect.top, w, h);
    int best = -1;
    std::int64_t bestArea = 0;
    for (int i = 0; i < monitorCount; i++)
    {
        const auto area = OverlapArea(probe, monitors[i]);
        if (area > bestArea)
        {
            bestArea = area;
            best = i;
        }
    }

    // Enough of the window is visible on some monitor if at least a quarter-min tile shows.
    const auto minVisible = static_cast<std::int64_t>(minW / 2) * (minH / 2);
    const bool visible = best >= 0 && bestArea >= minVisible;

    const RECT& m = monitors[best >= 0 ? best : 0];
    const auto mw = static_cast<std::int64_t>(m.right) - m.left;
    const auto mh = static_cast<std::int64_t>(m.bottom) - m.top;
    const bool fits = (w <= mw) && (h <= mh);

    if (visible && !degenerate && fits)
        return probe; // already sane, on-screen and no bigger than its monitor - leave it.

    // Degenerate, off-screen or oversize: clamp to the monitor and move it on-screen.
    if (w > mw)
        w = mw;
    if (h > mh)
        h = mh;
    const auto left = Clamp(rect.left, m.left, m.right - w);
    const auto top = Clamp(rect.top, m.top, m.bottom - h);
    return SizedRect(static_cast<long>(left), static_cast<long>(top), w, h);
}
