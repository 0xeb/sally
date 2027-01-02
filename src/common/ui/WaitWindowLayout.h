// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>

constexpr int WaitWindowHMargin = 21;
constexpr int WaitWindowVMargin = 14;
constexpr int WaitWindowDelayMs = 2000;
constexpr int WaitWindowEscPollMs = 200;

struct WaitWindowSize
{
    int cx = 0;
    int cy = 0;
};

struct WaitWindowLayout
{
    WaitWindowSize text;
    bool wrap = false;
    int wrapWidth = 0;
    int clientWidth = 0;
    int clientHeight = 0;
    int textLeft = 0, textTop = 0;
    int barLeft = 0, barTop = 0, barRight = 0, barBottom = 0;
};

inline WaitWindowLayout WaitWindowLayoutFor(WaitWindowSize unwrapped, int workAreaWidth,
                                            const std::function<WaitWindowSize(int width)>& wrapped,
                                            bool progressBar = false)
{
    WaitWindowLayout l;
    l.text = unwrapped;
    if (unwrapped.cx + 2 * WaitWindowHMargin >= workAreaWidth)
    {
        l.wrap = true;
        l.wrapWidth = static_cast<int>(workAreaWidth / 1.8);
        l.text = wrapped(l.wrapWidth);
    }
    l.clientWidth = l.text.cx + 2 * WaitWindowHMargin;
    l.clientHeight = l.text.cy + 2 * WaitWindowVMargin;
    if (progressBar)
    {
        l.clientHeight += 8;
        l.barLeft = WaitWindowHMargin;
        l.barTop = WaitWindowVMargin + l.text.cy + 7;
        l.barRight = l.barLeft + l.text.cx;
        l.barBottom = l.barTop + 4;
    }
    l.textLeft = (l.clientWidth - l.text.cx) / 2;
    l.textTop = (l.clientHeight - l.text.cy) / 2 - (progressBar ? 4 : 0);
    return l;
}
