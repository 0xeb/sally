// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

inline int PaneRenameSelectionEnd(const std::wstring& name, bool isDir)
{
    if (isDir)
        return -1;
    const size_t dot = name.find_last_of(L'.');
    return dot != std::wstring::npos && dot > 0 ? static_cast<int>(dot) : -1;
}

inline int PaneRenameFirstSelectionEnd(const std::wstring& name, bool isDir, bool selectAll)
{
    return selectAll ? -1 : PaneRenameSelectionEnd(name, isDir);
}

inline bool PaneQuickRenameArms(bool clickWithoutDrag, bool rowWasCaretOfFocusedPanel, bool clickQuickRename,
                                bool singleClick, bool releaseOnCaretLabel)
{
    return clickWithoutDrag && rowWasCaretOfFocusedPanel && clickQuickRename && !singleClick && releaseOnCaretLabel;
}

constexpr int PaneQuickRenameDelay(int doubleClickTime)
{
    return doubleClickTime + 10;
}

inline bool PaneQuickRenameCanBegin(bool panelRenames, int index, int count, bool firstIsUpDir)
{
    return panelRenames && index >= 0 && index < count && !(index == 0 && firstIsUpDir);
}

struct PaneQuickRenameRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

inline int PaneLabelWidth(bool detailed, bool upDir, int iconSize, int textWidth, int nameColumnWidth, int itemWidth)
{
    if (upDir)
        return detailed ? nameColumnWidth - 1 : itemWidth - 10;
    int width = iconSize + 2 + 2 + textWidth + 3;
    if (detailed && width > nameColumnWidth)
        width = nameColumnWidth;
    return width;
}

inline void PaneQuickRenameEditorRect(PaneQuickRenameRect& r, int textWidth, int fontHeight, int minWidth, int filesLeft,
                                      int filesRight)
{
    const int optimalWidth = textWidth + 4 + fontHeight;
    r.left--;
    r.right = r.left + optimalWidth;
    if (r.right - r.left < minWidth)
        r.right = r.left + minWidth;
    if (r.left < filesLeft)
        r.left = filesLeft;
    if (r.right > filesRight)
        r.right = filesRight;
}
