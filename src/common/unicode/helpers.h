// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include "../SalWinTypes.h"
#include "../SalText.h"

namespace sally::unicode
{
inline void LowerCaseInPlaceW(wchar_t* text)
{
    if (text != nullptr)
        SalCharLower(text);
}

inline void UpperCaseInPlaceW(wchar_t* text)
{
    if (text != nullptr)
        SalCharUpper(text);
}

inline wchar_t FoldCharW(wchar_t c)
{
    return (wchar_t)(UINT_PTR)SalCharLower((LPWSTR)(UINT_PTR)(WORD)c);
}

inline bool PanelNameNeedsWideName(const wchar_t* wideName, bool ansiConversionLossy)
{
    if (ansiConversionLossy)
        return true;
    if (wideName == nullptr)
        return false;
    for (const wchar_t* wp = wideName; *wp != L'\0'; ++wp)
        if (static_cast<unsigned>(*wp) > 0x7f)
            return true;
    return false;
}
}

inline BOOL MakeValidFileNameComponentW(wchar_t* path)
{
    if (path == NULL)
        return FALSE;

    BOOL changed = FALSE;
    wchar_t* n = path;
    while (*n != 0 && *n <= L' ')
        n++;
    if (n > path)
    {
        memmove(path, n, (wcslen(n) + 1) * sizeof(wchar_t));
        changed = TRUE;
    }

    n = path + wcslen(path);
    while (n > path && (*(n - 1) <= L' ' || *(n - 1) == L'.'))
        n--;
    if (*n != 0)
    {
        *n = 0;
        changed = TRUE;
    }

    return changed;
}

template <typename... Args>
inline std::wstring FormatStrW(const wchar_t* format, Args... args)
{
    int len = _scwprintf(format, args...);
    if (len <= 0)
        return std::wstring();
    std::wstring out(static_cast<size_t>(len) + 1, L'\0');
    if (swprintf_s(out.data(), out.size(), format, args...) != len)
        return std::wstring();
    out.resize(static_cast<size_t>(len));
    return out;
}

template <typename... Args>
inline std::string FormatStrA(const char* format, Args... args)
{
    int len = _scprintf(format, args...);
    if (len <= 0)
        return std::string();
    std::string out(static_cast<size_t>(len) + 1, '\0');
    if (sprintf_s(out.data(), out.size(), format, args...) != len)
        return std::string();
    out.resize(static_cast<size_t>(len));
    return out;
}
