// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DialogLayout.h"

#include <algorithm>

constexpr int TreePropLeftMargin = 4;
constexpr int TreePropTopMargin = 4;
constexpr int TreePropCaptionHeight = 16;
constexpr int TreePropButtonWidth = 50;
constexpr int TreePropButtonHeight = 14;
constexpr int TreePropButtonGap = 4;
constexpr int TreePropTreeIndent = 9;

struct TreePropMetrics
{
    int marginX = 0, marginY = 0;
    int buttonWidth = 0, buttonHeight = 0;
    int captionHeight = 0;
    int buttonGap = 0;
    int indent = 0;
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

inline int TreePropTreeWidth(int widestTextRect, const TreePropMetrics& m, int scrollWidth)
{
    return widestTextRect + 2 * m.indent + m.indent / 2 + scrollWidth;
}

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
