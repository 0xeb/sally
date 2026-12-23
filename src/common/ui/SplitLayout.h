// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

constexpr int SplitLineWidth = 3;
constexpr int MinPanelWidth = 2;

struct SplitLayout
{
    int leftWidth = 0;
    int rightWidth = 0;
    int splitX = 0;
};

inline double ClampSplitPosition(double splitPosition)
{
    return splitPosition < 0 ? 0 : splitPosition > 1 ? 1 : splitPosition;
}

inline SplitLayout ComputeSplitLayout(int windowWidth, double splitPosition, int barWidth)
{
    splitPosition = ClampSplitPosition(splitPosition);
    SplitLayout layout;
    layout.leftWidth = static_cast<int>((windowWidth - barWidth) * splitPosition) - 1;
    if (layout.leftWidth < MinPanelWidth)
        layout.leftWidth = MinPanelWidth;
    layout.rightWidth = windowWidth - 2 - layout.leftWidth - barWidth;
    if (layout.rightWidth < MinPanelWidth)
    {
        layout.rightWidth = MinPanelWidth;
        layout.leftWidth = windowWidth - 2 - layout.rightWidth - barWidth;
    }
    layout.splitX = 1 + layout.leftWidth;
    return layout;
}

struct SplitDrag
{
    double position = 0;
    int barX = 0;
};

inline SplitDrag ComputeSplitDrag(int x, int anchor, int windowWidth, int barWidth)
{
    SplitDrag drag;
    drag.position = static_cast<double>(x - anchor) / (windowWidth - barWidth);
    if (drag.position >= 0.49 && drag.position <= 0.51)
    {
        x = (windowWidth - barWidth) / 2 + anchor;
        drag.position = 0.5;
    }
    drag.position = ClampSplitPosition(drag.position);
    int barX = x - anchor;
    if (barX < MinPanelWidth + 1)
        barX = MinPanelWidth + 1;
    int rightWidth = windowWidth - 2 - barX - barWidth;
    if (rightWidth < MinPanelWidth - 1)
    {
        rightWidth = MinPanelWidth - 1;
        barX = windowWidth - 2 - barWidth - rightWidth;
    }
    drag.barX = barX;
    return drag;
}

inline bool IsSplitPanelZoomed(double splitPosition, bool leftPanel)
{
    return leftPanel ? splitPosition >= 0.99 : splitPosition <= 0.01;
}

inline bool PaneSwapActiveLeft(bool leftActiveBefore, double splitPosition)
{
    const bool left = !leftActiveBefore;
    return IsSplitPanelZoomed(splitPosition, !left) ? !left : left;
}

inline void ToggleSplitZoom(double& splitPosition, double& beforeZoom, bool zoomLeftPanel)
{
    if (IsSplitPanelZoomed(splitPosition, true) || IsSplitPanelZoomed(splitPosition, false))
    {
        splitPosition = beforeZoom;
        if (IsSplitPanelZoomed(splitPosition, true) || IsSplitPanelZoomed(splitPosition, false))
            splitPosition = 0.5;
    }
    else
    {
        beforeZoom = splitPosition;
        splitPosition = zoomLeftPanel ? 1.0 : 0.0;
    }
}
