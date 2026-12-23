// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>

constexpr int FileListSpaceWidth = 10;

inline int FileListItemHeight(int fontHeight, int iconSize)
{
    const int height = fontHeight + 4;
    return height < iconSize + 1 ? iconSize + 1 : height;
}

inline int FileListTextY(int top, int bottom, int fontHeight)
{
    return (top + bottom - fontHeight) / 2;
}

inline int FileListIconCellWidth(int iconSize)
{
    return 1 + iconSize + 1;
}

inline int FileListIconTop(int top, int rowHeight, int iconSize)
{
    return top + (rowHeight - iconSize) / 2;
}

inline int FileListNameTextX(int x, int iconSize)
{
    return x + FileListIconCellWidth(iconSize) + 2;
}

inline int FileListNameBoxRight(int x, int iconSize, int textWidth)
{
    return x + FileListIconCellWidth(iconSize) + 2 + textWidth + 3;
}

inline int FileListNameTextRoom(int nameColumnWidth, int iconSize)
{
    return nameColumnWidth - FileListIconCellWidth(iconSize) - 2 - FileListSpaceWidth;
}

inline int FileListCellTextX(int left, int right, int textWidth, bool leftAligned)
{
    if (leftAligned)
        return left + FileListSpaceWidth / 2;
    int delta = right - left - FileListSpaceWidth / 2 - textWidth;
    if (delta < FileListSpaceWidth / 2)
        delta = FileListSpaceWidth / 2;
    return left + delta;
}

inline int FileListEllipsisFit(int length, const std::function<int(int)>& widthBefore, int room, int ellipsisWidth)
{
    int fit = 0;
    while (fit < length && widthBefore(fit + 1) <= room)
        fit++;
    while (fit > 0 && widthBefore(fit) + ellipsisWidth > room)
        fit--;
    return fit;
}
