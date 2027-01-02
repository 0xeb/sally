// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneViewport.h"
#include "TileGeometry.h"

#include <cwchar>
#include <string>
#include <vector>

struct PaneGridMetrics
{
    int entireRows = 1;
    int columns = 1;
    int rows = 0;
};

inline PaneGridMetrics PaneGridLayout(int itemsCount, int filesWidth, int filesHeight, int itemWidth, int itemHeight)
{
    PaneGridMetrics m;
    m.entireRows = PaneEntireRows(filesHeight, itemHeight);
    m.columns = itemWidth > 0 ? filesWidth / itemWidth : 1;
    if (m.columns < 1)
        m.columns = 1;
    m.rows = (itemsCount + (m.columns - 1)) / m.columns;
    return m;
}

inline void PaneIconsItemSize(int icon32, int spacingHorz, int spacingVert, int& width, int& height)
{
    width = icon32 + spacingHorz;
    height = icon32 + spacingVert;
}

inline void PaneGridItemOrigin(int index, int top, int columns, int itemWidth, int itemHeight, int& x, int& y)
{
    x = (index % columns) * itemWidth;
    y = (index / columns) * itemHeight - top;
}

inline int PaneGridScrollTop(int top, const PaneGridMetrics& m, int itemHeight, int filesHeight, PaneScroll code, int pos)
{
    int next = top;
    int lineDelta = itemHeight;
    if (itemHeight >= filesHeight)
        lineDelta = (std::max)(1, filesHeight);
    switch (code)
    {
    case PaneScroll::LineUp:
        next -= lineDelta;
        break;
    case PaneScroll::LineDown:
        next += lineDelta;
        break;
    case PaneScroll::PageUp:
    case PaneScroll::PageDown:
    {
        int delta = m.entireRows * lineDelta;
        if (delta <= 0)
            delta = 1;
        next += code == PaneScroll::PageUp ? -delta : delta;
        break;
    }
    case PaneScroll::Position:
        next = pos;
        break;
    case PaneScroll::None:
        break;
    }
    if (next > m.rows * itemHeight - filesHeight)
        next = m.rows * itemHeight - filesHeight;
    if (next < 0)
        next = 0;
    return next;
}

inline PaneScrollInfo PaneGridVScrollInfo(int top, const PaneGridMetrics& m, int itemHeight, int filesHeight)
{
    return {0, m.rows * itemHeight, filesHeight + 1, top};
}

inline int PaneGridEnsureVisibleTop(int top, int index, int columns, int itemHeight, int filesHeight, bool scroll)
{
    const int itemTop = (index / columns) * itemHeight;
    const int itemBottom = itemTop + itemHeight;
    if (itemTop < top)
    {
        if (!scroll || itemBottom <= top)
            return itemTop;
    }
    else if (itemBottom > top + filesHeight)
    {
        if (!scroll || itemTop >= top + filesHeight)
            return itemBottom - filesHeight;
    }
    return top;
}

inline bool PaneGridItemVisible(int top, int index, int columns, int itemHeight, int filesHeight, bool* whole = nullptr)
{
    if (whole != nullptr)
        *whole = false;
    const int itemTop = (index / columns) * itemHeight;
    const int itemBottom = itemTop + itemHeight;
    if (itemBottom <= top || itemTop >= top + filesHeight)
        return false;
    if (whole != nullptr)
        *whole = itemTop >= top && itemBottom <= top + filesHeight;
    return true;
}

inline void PaneGridVisibleRange(int top, int columns, int itemHeight, int filesHeight, int& first, int& count)
{
    first = count = 0;
    if (itemHeight != 0)
    {
        first = (top / itemHeight) * columns;
        const int last = ((top + filesHeight - 1) / itemHeight) * columns + columns - 1;
        if (last >= first)
            count = last - first + 1;
    }
    if (first < 0)
        first = 0;
    if (count < 0)
        count = 0;
}

inline int PaneGridCorrectTop(int top, const PaneGridMetrics& m, int itemHeight, int filesHeight)
{
    int next = top;
    if (next > 0 && m.rows * itemHeight - next < filesHeight)
        next = m.rows * itemHeight - filesHeight;
    if (next < 0)
        next = 0;
    return next;
}

