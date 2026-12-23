// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The tree variant of the property dialog (CTreePropDialog, CTreePropHolderDlg: Options >
// Configuration), toolkit-neutral: the pages chosen in a tree on the left, the chosen page's name in
// a shaded caption above it, a line, OK, Cancel and Help, a size grip. Its numbers: the template's
// dialog units (_TPD_*), the tree's width from its widest title, the window's width fixed by its
// pages and its height the user's, never below the tallest page (common/sheets.cpp).

#include "DialogLayout.h"

#include <algorithm>

// common/sheets.cpp's _TPD_* (dialog units)
constexpr int TreePropLeftMargin = 4;  // the tree and the caption from the left edge
constexpr int TreePropTopMargin = 4;   // and from the top
constexpr int TreePropCaptionHeight = 16;
constexpr int TreePropButtonWidth = 50;
constexpr int TreePropButtonHeight = 14;
constexpr int TreePropButtonGap = 4;
constexpr int TreePropTreeIndent = 9; // TreeView_SetIndent's request, themed (comctl32 keeps at least 19 px)

// The holder's sizes in pixels (WM_INITDIALOG's MapDialogRect calls: note that two of them map a
// vertical size with the horizontal unit, as native does)
struct TreePropMetrics
{
    int marginX = 0, marginY = 0;
    int buttonWidth = 0, buttonHeight = 0;
    int captionHeight = 0; // MapDialogRect's left: the horizontal unit
    int buttonGap = 0;     // MapDialogRect's top: the vertical unit
    int indent = 0;        // the indent asked of the tree (SalMulDiv(9, baseUnitX, 4))
};

inline TreePropMetrics TreePropMetricsFor(DialogBaseUnits base)
{
    TreePropMetrics m;
    m.buttonWidth = DialogMulDiv(TreePropButtonWidth, base.x, 4);
    m.buttonHeight = DialogMulDiv(TreePropButtonHeight, base.y, 8);
    m.marginX = DialogMulDiv(TreePropLeftMargin, base.x, 4);
    m.marginY = DialogMulDiv(TreePropTopMargin, base.y, 8);
    m.captionHeight = DialogMulDiv(TreePropCaptionHeight, base.x, 4);
    m.buttonGap = DialogMulDiv(TreePropButtonGap, base.y, 8);
    m.indent = DialogMulDiv(TreePropTreeIndent, base.x, 4);
    return m;
}

// BuildAndMeasureTree's width: the widest title's text rectangle (TreeView_GetItemRect with text
// only: the text's width and 4), two indents and a half, and a vertical scroll bar's width
inline int TreePropTreeWidth(int widestTextRect, const TreePropMetrics& m, int scrollWidth)
{
    return widestTextRect + 2 * m.indent + m.indent / 2 + scrollWidth;
}

// The client's size: as wide as the tree and the widest page with three margins (WM_GETMINMAXINFO
// fixes the width), at least as tall as the tallest page with the caption, the line and the
// buttons; 'height' (Configuration.ConfigurationHeight, the window's) is kept between that and the
// work area's height. Frame sizes are the window's own around the client.
struct TreePropSize
{
    int clientWidth = 0, clientHeight = 0;
    int minClientHeight = 0;
};

inline TreePropSize TreePropSizeFor(const TreePropMetrics& m, int treeWidth, int pageWidth, int pageHeight,
                                    int windowHeight, int frameHeight, int workAreaHeight)
{
    TreePropSize s;
    s.clientWidth = treeWidth + pageWidth + 3 * m.marginX;
    s.minClientHeight = m.marginY + m.captionHeight + m.marginY + pageHeight + m.marginY + 1 + m.marginY + m.buttonHeight +
                        m.marginY;
    int height = windowHeight;
    if (height > workAreaHeight)
        height = workAreaHeight;
    height = (std::max)(height, s.minClientHeight + frameHeight);
    s.clientHeight = height - frameHeight;
    return s;
}

// LayoutControls: where each part goes in a client of this size
struct TreePropLayout
{
    DialogPixelRect tree, caption, page, separator, ok, cancel, help, grip;
};

inline TreePropLayout TreePropLayoutFor(const TreePropMetrics& m, int treeWidth, int clientWidth, int clientHeight,
                                        int gripWidth, int gripHeight)
{
    TreePropLayout l;
    const int sepY = clientHeight - m.marginY - m.buttonHeight - m.marginY - 1;
    l.tree = {m.marginX, m.marginY, treeWidth, sepY - 2 * m.marginY};
    const int right = m.marginX + treeWidth + m.marginX;
    l.caption = {right, m.marginY, clientWidth - m.marginX - right, m.captionHeight};
    const int pageY = m.marginY + m.captionHeight + m.marginY;
    l.page = {right, pageY, clientWidth - m.marginX - right, sepY - m.marginY - pageY};
    l.separator = {m.marginX, sepY, clientWidth - 2 * m.marginX, 1};
    const int buttonsX = clientWidth - (3 * m.buttonWidth + 2 * m.buttonGap) - gripWidth / 2;
    const int buttonsY = sepY + 1 + m.marginY;
    l.ok = {buttonsX, buttonsY, m.buttonWidth, m.buttonHeight};
    l.cancel = {buttonsX + m.buttonWidth + m.buttonGap, buttonsY, m.buttonWidth, m.buttonHeight};
    l.help = {buttonsX + 2 * m.buttonWidth + 2 * m.buttonGap, buttonsY, m.buttonWidth, m.buttonHeight};
    l.grip = {clientWidth - gripWidth, clientHeight - gripHeight, gripWidth, gripHeight};
    return l;
}

// CTreePropHolderDlg::OnCtrlTab: Ctrl+Tab the next page, Ctrl+Shift+Tab the previous, round
inline int TreePropCtrlTab(int current, int count, bool shift)
{
    if (count <= 0)
        return current;
    int page = current + (shift ? -1 : 1);
    if (page < 0)
        page = count - 1;
    if (page >= count)
        page = 0;
    return page;
}
