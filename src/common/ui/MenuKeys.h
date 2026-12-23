// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A popup menu's letters, toolkit-neutral: which row a typed letter picks
// (CMenuPopup::FindNextItemIndex(key), formerly its own loop; MatchMenuItemKeyW). Native Sally
// and the Qt frontend use the same rules; each passes its own upper-casing ('upper').

#include <vector>

enum class MenuKeyMatch
{
    None,      // does not answer to this key
    Prefix,    // '&' marks exactly this key - the strong match
    FirstChar, // no '&' marker anywhere, and the text begins with this key
};

// An item marked with '&' answers to that character only; an unmarked one to its first.
template <class Upper>
MenuKeyMatch MatchMenuKey(const wchar_t* text, wchar_t key, Upper upper)
{
    if (text == nullptr || *text == 0 || key == 0)
        return MenuKeyMatch::None;
    key = upper(key);
    for (const wchar_t* p = text; *p != 0; p++)
    {
        if (*p != L'&')
            continue;
        if (*(p + 1) == L'&') // a literal ampersand, not a marker
        {
            p++;
            continue;
        }
        if (*(p + 1) == 0)
            break; // a trailing '&' marks nothing
        return upper(*(p + 1)) == key ? MenuKeyMatch::Prefix : MenuKeyMatch::None;
    }
    return upper(*text) == key ? MenuKeyMatch::FirstChar : MenuKeyMatch::None;
}

// The row 'key' picks: after 'selected' (-1: none), round the end; the marked rows before the
// first letters. 'texts' holds each row's text, nullptr for a row that cannot answer (not a
// string, greyed, not shown). -1 when no row answers.
template <class Upper>
int FindMenuRowByKey(const std::vector<const wchar_t*>& texts, int selected, wchar_t key, Upper upper)
{
    const int count = static_cast<int>(texts.size());
    int first = selected == -1 ? 0 : selected + 1;
    if (first > count - 1)
        first = 0;
    int prefixFirst = -1, charFirst = -1; // the first occurrences
    int prefix = -1, character = -1;      // the last before 'first', or the first from it
    for (int i = 0; i < count; i++)
    {
        const MenuKeyMatch match = MatchMenuKey(texts[static_cast<size_t>(i)], key, upper);
        if (match == MenuKeyMatch::Prefix)
        {
            if (prefixFirst == -1)
                prefixFirst = i;
            if (prefix < first)
                prefix = i;
        }
        else if (match == MenuKeyMatch::FirstChar)
        {
            if (charFirst == -1)
                charFirst = i;
            if (character < first)
                character = i;
        }
    }
    if (prefixFirst != -1)
        return prefix >= first ? prefix : prefixFirst;
    if (charFirst != -1)
        return character >= first ? character : charFirst;
    return -1;
}