inline int PaneGridIndexAt(int x, int y, int top, const PaneGridMetrics& m, int itemsCount, int itemWidth, int itemHeight,
                           bool nearest)
{
    int index = -1;
    bool found = false;
    const int itemY = (y + top) / itemHeight;
    const int itemX = x / itemWidth;
    if (itemX < m.columns)
        index = itemY * m.columns + itemX, found = true;
    else if (nearest)
        index = itemY * m.columns + m.columns - 1, found = true;
    if (!found || index < 0 || index >= itemsCount)
        return nearest ? itemsCount - 1 : -1;
    return index;
}

struct PaneIconsLabel
{
    int line1Length = 0;
    bool line1Ellipsis = false;
    int line1Width = 0;
    int line2Start = 0;
    int line2Length = 0;
    bool line2Ellipsis = false;
    int line2Width = 0;
    int maxWidth = 0;
};

inline PaneIconsLabel PaneIconsSplitName(const wchar_t* text, const std::vector<int>& ends, int maxWidth, int ellipsisWidth)
{
    PaneIconsLabel label;
    const int textLength = static_cast<int>(ends.size());
    auto end = [&ends](int i) { return i >= 0 ? ends[static_cast<size_t>(i)] : 0; };
    const int total = textLength > 0 ? ends.back() : 0;
    if (total > maxWidth)
    {
        int lastSpaceIndex = -1;
        const int maxW = maxWidth;
        int index = 0;
        while (index < maxW)
        {
            if (text[index] == L' ')
                lastSpaceIndex = index;
            if (end(index) <= maxW)
                index++;
            else
                break;
        }
        if (lastSpaceIndex != -1)
        {
            if (lastSpaceIndex > 0)
            {
                label.line1Length = lastSpaceIndex;
                label.line1Width = end(lastSpaceIndex - 1);
            }
            index = lastSpaceIndex + 1;
        }
        else
        {
            int backTrackIndex = index - 1;
            while (end(backTrackIndex) + ellipsisWidth > maxW && backTrackIndex > 0)
                backTrackIndex--;
            label.line1Length = backTrackIndex;
            label.line1Ellipsis = true;
            label.line1Width = end(backTrackIndex - 1) + ellipsisWidth;
            while (index < textLength)
            {
                if (text[index++] == L' ')
                    break;
            }
        }
        if (index < textLength)
        {
            const int oldIndex = index;
            const int offsetX = index > 0 ? end(index - 1) : 0;
            while (index < textLength)
            {
                if (end(index) - offsetX < maxW)
                    index++;
                else
                    break;
            }
            label.line2Start = oldIndex;
            if (index < textLength)
            {
                int backTrackIndex = index - 1;
                while (end(backTrackIndex) - offsetX + ellipsisWidth > maxW && backTrackIndex > oldIndex)
                    backTrackIndex--;
                label.line2Length = backTrackIndex - oldIndex;
                label.line2Ellipsis = true;
                label.line2Width = end(backTrackIndex - 1) - offsetX + ellipsisWidth;
            }
            else
            {
                label.line2Length = index - oldIndex;
                label.line2Width = end(index - 1) - offsetX;
            }
        }
    }
    else
    {
        label.line1Length = textLength;
        label.line1Width = total;
    }
    label.maxWidth = (std::max)(label.line1Width, label.line2Width);
    return label;
}

inline std::wstring PaneIconsLabelLine(const wchar_t* text, int start, int length, bool ellipsis)
{
    std::wstring line(text + start, static_cast<size_t>(length > 0 ? length : 0));
    if (ellipsis)
        line += L"...";
    return line;
}

struct PaneIconsCell
{
    int iconX = 0, iconY = 0;
    int boxLeft = 0, boxTop = 0, boxRight = 0, boxBottom = 0;
    int textY = 0;
};

inline PaneIconsCell PaneIconsCellLayout(int itemWidth, int icon32, int iconSize, int fontHeight, int labelWidth, bool twoLines)
{
    PaneIconsCell c;
    c.iconX = (itemWidth - iconSize) / 2;
    c.iconY = 2;
    c.textY = 2 + icon32 + 4;
    c.boxLeft = (itemWidth - labelWidth) / 2 - 2;
    c.boxTop = c.textY - 2;
    c.boxRight = c.boxLeft + labelWidth + 4;
    c.boxBottom = c.textY + fontHeight + 2 + (twoLines ? fontHeight : 0);
    return c;
}

