// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainFramePalette.h"

#include <string>

constexpr int CommandLineXBorder = 4;
constexpr int CommandLineYBorder = 1;
constexpr int CommandLinePromptSpace = 2;
constexpr int CommandLineChildTop = 4;

struct CommandLineRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

inline int CommandLineNeededHeight(int fontHeight)
{
    return 2 * (CommandLineYBorder + 3) + fontHeight;
}

inline std::wstring CommandLinePromptText(const std::wstring& dir)
{
    return dir + L'>';
}

inline int CommandLinePromptWidth(int textWidth, bool empty)
{
    return empty ? 0 : textWidth + CommandLinePromptSpace;
}

struct CommandLineChildren
{
    CommandLineRect prompt, edit;
};

inline CommandLineChildren ComputeCommandLineChildren(int cx, int promptWidth, int fontHeight, int scrollWidth)
{
    const int half = (cx - 2 * CommandLineXBorder) / 2;
    const int textWidth = promptWidth > half ? half : promptWidth;
    CommandLineChildren children;
    children.prompt = {CommandLineXBorder, CommandLineChildTop, CommandLineXBorder + textWidth,
                       CommandLineChildTop + fontHeight};
    const int editWidth = cx - 2 * CommandLineXBorder - textWidth + 1 - scrollWidth;
    children.edit = {CommandLineXBorder + textWidth, CommandLineChildTop,
                     CommandLineXBorder + textWidth + editWidth, CommandLineChildTop + fontHeight};
    return children;
}

inline CommandLineRect CommandLineClearRect(int cx, int cy, int scrollWidth)
{
    return {CommandLineXBorder - 1, 4 - 1, cx - 2 - scrollWidth, cy - 4 + 1};
}

inline CommandLineRect DarkComboButtonRect(int cx, int cy, int scrollWidth)
{
    const int width = scrollWidth > cy ? scrollWidth : cy;
    const int left = cx - width - 1 > 1 ? cx - width - 1 : 1;
    return {left, 1, cx - 1, cy - 1};
}

struct DarkComboArrowPoints
{
    int x[3], y[3];
};

inline DarkComboArrowPoints DarkComboArrow(const CommandLineRect& button)
{
    const int cx = (button.left + button.right) / 2, cy = (button.top + button.bottom) / 2;
    return {{cx - 3, cx + 4, cx}, {cy - 1, cy - 1, cy + 3}};
}

struct DarkComboArrowRow
{
    int left, right;
};
constexpr DarkComboArrowRow DarkComboArrowRows[] = {{-3, 4}, {-2, 3}, {-2, 2}, {-1, 1}, {0, 0}};

inline CommandLineRect ThemedComboButtonRect(int cx, int cy, int scrollWidth)
{
    return {cx - 2 - scrollWidth, 2, cx - 2, cy - 2};
}

constexpr SalRgb DarkComboLine = {55, 55, 58};
constexpr SalRgb DarkComboButton = {52, 52, 56};
constexpr SalRgb DarkDialogFrame = {62, 62, 66};
constexpr SalRgb DarkInputBackground = {30, 30, 30};
constexpr SalRgb DarkInputText = {245, 245, 245};
constexpr SalRgb DarkCommandLineText = {232, 232, 232};
