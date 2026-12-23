// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainFramePalette.h"

constexpr int MenuBarHorizontalMargin = 8;
constexpr int MenuBarVerticalMargin = 4;

constexpr int MenuBarItemWidth(int textWidth)
{
    return MenuBarHorizontalMargin + textWidth + MenuBarHorizontalMargin;
}

constexpr int MenuBarHeight(int fontHeight)
{
    return MenuBarVerticalMargin + fontHeight + MenuBarVerticalMargin;
}

struct MenuBarPaletteColors
{
    SalRgb Fill;
    SalRgb Text;
    SalRgb HotFill;
    SalRgb HotText;
};

constexpr MenuBarPaletteColors MenuBarDarkPalette = {
    {45, 45, 48},
    {232, 232, 232},
    {62, 62, 64},
    {245, 245, 245},
};
