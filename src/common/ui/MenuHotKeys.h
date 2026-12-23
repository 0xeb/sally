// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

struct MenuHotKeyRow
{
    std::wstring text;
    bool textRow = true;
    bool noHotKey = false;
};

template <class IsLetter, class Upper, class Decomposes>
void AssignMenuHotKeys(std::vector<MenuHotKeyRow>& rows, IsLetter isLetter, Upper upper, Decomposes decomposes)
{
    bool taken[256];
    for (unsigned c = 0; c < 256; c++)
        taken[c] = !isLetter(static_cast<wchar_t>(c));
    std::vector<bool> without(rows.size(), false);
    for (size_t i = 0; i < rows.size(); i++)
    {
        const std::wstring& t = rows[i].text;
        if (!rows[i].textRow || t.empty())
            continue;
        bool has = false;
        for (size_t p = 0; p + 1 < t.size(); p++)
            if (t[p] == L'&' && t[p + 1] != L'&')
            {
                if (static_cast<unsigned>(t[p + 1]) < 256)
                    taken[static_cast<unsigned char>(upper(t[p + 1]))] = true;
                has = true;
                break;
            }
        without[i] = !has;
    }
    for (size_t i = 0; i < rows.size(); i++)
    {
        if (!without[i] || rows[i].noHotKey)
            continue;
        bool done = false;
        for (int pass = 0; !done && pass < 2; pass++)
        {
            const std::wstring& t = rows[i].text;
            for (size_t p = 0; p < t.size(); p++)
            {
                const wchar_t c = t[p];
                if (static_cast<unsigned>(c) >= 256 || (pass == 0 && decomposes(c)))
                    continue;
                const unsigned char u = static_cast<unsigned char>(upper(c));
                if (!taken[u])
                {
                    rows[i].text.insert(p, 1, L'&');
                    taken[u] = true;
                    done = true;
                    break;
                }
            }
        }
    }
}
