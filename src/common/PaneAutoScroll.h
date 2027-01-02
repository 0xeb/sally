// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdlib>

enum class PaneAutoScrollView
{
    Brief,
    Detailed,
    Icons,
};

inline int PaneAutoScrollInterval(PaneAutoScrollView view)
{
    return view == PaneAutoScrollView::Brief ? 200 : 100;
}

struct PaneAutoScrollRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

class PaneAutoScrollTicks
{
public:
    void Begin(bool inside, int x, int y)
    {
        inside_ = inside;
        counter_ = 0;
        if (inside)
            lastX_ = x, lastY_ = y;
    }
    bool Tick(int x, int y)
    {
        if (inside_ && lastX_ != x && lastY_ != y)
        {
            lastX_ = x, lastY_ = y;
            counter_ = 0;
            return false;
        }
        if (counter_ < 1)
        {
            counter_++;
            return false;
        }
        return true;
    }

private:
    bool inside_ = false;
    int counter_ = 0;
    int lastX_ = 0, lastY_ = 0;
};

struct PaneAutoScrollDelta
{
    int x = 0;
    int y = 0;
};

inline PaneAutoScrollDelta PaneAutoScrollDeltaAt(bool inside, int x, int y, const PaneAutoScrollRect& files,
                                                 PaneAutoScrollView view, int itemHeight)
{
    PaneAutoScrollDelta d;
    if (inside)
    {
        if (x >= files.left && x < files.right && y >= files.top && y < files.bottom)
        {
            const int border = 35;
            if (x < files.left + border)
                d.x = -1;
            else if (x > files.right - border)
                d.x = 1;
            if (view == PaneAutoScrollView::Detailed)
                d.x *= (border / 2);
            if (y < files.top + border)
                d.y = -1;
            else if (y > files.bottom - border)
                d.y = 1;
            if (view == PaneAutoScrollView::Icons)
                d.y *= itemHeight / 4;
        }
    }
    else
    {
        if (x < files.left)
            d.x = x - files.left;
        else if (x > files.right)
            d.x = x - files.right;
        if (y < files.top)
            d.y = y - files.top;
        else if (y > files.bottom)
            d.y = y - files.bottom;
    }
    return d;
}

struct PaneAutoScrollStep
{
    bool horizontal = false;
    int hPos = 0;
    bool vertical = false;
    int vPos = 0;
};

inline PaneAutoScrollStep PaneAutoScrollStepFor(PaneAutoScrollView view, const PaneAutoScrollDelta& d, int topIndex,
                                                int xOffset, int entireItemsInColumn)
{
    PaneAutoScrollStep s;
    switch (view)
    {
    case PaneAutoScrollView::Brief:
        if (d.x != 0 && entireItemsInColumn > 0)
        {
            const int leftColumn = topIndex / entireItemsInColumn;
            int myDelta = 1;
            if (std::abs(d.x) > 20)
                myDelta = 2;
            if (std::abs(d.x) > 50)
                myDelta = 3;
            s.horizontal = true;
            s.hPos = leftColumn + (d.x < 0 ? -myDelta : myDelta);
        }
        break;
    case PaneAutoScrollView::Detailed:
        if (d.x != 0)
        {
            s.horizontal = true;
            s.hPos = xOffset + d.x;
        }
        if (d.y != 0)
        {
            int rows = d.y / 10;
            if (rows == 0)
                rows = d.y < 0 ? -1 : 1;
            s.vertical = true;
            s.vPos = topIndex + rows;
        }
        break;
    case PaneAutoScrollView::Icons:
        if (d.y != 0)
        {
            int rows = d.y * 2;
            if (rows == 0)
                rows = d.y < 0 ? -1 : 1;
            s.vertical = true;
            s.vPos = topIndex + rows;
        }
        break;
    }
    return s;
}
