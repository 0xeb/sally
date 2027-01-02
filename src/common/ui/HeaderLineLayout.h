// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../DpiScale.h"

#include <vector>

struct HeaderLineRect
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

constexpr int HeaderSortBitmapWidth = 8;
constexpr int HeaderSortBitmapHeight = 8;
constexpr int HeaderLabelInset = 3;

inline int HeaderLineHeight(int fontHeight)
{
    return fontHeight + 4;
}

struct FilesBoxLayout
{
    HeaderLineRect bottomBar;
    HeaderLineRect vScroll;
    HeaderLineRect header;
    HeaderLineRect files;
};

inline FilesBoxLayout ComputeFilesBoxLayout(int clientWidth, int clientHeight, int fontHeight, bool hScroll,
                                            int hScrollHeight, bool vScroll, int vScrollWidth, bool header)
{
    FilesBoxLayout l;
    l.files = {0, 0, clientWidth, clientHeight};
    if (clientWidth <= 0 || clientHeight <= 0)
        return l;
    if (hScroll)
    {
        l.bottomBar = {0, l.files.bottom - hScrollHeight, l.files.right, l.files.bottom};
        l.files.bottom -= hScrollHeight;
    }
    if (vScroll)
    {
        l.vScroll = {l.files.right - vScrollWidth, 0, l.files.right, l.files.bottom};
        l.files.right -= vScrollWidth;
    }
    if (header)
    {
        l.header = l.files;
        l.header.bottom = l.header.top + HeaderLineHeight(fontHeight);
        l.files.top = l.header.bottom;
    }
    return l;
}

inline int HeaderColumnMinWidth(int labelWidth, bool sortable, bool extInName, int extWidth,
                                int sortArrowWidth = HeaderSortBitmapWidth)
{
    int width = 1 + HeaderLabelInset + labelWidth + HeaderLabelInset + 1;
    if (sortable)
        width += 2 * sortArrowWidth;
    if (extInName)
        width += sortArrowWidth + extWidth + 2 * sortArrowWidth;
    return width;
}

inline int HeaderLabelY(int headerHeight, int fontHeight)
{
    return (headerHeight - fontHeight) / 2;
}

constexpr int HeaderSortPixels(int dpi)
{
    return HeaderSortBitmapWidth * sally::dpi::ScalePercentForDpi(dpi) / 100;
}

inline int HeaderSortArrowX(int labelWidth, int sortArrowWidth = HeaderSortBitmapWidth)
{
    return HeaderLabelInset + labelWidth + sortArrowWidth;
}

inline int HeaderSortArrowY(int headerHeight, int sortArrowHeight = HeaderSortBitmapHeight)
{
    return (headerHeight - sortArrowHeight) / 2;
}

inline int HeaderExtLabelX(int labelWidth, int sortArrowWidth = HeaderSortBitmapWidth)
{
    return HeaderLabelInset + labelWidth + 3 * sortArrowWidth;
}

inline int HeaderExtSortArrowX(int labelWidth, int extWidth, int sortArrowWidth = HeaderSortBitmapWidth)
{
    return HeaderExtLabelX(labelWidth, sortArrowWidth) + extWidth + sortArrowWidth;
}

inline int HeaderExtPartLeft(int labelWidth, int sortArrowWidth = HeaderSortBitmapWidth)
{
    return 1 + HeaderLabelInset + labelWidth + 3 * sortArrowWidth;
}

enum class HeaderHit
{
    None,
    Item,
    Divider,
};

struct HeaderHitResult
{
    HeaderHit hit = HeaderHit::None;
    int index = -1;
    int columnLeft = 0;
};

inline HeaderHitResult HeaderHitTest(const std::vector<int>& widths, const std::vector<bool>& fixed, int xOffset, int x,
                                     int y, int width, int height)
{
    HeaderHitResult r;
    if (x < 0 || x > width || y < 0 || y > height)
        return r;
    int left = -xOffset;
    for (size_t i = 0; i < widths.size(); i++)
    {
        const int right = left + widths[i];
        if (x >= left && x < right)
        {
            if (x < left + 2 && i > 0 && fixed[i - 1])
            {
                r.hit = HeaderHit::Divider;
                r.index = static_cast<int>(i) - 1;
                r.columnLeft = left - widths[i - 1];
                return r;
            }
            r.index = static_cast<int>(i);
            r.columnLeft = left;
            r.hit = x >= right - 2 && fixed[i] ? HeaderHit::Divider : HeaderHit::Item;
            return r;
        }
        left = right;
    }
    return r;
}

inline int HeaderDragWidth(int columnLeft, int x, int minWidth)
{
    const int width = x - columnLeft;
    return width < minWidth ? minWidth : width;
}
