// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The wait window's layout (CWaitWindow::Create: "Listing path ..., press the ESC key to cancel..."),
// toolkit-neutral: the text measured on one line per paragraph, wrapped only when the window would
// be about as wide as the work area (then at the work area's width / 1.8), 21 pixels of margin on
// each side and 14 above and below, the progress bar under the text when it has one. Native's wait
// window and the Qt frontend's lay it out alike; each measures with its own text.

#include <functional>

constexpr int WaitWindowHMargin = 21; // WAITWINDOW_HMARGIN
constexpr int WaitWindowVMargin = 14; // WAITWINDOW_VMARGIN
constexpr int WaitWindowDelayMs = 2000; // ReadDirectory: the window after 2 s of reading
constexpr int WaitWindowEscPollMs = 200; // its ESC checks, at most five a second

struct WaitWindowSize
{
    int cx = 0;
    int cy = 0;
};

struct WaitWindowLayout
{
    WaitWindowSize text;   // TextSize
    bool wrap = false;     // NeedWrap: DT_WORDBREAK at 'wrapWidth'
    int wrapWidth = 0;
    int clientWidth = 0;
    int clientHeight = 0;
    int textLeft = 0, textTop = 0;                    // PaintText's origin (the client centred)
    int barLeft = 0, barTop = 0, barRight = 0, barBottom = 0; // BarRect (a progress bar only)
};

// 'unwrapped': DT_CALCRECT | DT_LEFT | DT_NOPREFIX's size; 'wrapped(width)': the same with
// DT_WORDBREAK at 'width'; 'workAreaWidth': the monitor's work area holding the centre window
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
        l.clientHeight += 8; // room for the bar
        l.barLeft = WaitWindowHMargin;
        l.barTop = WaitWindowVMargin + l.text.cy + 7;
        l.barRight = l.barLeft + l.text.cx;
        l.barBottom = l.barTop + 4;
    }
    l.textLeft = (l.clientWidth - l.text.cx) / 2;
    l.textTop = (l.clientHeight - l.text.cy) / 2 - (progressBar ? 4 : 0);
    return l;
}
