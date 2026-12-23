// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A panel's inline rename (quick rename), toolkit-neutral: when a slow second click on the caret's
// name opens the editor, what of the name it selects first, and where the editor and the name's
// label stand (OnLButtonUp, QuickRenameBegin, AdjustQuickRenameRectW, GetIndex). Native's panel
// and the Qt panes decide alike; each has its own edit control.

#include <string>

// What a rename selects first (the editor, the Quick Rename dialog, Pack): a file's name up to its
// last dot, the whole of a folder's or a name without a dot; a name starting with its only dot
// (".cvspass", an extension to Windows) whole, as Explorer does. -1: the whole text.
inline int PaneRenameSelectionEnd(const std::wstring& name, bool isDir)
{
    if (isDir)
        return -1;
    const size_t dot = name.find_last_of(L'.');
    return dot != std::wstring::npos && dot > 0 ? static_cast<int>(dot) : -1;
}

// The first selection with "Select also filename extension in Quick Rename and Pack commands"
// (Configuration.QuickRenameSelectAll, default off): on, the whole text (-1), else the name above
// (files_window_view_edit.cpp: the dialog's and the editor's)
inline int PaneRenameFirstSelectionEnd(const std::wstring& name, bool isDir, bool selectAll)
{
    return selectAll ? -1 : PaneRenameSelectionEnd(name, isDir);
}

// OnLButtonUp: the release arms the editor's timer when the press began a plain click (no drag
// since) on the row that already had the caret of the focused panel, the option is on (Click to
// Quick Rename, not single-click mode), and the release is on the caret row's name label
inline bool PaneQuickRenameArms(bool clickWithoutDrag, bool rowWasCaretOfFocusedPanel, bool clickQuickRename,
                                bool singleClick, bool releaseOnCaretLabel)
{
    return clickWithoutDrag && rowWasCaretOfFocusedPanel && clickQuickRename && !singleClick && releaseOnCaretLabel;
}

// The timer: a double click's time and a little more (a second click opens the row instead)
constexpr int PaneQuickRenameDelay(int doubleClickTime)
{
    return doubleClickTime + 10;
}

// QuickRenameBegin: a row of a panel that renames (a disk; a plugin file system with the service),
// never ".."
inline bool PaneQuickRenameCanBegin(bool panelRenames, int index, int count, bool firstIsUpDir)
{
    return panelRenames && index >= 0 && index < count && !(index == 0 && firstIsUpDir);
}

struct PaneQuickRenameRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

// GetIndex's label width in the Brief and Detailed views (from the icon's left): the icon, the
// name's text with its margins, at most the Name column (Detailed); ".." the column less a pixel
// (Detailed) or the item less 10 (Brief)
inline int PaneLabelWidth(bool detailed, bool upDir, int iconSize, int textWidth, int nameColumnWidth, int itemWidth)
{
    if (upDir)
        return detailed ? nameColumnWidth - 1 : itemWidth - 10;
    int width = iconSize + 2 + 2 + textWidth + 3;
    if (detailed && width > nameColumnWidth)
        width = nameColumnWidth;
    return width;
}

// AdjustQuickRenameRectW: the editor over the label - one pixel left of it, as wide as the text
// with an em of room (at least the label's width + 2), within the files area. Native calls it
// again with the editor's own rectangle on each change of its text (its left one pixel further
// then, the editor not moved: only the width is taken).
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
