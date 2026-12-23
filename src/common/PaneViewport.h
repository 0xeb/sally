// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// What part of a pane's rows shows (the Detailed view), toolkit-neutral: the first row shown and
// the columns' sideways offset, the rows that fit whole, the minimal scroll that brings a row into
// view (never centring), the scroll codes of the bars and the keys, the scroll bars' range, page and
// position, the correction after a resize, the wheel's arithmetic, the row under a point. Native's
// CFilesBox and the Qt panes compute these alike; each scrolls and repaints its own way.

#include <algorithm>
#include <cstdint>

// UpdateInternalData: the rows that fit whole (at least one)
inline int PaneEntireRows(int filesHeight, int itemHeight)
{
    const int rows = itemHeight > 0 ? filesHeight / itemHeight : 1;
    return rows < 1 ? 1 : rows;
}

// EnsureItemVisible: the first row shown after 'index' is brought into view - above the view it
// becomes the first row, below the last whole row it becomes the last whole one; 'partialOk'
// (a click: SetCaretIndex's scroll) leaves a partly shown last row as it is
inline int PaneEnsureVisibleTop(int top, int index, int entire, int itemHeight, int filesHeight, bool partialOk)
{
    if (index < top)
        return index;
    if (index > top + entire - 1 && (!partialOk || itemHeight * (index - top) >= filesHeight))
        return index - entire + 1;
    return top;
}

// IsItemVisible (Detailed): any part of the row shows; 'whole' tells whether all of it does
inline bool PaneRowVisible(int top, int index, int entire, int itemHeight, int filesHeight, bool* whole = nullptr)
{
    const int y = (index - top) * itemHeight;
    const bool any = index >= top && y < filesHeight;
    if (whole != nullptr)
        *whole = index >= top && index <= top + entire - 1;
    return any;
}

// The bars' and the keys' scroll codes (SB_LINEUP ... SB_THUMBPOSITION)
enum class PaneScroll
{
    LineUp,
    LineDown,
    PageUp,
    PageDown,
    Position, // to 'pos' (the thumb, the wheel)
    None,     // any other code (SB_ENDSCROLL after a bar's drag): no move, the clamp only
};

// OnVScroll (Detailed): the new first row, clamped to 0 .. count - entire; no scroll at all when
// every row fits (entire + 1 > count)
inline int PaneVScrollTop(int top, int itemsCount, int entire, PaneScroll code, int pos)
{
    if (entire + 1 > itemsCount)
        return top;
    int next = top;
    const int page = entire - 1 > 0 ? entire - 1 : 1;
    switch (code)
    {
    case PaneScroll::LineUp:
        next--;
        break;
    case PaneScroll::LineDown:
        next++;
        break;
    case PaneScroll::PageUp:
        next -= page;
        break;
    case PaneScroll::PageDown:
        next += page;
        break;
    case PaneScroll::Position:
        next = pos;
        break;
    case PaneScroll::None:
        break;
    }
    if (next < 0)
        next = 0;
    if (next >= itemsCount - entire + 1)
        next = itemsCount - entire;
    return next;
}

// OnHScroll (Detailed): the new sideways offset in pixels - a line is a row's height, a page the
// file area's width - clamped to 0 .. itemWidth - filesWidth; no scroll when the columns fit
inline int PaneHScrollOffset(int xOffset, int itemWidth, int filesWidth, int itemHeight, PaneScroll code, int pos)
{
    if (filesWidth + 1 > itemWidth)
        return xOffset;
    int next = xOffset;
    switch (code)
    {
    case PaneScroll::LineUp:
        next -= itemHeight;
        break;
    case PaneScroll::LineDown:
        next += itemHeight;
        break;
    case PaneScroll::PageUp:
        next -= filesWidth;
        break;
    case PaneScroll::PageDown:
        next += filesWidth;
        break;
    case PaneScroll::Position:
        next = pos;
        break;
    case PaneScroll::None:
        break;
    }
    if (next < 0)
        next = 0;
    if (next >= itemWidth - filesWidth + 1)
        next = itemWidth - filesWidth;
    return next;
}

// SetupScrollBars (Detailed): what SetScrollInfo is given (SIF_DISABLENOSCROLL: a bar whose page
// holds the whole range shows disabled)
struct PaneScrollInfo
{
    int min = 0;
    int max = 0;
    int page = 0;
    int pos = 0;

    // the bar is disabled: everything fits in a page (SetScrollInfo's rule: max - min + 1 <= page)
    bool Disabled() const { return max - min + 1 <= page; }
};

inline PaneScrollInfo PaneVScrollInfo(int top, int itemsCount, int entire)
{
    return {0, itemsCount, entire + 1, top};
}

inline PaneScrollInfo PaneHScrollInfo(int xOffset, int itemWidth, int filesWidth)
{
    return {0, itemWidth, filesWidth + 1, xOffset};
}

