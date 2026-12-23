// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <string>

inline std::wstring DecorateMenuAction(std::wstring text, const std::wstring& action)
{
    const auto shortcut = text.rfind(L'\t');
    text.insert(shortcut == std::wstring::npos ? text.size() : shortcut, L" (" + action + L")");
    return text;
}

struct MenuItemColumnSpan
{
    bool present = false;
    size_t begin = 0;
    size_t length = 0;
};

struct MenuItemColumns
{
    MenuItemColumnSpan l1;
    MenuItemColumnSpan l2;
    MenuItemColumnSpan r;
};

template <class Char>
MenuItemColumns SplitMenuItemColumns(const Char* text, bool threeColumns)
{
    MenuItemColumns out;
    if (text == nullptr)
        return out;
    size_t begin = 0;
    int column = 0;
    for (size_t i = 0;; i++)
    {
        if (text[i] == Char('\t') || text[i] == Char(0))
        {
            MenuItemColumnSpan& span = column == 0 ? out.l1 : (column == 1 && threeColumns ? out.l2 : out.r);
            span = {true, begin, i - begin};
            if (text[i] == Char(0))
                break;
            begin = i + 1;
            column++;
        }
    }
    return out;
}
