// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>

inline int PaneEntireRows(int filesHeight, int itemHeight)
{
    const int rows = itemHeight > 0 ? filesHeight / itemHeight : 1;
    return rows < 1 ? 1 : rows;
}

inline int PaneEnsureVisibleTop(int top, int index, int entire, int itemHeight, int filesHeight, bool partialOk)
{
    if (index < top)
        return index;
    if (index > top + entire - 1 && (!partialOk || itemHeight * (index - top) >= filesHeight))
        return index - entire + 1;
    return top;
}

inline bool PaneRowVisible(int top, int index, int entire, int itemHeight, int filesHeight, bool* whole = nullptr)
{
    const int y = (index - top) * itemHeight;
    const bool any = index >= top && y < filesHeight;
    if (whole != nullptr)
        *whole = index >= top && index <= top + entire - 1;
    return any;
}

enum class PaneScroll
{
    LineUp,
    LineDown,
    PageUp,
    PageDown,
    Position,
    None,
};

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

struct PaneScrollInfo
{
    int min = 0;
    int max = 0;
    int page = 0;
    int pos = 0;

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

inline bool PaneDetailedRowAt(int x, int y, int top, int xOffset, int itemHeight, int itemWidth, bool nearest, int& row)
{
    if (itemHeight <= 0 || !(x + xOffset < itemWidth || nearest))
        return false;
    row = y / itemHeight + top;
    return true;
}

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

inline void PaneBriefItemSize(int widestName, int textHeight, int icon, int& width, int& height)
{
    width = widestName + 2 * icon;
    if (width < 4 * icon)
        width = 4 * icon;
    height = textHeight + 4;
    if (height < icon + 1)
        height = icon + 1;
}

inline void PaneBriefItemOrigin(int index, int top, int entireItemsInColumn, int itemWidth, int itemHeight, int& x, int& y)
{
    x = (index - top) / entireItemsInColumn * itemWidth;
    y = (index - top) % entireItemsInColumn * itemHeight;
}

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

inline PaneScrollInfo PaneBriefHScrollInfo(int top, const PaneBriefMetrics& m)
{
    PaneScrollInfo info;
    info.pos = top / m.entireItemsInColumn;
    info.max = m.columnsCount;
    info.page = m.entireColumnsCount + 1;
    return info;
}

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

inline int PaneBriefVisibleCount(const PaneBriefMetrics& m, int itemWidth, int filesWidth)
{
    return (m.entireColumnsCount + (itemWidth * m.entireColumnsCount < filesWidth ? 1 : 0)) * m.entireItemsInColumn;
}

inline int PaneBriefCorrectTop(int top, int itemsCount, const PaneBriefMetrics& m, int itemWidth, int filesWidth)
{
    const int col = itemsCount / m.entireItemsInColumn - top / m.entireItemsInColumn;
    if (col * itemWidth < filesWidth - itemWidth)
        return (m.columnsCount - m.entireColumnsCount) * m.entireItemsInColumn;
    return top;
}

inline int PaneBriefSnapTop(int top, int entireItemsInColumn)
{
    return top / entireItemsInColumn * entireItemsInColumn;
}
