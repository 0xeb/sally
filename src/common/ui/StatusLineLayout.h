// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../PathModel.h"
#include "PathTextRuns.h"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

struct StatusLineRect
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

constexpr int StatusLineZoomWidth = 9;
constexpr int StatusLineZoomHeight = 8;
constexpr int StatusLineFilterWidth = 9;
constexpr int StatusLineFilterHeight = 8;
constexpr int StatusLineDriveIconSize = 16;

inline int StatusLineNeededHeight(int fontHeight, bool topBorder, bool bottomBorder)
{
    int height = 2 + fontHeight + 2;
    if (topBorder)
    {
        height += 2 + 2;
        const int needed = 3 + StatusLineDriveIconSize + 3;
        if (height < needed)
            height = needed;
    }
    if (bottomBorder)
        height++;
    return height;
}

struct StatusLineContentCopy
{
    int destinationX;
    int sourceX;
    int width;
    int height;
};

inline StatusLineContentCopy ComputeStatusLineContentCopy(int width, int height, bool bottomBorder, int toolBarWidth)
{
    const int delta = bottomBorder ? 1 : 0;
    return {delta + toolBarWidth, toolBarWidth, width - toolBarWidth - 2 * delta, height - delta};
}

struct DirectoryLineCaption
{
    StatusLineRect frame;
    StatusLineRect fill;
};

inline DirectoryLineCaption ComputeDirectoryLineCaption(StatusLineRect area)
{
    DirectoryLineCaption c;
    c.frame = {area.left, area.top + 2, area.right, area.bottom - 2};
    c.fill = {c.frame.left + 1, c.frame.top + 1, c.frame.right - 1, c.frame.bottom - 1};
    return c;
}

struct StatusLineItemsInput
{
    StatusLineRect area;
    bool directoryLine = false;
    bool captionShown = false;
    int fontHeight = 0;

    bool zoom = false;
    int zoomWidth = StatusLineZoomWidth;
    bool size = false;
    int sizeWidth = 0;
    bool history = false;
    int historyWidth = 0;
    bool hidden = false;
    int filterWidth = StatusLineFilterWidth;
    bool throbber = false;
    int throbberWidth = 0;
    bool security = false;
    int lockWidth = 0;

    bool textAssigned = false;
    int textLength = 0;
    std::function<int(int)> textWidthBefore;
    int ellipsisWidth = 0;
    int hotTrackItems = 0;
    int rootChars = 0;
    int rootPixels = 0;
};

struct StatusLineItemsLayout
{
    StatusLineRect items;
    StatusLineRect text, zoom, size, history, hidden, throbber, security;
    int textY = 0;
    int visibleChars = 0;
    bool truncateEnd = true;
    int ellipsedChars = -1;
    int ellipsedWidth = -1;
    bool wholeTextVisible = false;
};

