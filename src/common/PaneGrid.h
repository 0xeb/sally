// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The grid views of a pane (Icons, Thumbnails, Tiles), toolkit-neutral: the items in rows, left to
// right then down, the cells touching, scrolled vertically by pixels (the first pixel row shown is
// the view's "top"; a row may show in part), and the Icons view's label - the name split into two
// lines and its box, and the Tiles view's three lines beside the icon. Native's CFilesBox and the
// Qt panes compute these alike; each scrolls and
// paints its own way. Positions are relative to the files area's top-left corner (a grid view has
// no header line, so native's FilesRect.top is 0 there: ComputeFilesBoxLayout).

#include "PaneViewport.h"
#include "TileGeometry.h"

#include <cwchar>
#include <string>
#include <vector>

// ---- The grid (CFilesBox: vmIcons, vmThumbnails, vmTiles)

// UpdateInternalData: the rows that fit whole, the items a row holds (at least one) and the rows
struct PaneGridMetrics
{
    int entireRows = 1; // EntireItemsInColumn
    int columns = 1;    // ColumnsCount (= EntireColumnsCount)
    int rows = 0;       // ItemsInColumn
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

// RefreshListBox (vmIcons): the icon and the configured spacings (IconSpacingHorz, IconSpacingVert)
inline void PaneIconsItemSize(int icon32, int spacingHorz, int spacingVert, int& width, int& height)
{
    width = icon32 + spacingHorz;
    height = icon32 + spacingVert;
}

// GetItemRect: an item's cell, its top 'top' pixels up
inline void PaneGridItemOrigin(int index, int top, int columns, int itemWidth, int itemHeight, int& x, int& y)
{
    x = (index % columns) * itemWidth;
    y = (index / columns) * itemHeight - top;
}

// OnVScroll: the new top - a line is a row (the view's height when a row is taller), a page the rows
// that fit whole; clamped to 0 .. rows * itemHeight - filesHeight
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

// SetupScrollBars: the vertical bar in pixels
inline PaneScrollInfo PaneGridVScrollInfo(int top, const PaneGridMetrics& m, int itemHeight, int filesHeight)
{
    return {0, m.rows * itemHeight, filesHeight + 1, top};
}

// EnsureItemVisible (scroll: a partly shown item stays as it is; otherwise the whole item is shown)
// and PredictTopIndex (scroll false): the minimal move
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

// IsItemVisible: any part shown; 'whole' when all of it is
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

// GetVisibleItems: the first item of the first row shown, and the items to the end of the last
// row shown (not clamped to the item count)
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

// CheckAndCorrectBoundaries: a grown view shows the last rows to its bottom
inline int PaneGridCorrectTop(int top, const PaneGridMetrics& m, int itemHeight, int filesHeight)
{
    int next = top;
    if (next > 0 && m.rows * itemHeight - next < filesHeight)
        next = m.rows * itemHeight - filesHeight;
    if (next < 0)
        next = 0;
    return next;
}

// GetIndex: the cell under a point (the files area's coordinates, already inside it or clamped to
// it for 'nearest'), -1 none; past the last column none unless 'nearest' (the row's last); no item
// there: none, or with 'nearest' the last item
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

// ---- The Icons view's label (DrawIconThumbnailItem, SplitTextW)

// SplitTextW: the name in at most two lines of 'maxWidth' - broken at the last space that fits
// (the space dropped), else the first line cut with "..." and the second starting after the next
// space; a second line too long cut with "...". 'ends' are the characters' right edges
// (GetTextExtentExPoint's alpDx: ends[i] the width of the first i + 1 characters).
struct PaneIconsLabel
{
    int line1Length = 0; // the characters of the name on line 1 (before "...")
    bool line1Ellipsis = false;
    int line1Width = 0;
    int line2Start = 0; // the index of line 2's first character
    int line2Length = 0;
    bool line2Ellipsis = false;
    int line2Width = 0;
    int maxWidth = 0; // the wider line
};

inline PaneIconsLabel PaneIconsSplitName(const wchar_t* text, const std::vector<int>& ends, int maxWidth, int ellipsisWidth)
{
    PaneIconsLabel label;
    const int textLength = static_cast<int>(ends.size());
    // alpDx[-1] (native reads before its array when a single character is wider than the box with
    // "..."; such a box never occurs): the width before the first character
    auto end = [&ends](int i) { return i >= 0 ? ends[static_cast<size_t>(i)] : 0; };
    const int total = textLength > 0 ? ends.back() : 0;
    if (total > maxWidth)
    {
        int lastSpaceIndex = -1;
        const int maxW = maxWidth;
        int index = 0;
        while (index < maxW) // native's bound (a character count against a width): kept as it is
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

// The text of a label's line: its characters and "..." when cut
inline std::wstring PaneIconsLabelLine(const wchar_t* text, int start, int length, bool ellipsis)
{
    std::wstring line(text + start, static_cast<size_t>(length > 0 ? length : 0));
    if (ellipsis)
        line += L"...";
    return line;
}

// DrawIconThumbnailItem (vmIcons): the cell's parts, relative to its top-left corner - the icon
// centred at the top; the label box (r) centred under it, 'labelWidth' the label's maxWidth (".."
// 32), the first line's text at 'textY'; an empty second line leaves the box a line short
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

// GetIndex (vmIcons, not 'nearest'): whether a point in an item's cell (relative to the cell) is on
// its icon (native checks a 32 x 32 square at any icon size) or on its label ('labelWidth' the
// label's maxWidth; ".." at least 32)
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

// ---- The Tiles view (DrawTileItem, GetTileTexts, TruncateSringToFitWidthW)

constexpr int PaneTilesLeftMargin = 4; // TILE_LEFT_MARGIN: left of the icon

// RefreshListBox (vmTiles): three and a half icons wide (an icon at least 48), as tall as the icon and
// the configured spacing (TileSpacingVert) or three lines and 4, whichever is more
inline void PaneTilesItemSize(int icon48, int spacingVert, int fontHeight, int& width, int& height)
{
    int w = icon48;
    if (w < 48)
        w = 48;
    w += static_cast<int>(2.5 * static_cast<double>(w));
    width = w;
    height = (std::max)(3 * fontHeight + 4, icon48 + spacingVert);
}

// DrawTileItem: the lines' widest allowed width
inline int PaneTilesMaxTextWidth(int itemWidth, int icon48)
{
    return itemWidth - PaneTilesLeftMargin - icon48 - PaneTilesLeftMargin - 4;
}

// TruncateSringToFitWidthW: a line cut to 'maxWidth' with "..." after the characters that leave room
// for it (the first character and "." when none does); 'widthNeeded' grows to the line's width, or to
// 'maxWidth' when cut. 'ends' as GetTextExtentExPoint's alpDx (ends[i] the width of the first i + 1).
struct PaneTilesLine
{
    int length = 0;        // the characters kept
    bool ellipsis = false; // "..." after them
    bool dot = false;      // the first character and "." (nothing else fits)
};

inline PaneTilesLine PaneTilesFitLine(const std::vector<int>& ends, int maxWidth, int ellipsisWidth, int& widthNeeded)
{
    PaneTilesLine line;
    const int length = static_cast<int>(ends.size());
    line.length = length;
    if (length == 0)
        return line;
    int fit = 0; // GetTextExtentExPoint's lpnFit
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

// The text a line shows
inline std::wstring PaneTilesLineText(const std::wstring& text, const PaneTilesLine& line)
{
    std::wstring shown = text.substr(0, static_cast<size_t>(line.length));
    if (line.ellipsis)
        shown += L"...";
    else if (line.dot)
        shown += L'.';
    return shown;
}

// DrawTileItem's places, relative to the cell's top-left corner: the icon at the left, centred
// vertically; the text box (focusR) right of it, 'widthNeeded' and 5 wide, as tall as its lines and 4,
// centred; the first line's text at (textX, textY), each next a line lower. With the focus frame the
// box's inside ('inside') is one pixel in at the left, top and right (the frame drawn on the box).
// Each line is drawn opaque in its band: from the inside's top (the first) or the band before, a line
// high, the last 2 more (1 with the frame).
struct PaneTilesCell
{
    int iconX = 0, iconY = 0;
    int boxLeft = 0, boxTop = 0, boxRight = 0, boxBottom = 0;       // focusR
    int insideLeft = 0, insideTop = 0, insideRight = 0;              // r, the background kept
    int textX = 0, textY = 0;
    int bandBottom[3] = {0, 0, 0};                                   // each shown line's band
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

// GetIndex (vmTiles, not 'nearest'): whether a point in an item's cell is on its icon (the icon's
// square, centred vertically) or on its text box ('widthNeeded' the lines' as measured, ".." included)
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

// ---- The Thumbnails view (DrawIconThumbnailItem's vmThumbnails, RefreshListBox, the Ctrl+wheel zoom)

constexpr int PaneThumbnailSizeMin = 48;      // THUMBNAIL_SIZE_MIN
constexpr int PaneThumbnailSizeDefault = 94;  // THUMBNAIL_SIZE_DEFAULT
constexpr int PaneThumbnailSizeMax = 1000;    // THUMBNAIL_SIZE_MAX
constexpr int PaneThumbnailSpacingHorz = 19;  // ThumbnailSpacingHorz
constexpr int PaneThumbnailIconSize = 48;     // ICONSIZE_48: an item without a thumbnail shows its large icon

// SetThumbnailSize: a size out of range becomes the default
inline int PaneThumbnailSizeValid(int size)
{
    return size < PaneThumbnailSizeMin || size > PaneThumbnailSizeMax ? PaneThumbnailSizeDefault : size;
}

// RefreshListBox (vmThumbnails): the thumbnail with its frame (size + 2) and the spacings
// (ThumbnailSpacingHorz, IconSpacingVert)
inline void PaneThumbnailsItemSize(int size, int spacingHorz, int spacingVert, int& width, int& height)
{
    width = size + 2 + spacingHorz;
    height = size + 2 + spacingVert;
}

// CFilesBox's WM_USER_MOUSEWHEEL with Ctrl in Thumbnails: 15 pixels a notch (WHEEL_DELTA), the rest of a
// notch kept in 'accumulator' (scaled by 1000 as native's); the new size within 48..1000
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

// DrawIconThumbnailItem (vmThumbnails): the cell's parts relative to its top-left corner. The frame
// (Rectangle: its last row and column inside 'frame*') is the thumbnail's square and 2, centred, 3 down;
// the selected or the caret item's frame is one pixel wider all round and drawn twice ('thick'). The
// image (the thumbnail, or the large icon) is centred in the space above the vertical spacing, 3 down;
// the label box as the Icons view's, under the frame and 4 ('labelWidth' the label's maxWidth, ".." the
// thumbnail's size); the cell is cleared but the frame's inside and the label box
struct PaneThumbnailsCell
{
    int frameLeft = 0, frameTop = 0, frameRight = 0, frameBottom = 0; // exclusive right and bottom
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

// GetIndex (vmThumbnails, not 'nearest'): whether a point in an item's cell is on the thumbnail's frame
// (its square and 2, 3 down) or on its label (".." at least the thumbnail's size)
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
