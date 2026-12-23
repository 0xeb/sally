// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../DpiScale.h"

#include <vector>

// The file list's column header (CHeaderLine) and the file list's inner layout (CFilesBox),
// toolkit-neutral. Native Sally and the Qt frontend use the same functions.

struct HeaderLineRect
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

// The sort arrow's cell (res/hdrwnd.bmp: ascending at x 0, descending at x 8), and the spacing
// the header counts in its units.
constexpr int HeaderSortBitmapWidth = 8;
constexpr int HeaderSortBitmapHeight = 8;
// The label's left inset in a column.
constexpr int HeaderLabelInset = 3;

// The header's height: the panel font's line with 2 above and below.
inline int HeaderLineHeight(int fontHeight)
{
    return fontHeight + 4;
}

// CFilesBox::LayoutChilds: in the list's client area, the horizontal scroll bar across the
// bottom, the vertical one at the right from the top down to it, the header across the top of
// what is left, and the file area below the header.
struct FilesBoxLayout
{
    HeaderLineRect bottomBar; // empty without a horizontal scroll bar
    HeaderLineRect vScroll;   // empty without a vertical scroll bar
    HeaderLineRect header;    // empty without a header line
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

// CHeaderLine::SetMinWidths: a column is never narrower than its label with 3 on each side
// inside its 1-pixel edges, plus the sort arrow and its spacing when it sorts; the Name column
// holding "Ext" adds that label and its own arrow.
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

// CHeaderLine::PaintItem, in the column's coordinates: the label at (3, (height - font) / 2),
// the sort arrow one arrow's width after it, centred vertically; "Ext" in the Name column
// three arrows' widths after the label, its own arrow one arrow's width after it.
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

// CHeaderLine::HitTest: in the Name column holding "Ext", the "Ext" part starts here (column
// coordinates); a click there sorts by extension.
inline int HeaderExtPartLeft(int labelWidth, int sortArrowWidth = HeaderSortBitmapWidth)
{
    return 1 + HeaderLabelInset + labelWidth + 3 * sortArrowWidth;
}

// CHeaderLine::HitTest: what a point of the header is over - nothing, a column (its label), or
// the divider at a column's right edge, which only a column with its own width has (2 pixels
// each side of the edge); 'index' the column, 'columnLeft' its left edge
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

// 'widths' and 'fixed' the columns'; 'xOffset' the list's horizontal scroll (CFilesBox::XOffset);
// 'width', 'height' the header's size. Over the Name column's "Ext" part: the caller compares
// x - columnLeft with HeaderExtPartLeft.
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

// Dragging a divider: the column's width follows the pointer, never below its minimum
inline int HeaderDragWidth(int columnLeft, int x, int minWidth)
{
    const int width = x - columnLeft;
    return width < minWidth ? minWidth : width;
}
