// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <string>
#include <vector>

namespace sally::streams
{
inline bool SameName(const std::wstring& a, const wchar_t* b)
{
    const auto fold = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a' - L'A')) : c; };
    size_t i = 0;
    for (; i < a.size() && b[i] != 0; i++)
        if (fold(a[i]) != fold(b[i]))
            return false;
    return i == a.size() && b[i] == 0;
}

inline bool IsFileContents(const std::wstring& name) { return SameName(name, L"::$DATA"); }

inline std::wstring WithoutType(const std::wstring& path)
{
    const size_t at = path.rfind(L':');
    return at != std::wstring::npos && SameName(path.substr(at), L":$DATA") ? path.substr(0, at) : path;
}

inline std::wstring ShownName(const std::wstring& name)
{
    const std::wstring shown = WithoutType(name);
    return !shown.empty() && shown.front() == L':' ? shown.substr(1) : shown;
}

inline std::wstring WorthKeeping(const std::vector<std::wstring>& names)
{
    std::wstring list;
    for (const std::wstring& name : names)
    {
        const std::wstring shown = ShownName(name);
        if (SameName(shown, L"Zone.Identifier") || SameName(shown, L"encryptable"))
            continue;
        if (!list.empty())
            list += L", ";
        for (const wchar_t c : shown)
        {
            if (c >= L' ')
            {
                list += c;
                continue;
            }
            const wchar_t* const digits = L"0123456789ABCDEF";
            list += L"\\x";
            list += digits[(c >> 4) & 0xF];
            list += digits[c & 0xF];
        }
    }
    return list;
}

inline bool ListErrorMatters(const std::wstring& path, DWORD error, bool isNetwork)
{
    const wchar_t redirected[] = L"\\\\tsclient\\";
    const size_t length = sizeof(redirected) / sizeof(*redirected) - 1;
    if (error == ERROR_INVALID_FUNCTION && SameName(path.substr(0, length), redirected))
        return false;
    return error != NO_ERROR && !(isNetwork && (error == ERROR_INVALID_PARAMETER || error == ERROR_NO_MORE_ITEMS));
}
}