inline bool PaneIconsHit(int px, int py, int itemWidth, int fontHeight, int labelWidth, bool twoLines, bool upDir)
{
    const int iconLeft = (itemWidth - 32) / 2;
    const bool hitIcon = px >= iconLeft && px < iconLeft + 32 && py >= 2 && py < 2 + 32;
    int width = labelWidth + 4;
    if (upDir)
        width = (std::max)(width, 32 + 4);
    const int left = (itemWidth - width) / 2;
    const int top = 2 + 32;
    int bottom = top + 3 + 2 + fontHeight + 2;
    if (twoLines)
        bottom += fontHeight;
    const bool hitText = px >= left && px < left + width && py >= top && py < bottom;
    return hitIcon || hitText;
}

constexpr int PaneTilesLeftMargin = 4;

inline void PaneTilesItemSize(int icon48, int spacingVert, int fontHeight, int& width, int& height)
{
    int w = icon48;
    if (w < 48)
        w = 48;
    w += static_cast<int>(2.5 * static_cast<double>(w));
    width = w;
    height = (std::max)(3 * fontHeight + 4, icon48 + spacingVert);
}

inline int PaneTilesMaxTextWidth(int itemWidth, int icon48)
{
    return itemWidth - PaneTilesLeftMargin - icon48 - PaneTilesLeftMargin - 4;
}

struct PaneTilesLine
{
    int length = 0;
    bool ellipsis = false;
    bool dot = false;
};

inline PaneTilesLine PaneTilesFitLine(const std::vector<int>& ends, int maxWidth, int ellipsisWidth, int& widthNeeded)
{
    PaneTilesLine line;
    const int length = static_cast<int>(ends.size());
    line.length = length;
    if (length == 0)
        return line;
    int fit = 0;
    while (fit < length && ends[static_cast<size_t>(fit)] <= maxWidth)
        fit++;
    if (fit < length)
    {
        if (widthNeeded < maxWidth)
            widthNeeded = maxWidth;
        while (fit > 0 && ends[static_cast<size_t>(fit - 1)] + ellipsisWidth > maxWidth)
            fit--;
        if (fit > 0)
        {
            line.length = fit;
            line.ellipsis = true;
        }
        else
        {
            line.length = 1;
            line.dot = true;
        }
    }
    else if (widthNeeded < ends.back())
        widthNeeded = ends.back();
    return line;
}

inline std::wstring PaneTilesLineText(const std::wstring& text, const PaneTilesLine& line)
{
    std::wstring shown = text.substr(0, static_cast<size_t>(line.length));
    if (line.ellipsis)
        shown += L"...";
    else if (line.dot)
        shown += L'.';
    return shown;
}

struct PaneTilesCell
{
    int iconX = 0, iconY = 0;
    int boxLeft = 0, boxTop = 0, boxRight = 0, boxBottom = 0;
    int insideLeft = 0, insideTop = 0, insideRight = 0;
    int textX = 0, textY = 0;
    int bandBottom[3] = {0, 0, 0};
};

inline PaneTilesCell PaneTilesCellLayout(int itemHeight, int icon48, int fontHeight, int widthNeeded,
                                         int lines, bool focusFrame)
{
    PaneTilesCell c;
    c.iconX = PaneTilesLeftMargin;
    c.iconY = TileIconOffsetY(itemHeight, icon48);
    const int outerLeft = PaneTilesLeftMargin + icon48;
    c.boxLeft = outerLeft + 2;
    c.boxRight = c.boxLeft + 2 + widthNeeded + 2 + 1;
    const int textH = lines * fontHeight + 4;
    c.textX = c.boxLeft + 2;
    c.boxTop = (itemHeight - textH) / 2;
    c.boxBottom = c.boxTop + textH;
    c.insideLeft = c.boxLeft + (focusFrame ? 1 : 0);
    c.insideRight = c.boxRight - (focusFrame ? 1 : 0);
    c.insideTop = c.boxTop + (focusFrame ? 1 : 0);
    c.textY = c.boxTop + 2;
    int bottom = c.textY + fontHeight;
    for (int line = 0; line < lines && line < 3; line++)
    {
        if (line > 0)
            bottom += fontHeight;
        c.bandBottom[line] = bottom + (line == lines - 1 ? (focusFrame ? 1 : 2) : 0);
    }
    return c;
}