// CheckAndCorrectBoundaries (Detailed): after a resize, no empty space below the last row while
// rows are above, none right of the last column while columns are left of the view
inline void PaneCorrectBoundaries(int& top, int& xOffset, int itemsCount, int entire, int itemWidth, int filesWidth)
{
    if (xOffset > 0 && itemWidth - xOffset < filesWidth + 1)
        xOffset = itemWidth - filesWidth;
    if (itemWidth < filesWidth + 1)
        xOffset = 0;
    if (top > 0 && itemsCount - top < entire + 1)
        top = itemsCount - entire;
    if (itemsCount < entire + 1)
        top = 0;
}

// WM_USER_MOUSEWHEEL: the wheel's notches accumulated in thousandths of WHEEL_DELTA (a direction
// change starts again); the lines to scroll (positive: up, toward the first row), 'wheelScroll'
// lines per notch
inline int PaneWheelLines(int& accumulator, int zDelta, int wheelScroll)
{
    if ((zDelta < 0 && accumulator > 0) || (zDelta > 0 && accumulator < 0))
        accumulator = 0;
    accumulator += 1000 * zDelta;
    const int stepsPerLine = (std::max)(1, (1000 * 120) / (std::max)(1, wheelScroll));
    const int lines = accumulator / stepsPerLine;
    accumulator -= lines * stepsPerLine;
    return lines;
}

// The Detailed view's wheel lines per notch: the system's (WHEEL_PAGESCROLL included), at most a
// page less one row, at least one
// WM_USER_MOUSEHWHEEL (the tilt, a trackpad's sideways swipe; Detailed and Brief only): the step per
// notch - Detailed: an item's height times the desktop's characters per notch (SPI_GETWHEELSCROLLCHARS),
// at most the bar's page less one; Brief: a column. Used with PaneWheelLines and an accumulator of its
// own; the result moves the bar's position forward (a tilt right). A step past 120000 is as good as
// one (PaneWheelLines' steps per line are then 1), so the unsigned page's wrap is kept in range.
inline int PaneSidewaysWheelScroll(bool detailed, int itemHeight, std::uint32_t scrollChars, std::uint32_t page)
{
    std::uint32_t wheelScroll = 1;
    if (detailed)
    {
        wheelScroll = static_cast<std::uint32_t>(itemHeight) * scrollChars;
        wheelScroll = (std::max)(static_cast<std::uint32_t>(1), (std::min)(wheelScroll, page - 1));
    }
    return static_cast<int>((std::min)(wheelScroll, static_cast<std::uint32_t>(1000 * 120 + 1)));
}

inline int PaneDetailedWheelScroll(std::uint32_t systemLines, int page)
{
    const std::int64_t lines = (std::min<std::int64_t>)(systemLines, static_cast<std::int64_t>(page) - 1);
    return static_cast<int>((std::max<std::int64_t>)(1, lines));
}

// GetIndex (Detailed): the row under 'y' (relative to the file area) into 'row'; 'x' (likewise)
// past the columns hits nothing (false, 'row' untouched) unless 'nearest'
inline bool PaneDetailedRowAt(int x, int y, int top, int xOffset, int itemHeight, int itemWidth, bool nearest, int& row)
{
    if (itemHeight <= 0 || !(x + xOffset < itemWidth || nearest))
        return false;
    row = y / itemHeight + top;
    return true;
}

// ---- The Brief view (CFilesBox, vmBrief): the names in columns, top to bottom, scrolled by whole
// columns; the first row shown (TopIndex) is always a column's first

// UpdateInternalData: the rows a column holds (no partial row is ever shown), the columns of the
// listing and the columns shown whole (at least one, at most all)
struct PaneBriefMetrics
{
    int entireItemsInColumn = 1;
    int columnsCount = 0;
    int entireColumnsCount = 1;
};

inline PaneBriefMetrics PaneBriefLayout(int itemsCount, int filesWidth, int filesHeight, int itemWidth, int itemHeight)
{
    PaneBriefMetrics m;
    m.entireItemsInColumn = PaneEntireRows(filesHeight, itemHeight);
    m.columnsCount = (itemsCount + (m.entireItemsInColumn - 1)) / m.entireItemsInColumn;
    m.entireColumnsCount = itemWidth > 0 ? filesWidth / itemWidth : 1;
    if (m.entireColumnsCount < 1)
        m.entireColumnsCount = 1;
    if (m.entireColumnsCount > m.columnsCount)
        m.entireColumnsCount = m.columnsCount;
    return m;
}

// RefreshListBox: an item as wide as the widest name and two icons (at least four: ".." in an
// empty panel stays clickable), as tall as the text and four (at least an icon and one)
inline void PaneBriefItemSize(int widestName, int textHeight, int icon, int& width, int& height)
{
    width = widestName + 2 * icon;
    if (width < 4 * icon)
        width = 4 * icon;
    height = textHeight + 4;
    if (height < icon + 1)
        height = icon + 1;
}

// GetItemRect: item 'index' in the file area (its left and top; the item's size is the caller's)
inline void PaneBriefItemOrigin(int index, int top, int entireItemsInColumn, int itemWidth, int itemHeight, int& x, int& y)
{
    x = (index - top) / entireItemsInColumn * itemWidth;
    y = (index - top) % entireItemsInColumn * itemHeight;
}

