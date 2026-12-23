// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainFramePalette.h"

constexpr int MenuPopupBorder = 1;
constexpr int MenuPopupFrame = 3;

constexpr int MenuPopupStandardBitmap = 17;

constexpr int MenuPopupRowHeight(int fontHeight)
{
    return 3 + fontHeight + 3 < 2 + MenuPopupStandardBitmap ? 2 + MenuPopupStandardBitmap : 3 + fontHeight + 3;
}

constexpr int MenuPopupSeparatorHeight = 2 + 2 + 2;
constexpr int MenuPopupTextX = 2;

constexpr int MenuPopupArrowSize(int rowHeight)
{
    return rowHeight - 3 - 3;
}

constexpr int MenuPopupColumnsWidth(bool label, int labelWidth, bool shortcut, int shortcutWidth, int rowHeight)
{
    return (label ? MenuPopupTextX + labelWidth : 0) + (shortcut ? (label ? rowHeight : 0) + shortcutWidth : 0);
}

constexpr int MenuPopupColumnKeyNameMargin = 5;
constexpr int MenuPopupThreeColumnsWidth(bool key, int widestKey, bool name, int nameWidth, bool right, int rightWidth,
                                         int rowHeight)
{
    return (key ? MenuPopupTextX + widestKey : 0) + (name ? (key ? MenuPopupColumnKeyNameMargin : 0) + nameWidth : 0) +
           (right ? (key || name ? rowHeight : 0) + rightWidth : 0);
}

constexpr int MenuPopupNameColumnX(int widestKey, bool key)
{
    return MenuPopupTextX + widestKey + (key ? MenuPopupColumnKeyNameMargin : 0);
}

constexpr int MenuPopupClientWidth(int widestColumns, bool anySeparator, int rowHeight)
{
    const int text = widestColumns + rowHeight + 1 + rowHeight;
    const int separator = anySeparator ? rowHeight + 1 + rowHeight + rowHeight : 0;
    return text > separator ? text : separator;
}

constexpr int MenuPopupShortcutX(int clientWidth, int shortcutWidth, int rowHeight)
{
    return clientWidth - rowHeight - shortcutWidth;
}

constexpr int MenuPopupLabelX(int rowHeight)
{
    return rowHeight + 1 + MenuPopupTextX;
}

constexpr int MenuPopupSeparatorY(int rowTop, int rowHeight)
{
    return rowTop + rowHeight / 2 - 1;
}

constexpr int MenuPopupIconOffset(int rowHeight, int iconSize)
{
    return (rowHeight - 2 - iconSize) / 2;
}

struct MenuPopupPalette
{
    SalRgb Border;
    SalRgb NormalBk;
    SalRgb SelectedBk;
    SalRgb NormalText;
    SalRgb SelectedText;
    SalRgb Hilight;
    SalRgb GrayText;
};

constexpr MenuPopupPalette MenuPopupDarkPalette = {
    {80, 80, 80},
    {45, 45, 48},
    {62, 62, 64},
    {232, 232, 232},
    {245, 245, 245},
    {95, 95, 95},
    {130, 130, 130},
};

constexpr MenuPopupPalette MenuPopupLightPalette(SalRgb shadow, SalRgb face, SalRgb highlight, SalRgb buttonText,
                                                 SalRgb highlightText, SalRgb hilight)
{
    return {shadow, face, highlight, buttonText, highlightText, hilight, shadow};
}