inline bool PaneTilesHit(int px, int py, int itemHeight, int icon48, int fontHeight, int widthNeeded, int lines)
{
    const int iconTop = TileIconOffsetY(itemHeight, icon48);
    const bool hitIcon = px >= PaneTilesLeftMargin && px < PaneTilesLeftMargin + icon48 && py >= iconTop && py < iconTop + icon48;
    const int textH = lines * fontHeight + 4;
    const int left = PaneTilesLeftMargin + icon48 + 2;
    const int top = (itemHeight - textH) / 2;
    const bool hitText = px >= left && px < left + widthNeeded + 5 && py >= top && py < top + textH;
    return hitIcon || hitText;
}

constexpr int PaneThumbnailSizeMin = 48;
constexpr int PaneThumbnailSizeDefault = 94;
constexpr int PaneThumbnailSizeMax = 1000;
constexpr int PaneThumbnailSpacingHorz = 19;
constexpr int PaneThumbnailIconSize = 48;

inline int PaneThumbnailSizeValid(int size)
{
    return size < PaneThumbnailSizeMin || size > PaneThumbnailSizeMax ? PaneThumbnailSizeDefault : size;
}

inline void PaneThumbnailsItemSize(int size, int spacingHorz, int spacingVert, int& width, int& height)
{
    width = size + 2 + spacingHorz;
    height = size + 2 + spacingVert;
}

inline int PaneThumbnailWheelSize(int size, int& accumulator, int delta)
{
    const int stepsPerLine = (1000 * 120) / 15;
    accumulator += 1000 * delta;
    const int lines = accumulator / stepsPerLine;
    if (lines == 0)
        return size;
    accumulator -= lines * stepsPerLine;
    size += lines;
    return size < PaneThumbnailSizeMin ? PaneThumbnailSizeMin : size > PaneThumbnailSizeMax ? PaneThumbnailSizeMax : size;
}

struct PaneThumbnailsCell
{
    int frameLeft = 0, frameTop = 0, frameRight = 0, frameBottom = 0;
    bool thick = false;
    int imageX = 0, imageY = 0;
    int boxLeft = 0, boxTop = 0, boxRight = 0, boxBottom = 0;
    int textY = 0;
};

inline PaneThumbnailsCell PaneThumbnailsCellLayout(int itemWidth, int itemHeight, int spacingVert, int size, int imageWidth,
                                                   int imageHeight, int fontHeight, int labelWidth, bool twoLines, bool thick)
{
    PaneThumbnailsCell c;
    c.imageX = (itemWidth - imageWidth) / 2;
    c.imageY = (itemHeight - spacingVert - imageHeight) / 2 + 3;
    c.frameLeft = (itemWidth - (size + 2)) / 2;
    c.frameRight = c.frameLeft + size + 2;
    c.frameTop = 3;
    c.frameBottom = c.frameTop + size + 2;
    c.thick = thick;
    if (thick)
    {
        c.frameLeft--;
        c.frameTop--;
        c.frameRight++;
        c.frameBottom++;
    }
    c.textY = 3 + size + 2 + 4;
    c.boxLeft = (itemWidth - labelWidth) / 2 - 2;
    c.boxTop = c.textY - 2;
    c.boxRight = c.boxLeft + labelWidth + 4;
    c.boxBottom = c.textY + fontHeight + 2 + (twoLines ? fontHeight : 0);
    return c;
}

inline bool PaneThumbnailsHit(int px, int py, int itemWidth, int size, int fontHeight, int labelWidth, bool twoLines, bool upDir)
{
    const int frame = size + 2;
    const int iconLeft = (itemWidth - frame) / 2;
    const bool hitIcon = px >= iconLeft && px < iconLeft + frame && py >= 3 && py < 3 + frame;
    int width = labelWidth + 4;
    if (upDir)
        width = (std::max)(width, size + 4);
    const int left = (itemWidth - width) / 2;
    const int top = 3 + frame;
    int bottom = top + 3 + 2 + fontHeight + 2;
    if (twoLines)
        bottom += fontHeight;
    const bool hitText = px >= left && px < left + width && py >= top && py < bottom;
    return hitIcon || hitText;
}