// GetIndex: the item under (x, y) in the file area, -1 for none (past a column's rows; 'nearest'
// takes the column's last row); with full-row selection the item's last 10 pixels are left for the
// selection box. The label check without full-row selection is the caller's (PaneLabelWidth).
inline int PaneBriefIndexAt(int x, int y, int top, int entireItemsInColumn, int itemWidth, int itemHeight, bool nearest,
                            bool fullRowSelect)
{
    const int row = y / itemHeight;
    int index = -1;
    if (row <= entireItemsInColumn - 1)
        index = top + (x / itemWidth) * entireItemsInColumn + row;
    else if (nearest)
        index = top + (x / itemWidth) * entireItemsInColumn + entireItemsInColumn - 1;
    if (!nearest && fullRowSelect && x % itemWidth >= itemWidth - 10)
        index = -1;
    return index;
}

// OnHScroll (Brief): the first column shown after a scroll by a column, a page of whole columns or
// to 'pos'; nothing when every column shows
inline int PaneBriefScrollTop(int top, const PaneBriefMetrics& m, PaneScroll code, int pos)
{
    if (m.entireColumnsCount >= m.columnsCount)
        return top;
    int left = top / m.entireItemsInColumn;
    switch (code)
    {
    case PaneScroll::LineUp:
        left -= 1;
        break;
    case PaneScroll::LineDown:
        left += 1;
        break;
    case PaneScroll::PageUp:
        left -= m.entireColumnsCount;
        break;
    case PaneScroll::PageDown:
        left += m.entireColumnsCount;
        break;
    case PaneScroll::Position:
        left = pos;
        break;
    case PaneScroll::None:
        break;
    }
    if (left < 0)
        left = 0;
    if (left > m.columnsCount - m.entireColumnsCount)
        left = m.columnsCount - m.entireColumnsCount;
    return left * m.entireItemsInColumn;
}

// SetupScrollBars (Brief): the horizontal bar counts columns - the first one shown, all of them, a
// page of the whole ones and one
inline PaneScrollInfo PaneBriefHScrollInfo(int top, const PaneBriefMetrics& m)
{
    PaneScrollInfo info;
    info.pos = top / m.entireItemsInColumn;
    info.max = m.columnsCount;
    info.page = m.entireColumnsCount + 1;
    return info;
}

// EnsureItemVisible (Brief): the first row shown once 'index' is brought into view - its column
// first when left of the view; right of it, the column last of the whole ones ('partialOk': a
// partly shown column is enough when it starts inside the area); PredictTopIndex is partialOk false
inline int PaneBriefEnsureVisibleTop(int top, int index, const PaneBriefMetrics& m, int itemWidth, int filesWidth,
                                     bool partialOk)
{
    const int leftCol = top / m.entireItemsInColumn;
    int newLeftCol = leftCol;
    const int col = index / m.entireItemsInColumn;
    if (col < leftCol)
        newLeftCol = col;
    else if (col >= leftCol + m.entireColumnsCount)
    {
        if (!partialOk || itemWidth * (col - leftCol) >= filesWidth)
        {
            newLeftCol = col - m.entireColumnsCount + 1;
            if (newLeftCol > m.columnsCount - m.entireColumnsCount)
                newLeftCol = m.columnsCount - m.entireColumnsCount;
        }
    }
    return newLeftCol * m.entireItemsInColumn;
}

// IsItemVisible (Brief): shown at all, and whole
inline bool PaneBriefItemVisible(int top, int index, const PaneBriefMetrics& m, int itemWidth, int filesWidth, bool* whole)
{
    const int leftCol = top / m.entireItemsInColumn;
    const int col = index / m.entireItemsInColumn;
    if (whole != nullptr)
        *whole = false;
    if (col < leftCol)
        return false;
    if (col >= leftCol + m.entireColumnsCount)
        return itemWidth * (col - leftCol) < filesWidth;
    if (whole != nullptr)
        *whole = true;
    return true;
}

// GetVisibleItems (Brief): the items of the columns shown, a partly shown one included
inline int PaneBriefVisibleCount(const PaneBriefMetrics& m, int itemWidth, int filesWidth)
{
    return (m.entireColumnsCount + (itemWidth * m.entireColumnsCount < filesWidth ? 1 : 0)) * m.entireItemsInColumn;
}

// CheckAndCorrectBoundaries (Brief): when the columns from the first one shown leave more than an
// item's width empty, the last columns are shown
inline int PaneBriefCorrectTop(int top, int itemsCount, const PaneBriefMetrics& m, int itemWidth, int filesWidth)
{
    const int col = itemsCount / m.entireItemsInColumn - top / m.entireItemsInColumn;
    if (col * itemWidth < filesWidth - itemWidth)
        return (m.columnsCount - m.entireColumnsCount) * m.entireItemsInColumn;
    return top;
}

// LayoutChilds: a resize changing a column's rows keeps the first row a column's first
inline int PaneBriefSnapTop(int top, int entireItemsInColumn)
{
    return top / entireItemsInColumn * entireItemsInColumn;
}