inline StatusLineItemsLayout ComputeStatusLineItems(const StatusLineItemsInput& in)
{
    StatusLineItemsLayout out;
    StatusLineRect r = in.area;
    StatusLineRect tmp = {r.left + 2, r.top + 3, r.right - 2, r.bottom - 3};
    out.items = tmp;
    out.security = {tmp.left, tmp.top, tmp.left, tmp.bottom};
    out.text = {tmp.left, tmp.top, tmp.left, tmp.bottom};
    out.hidden = {tmp.left, tmp.top, tmp.left, tmp.bottom};
    out.throbber = {tmp.left, tmp.top, tmp.left, tmp.bottom};
    out.size = {tmp.right, tmp.top, tmp.right, tmp.bottom};
    out.history = {tmp.right, tmp.top, tmp.right, tmp.bottom};
    out.zoom = {tmp.right, tmp.top, tmp.right, tmp.bottom};
    auto width = [&tmp]() { return tmp.right - tmp.left; };

    const int myYOffset = in.directoryLine && !in.captionShown ? 1 : 0;
    out.textY = (tmp.top + tmp.bottom - in.fontHeight + myYOffset) / 2;
    if (!in.textAssigned)
        return out;

    auto measure = [&]() -> bool {
        if (!in.directoryLine)
            return true;
        if (in.zoom)
        {
            if (width() < in.zoomWidth + 4)
                return false;
            out.zoom.left = tmp.right - in.zoomWidth - 6;
            out.zoom.right = tmp.right;
            tmp.right -= 6 + in.zoomWidth;
        }
        if (in.size)
        {
            if (width() < in.sizeWidth)
                return false;
            out.size.left = tmp.right - in.sizeWidth;
            out.size.right = tmp.right;
            tmp.right -= 2 + in.sizeWidth;
        }
        if (in.history)
        {
            if (width() < in.historyWidth)
                return false;
            out.history.left = tmp.right - in.historyWidth - 2;
            out.history.right = tmp.right + 2;
            tmp.right -= 2 + in.historyWidth;
        }
        if (in.hidden)
        {
            if (width() < in.filterWidth)
                return false;
            out.hidden.left = tmp.right - in.filterWidth - 2;
            out.hidden.right = tmp.right + 2;
            tmp.right -= 2 + in.filterWidth;
        }
        if (in.throbber)
        {
            if (width() < in.throbberWidth)
                return false;
            out.throbber.left = tmp.right - in.throbberWidth - 2;
            out.throbber.right = tmp.right + 2;
            tmp.right -= 2 + in.throbberWidth;
        }
        if (in.security)
        {
            if (width() < in.lockWidth + 5)
                return false;
            out.security.left = tmp.left;
            out.security.right = tmp.left + 2 + in.lockWidth + 3;
            tmp.left += 2 + in.lockWidth + 3;
        }
        return true;
    };
    if (!measure())
        return out;

    if (tmp.right > tmp.left + in.ellipsisWidth)
    {
        const int textLength = in.textLength;
        auto before = [&in](int chars) { return in.textWidthBefore(chars); };
        out.visibleChars = textLength;
        const int textWidth = tmp.right - tmp.left;
        if (textWidth < before(textLength))
        {
            if (in.directoryLine && in.hotTrackItems > 1 && in.rootPixels + in.ellipsisWidth <= textWidth)
            {
                out.ellipsedChars = 0;
                out.ellipsedWidth = 0;
                int len = before(textLength);
                int iter = in.rootChars;
                while (len > textWidth - in.ellipsisWidth && iter < textLength)
                {
                    const int charWidth = before(iter + 1) - before(iter);
                    len -= charWidth;
                    iter++;
                    out.ellipsedChars++;
                    out.ellipsedWidth += charWidth;
                }
                out.visibleChars = textLength - iter;
                out.truncateEnd = false;
            }
            else
            {
                while (out.visibleChars > 0 && before(out.visibleChars) + in.ellipsisWidth > textWidth)
                    out.visibleChars--;
            }
        }
        else
        {
            out.wholeTextVisible = true;
        }

        int realWidth = before(textLength);
        if (realWidth != 0 && out.ellipsedWidth != -1)
            realWidth = realWidth - out.ellipsedWidth + in.ellipsisWidth;
        out.text.left = tmp.left;
        out.text.right = out.text.left + realWidth;
        if (out.text.right > tmp.right)
        {
            out.text.right = tmp.right;
        }
        else
        {
            int leftMax = out.text.right;
            if (in.hidden)
            {
                out.hidden.left = out.text.right + 2;
                out.hidden.right = out.hidden.left + in.filterWidth + 2;
                leftMax = out.hidden.right;
            }
            if (in.throbber)
            {
                out.throbber.left = in.hidden ? out.hidden.right : out.text.right + 2;
                out.throbber.right = out.throbber.left + in.throbberWidth + 2;
                leftMax = out.throbber.right;
            }
            if (in.history)
            {
                const int mid = (leftMax + out.size.left) / 2;
                out.history.left = mid - in.historyWidth - 2;
                out.history.right = mid + in.historyWidth + 2;
            }
        }
    }
    return out;
}

inline std::vector<int> DirectoryLineDiskHotTrackItems(const std::wstring& text, int pathLen, int rootChars,
                                                       PathFlavor flavor = PathFlavor::Windows)
{
    const wchar_t separator = flavor == PathFlavor::Posix ? L'/' : L'\\';
    std::vector<int> items;
    int chars = rootChars;
    bool exit;
    do
    {
        items.push_back(chars);
        if (chars < pathLen && text[chars] == separator)
            chars++;
        exit = true;
        while (chars < pathLen)
        {
            exit = false;
            if (text[chars] == separator)
                break;
            chars++;
        }
    } while (!exit);
    return items;
}

struct StatusLineHotTrackItem
{
    int pixelsOffset = 0;
    int pixels = 0;
};

inline int StatusLineHotTrackItemAt(const std::vector<StatusLineHotTrackItem>& items, int x, int ellipsedWidth,
                                    int ellipsisWidth)
{
    for (size_t i = 0; i < items.size(); i++)
    {
        if (i == 1 && ellipsedWidth != -1)
            x += ellipsedWidth - ellipsisWidth;
        if (x >= items[i].pixelsOffset && x < items[i].pixelsOffset + items[i].pixels)
            return static_cast<int>(i);
    }
    return -1;
}

using StatusLineTextPiece = PathTextPiece;

struct StatusLineHotItem
{
    int offset = 0;
    int chars = 0;
    int pixelsOffset = 0;
};

inline std::vector<StatusLineTextPiece> StatusLineTextPieces(const StatusLineItemsLayout& l, int textLen, int rootChars,
                                                             const StatusLineHotItem* hotItem,
                                                             const std::function<int(int chars)>& widthBefore,
                                                             int ellipsisWidth)
{
    std::vector<StatusLineTextPiece> pieces;
    bool hot = false;
    auto text = [&](int x, int start, int count) {
        if (count <= 0)
            return;
        StatusLineTextPiece p;
        p.x = x;
        p.from = start;
        p.count = count;
        p.hot = hot;
        pieces.push_back(p);
    };
    auto dots = [&](int x) {
        StatusLineTextPiece p;
        p.ellipsis = true;
        p.x = x;
        p.hot = hot;
        pieces.push_back(p);
    };
    const bool truncateEnd = l.truncateEnd;
    const int visibleChars = l.visibleChars;
    int firstClipChar = 2 * textLen;
    int lastClipChar = 2 * textLen;
    if (hotItem != nullptr)
    {
        firstClipChar = hotItem->offset;
        lastClipChar = hotItem->offset + hotItem->chars;
    }
    if (firstClipChar != 0)
    {
        if (truncateEnd)
        {
            text(0, 0, (std::min)(visibleChars, firstClipChar));
            if (visibleChars < (std::min)(textLen, firstClipChar))
                dots(widthBefore(visibleChars));
        }
        else
        {
            text(0, 0, rootChars);
            dots(widthBefore(rootChars));
            text(widthBefore(rootChars) + ellipsisWidth, textLen - visibleChars, visibleChars);
        }
    }
    if (hotItem != nullptr && truncateEnd && lastClipChar <= visibleChars)
    {
        text(widthBefore(lastClipChar), lastClipChar, visibleChars - lastClipChar);
        if (visibleChars < textLen)
            dots(widthBefore(visibleChars));
    }
    if (hotItem != nullptr && !truncateEnd && lastClipChar <= textLen)
    {
        int firstChar = hotItem->chars;
        if (lastClipChar <= rootChars)
        {
            dots(widthBefore(rootChars));
            firstChar += l.ellipsedChars;
        }
        else if (firstChar < rootChars + l.ellipsedChars)
            firstChar = rootChars + l.ellipsedChars;
        text(widthBefore(firstChar) - l.ellipsedWidth + ellipsisWidth, firstChar, textLen - firstChar);
    }
    if (hotItem != nullptr)
    {
        hot = true;
        if (truncateEnd)
        {
            int showChars = hotItem->chars;
            if (hotItem->offset + showChars > visibleChars)
            {
                showChars = visibleChars - hotItem->offset;
                dots(widthBefore(visibleChars));
            }
            if (showChars > 0)
                text(hotItem->pixelsOffset, hotItem->offset, showChars);
        }
        else
        {
            const int showChars = hotItem->chars;
            text(0, 0, rootChars);
            if (showChars > rootChars)
            {
                dots(widthBefore(rootChars));
                if (showChars - rootChars - l.ellipsedChars > 0)
                    text(widthBefore(rootChars) + ellipsisWidth, rootChars + l.ellipsedChars,
                         showChars - rootChars - l.ellipsedChars);
            }
        }
    }
    return pieces;
}

inline void StatusLineSymbolOrigin(StatusLineRect cell, int symbolWidth, int symbolHeight, int& x, int& y)
{
    x = (cell.left + cell.right) / 2 - symbolWidth / 2;
    y = (cell.top + cell.bottom) / 2 - symbolHeight / 2;
}
