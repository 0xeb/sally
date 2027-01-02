// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <cwchar>
#include <string>

namespace sally::names
{
inline BOOL IsDeviceNameComponent(const wchar_t* s, const wchar_t* end)
{
    while (end > s && *(end - 1) <= L' ')
        end--;
    static const wchar_t* dev1_arr[] = {L"CON", L"PRN", L"AUX", L"NUL", nullptr};
    if (end - s == 3)
    {
        const wchar_t** dev1 = dev1_arr;
        while (*dev1 != nullptr)
            if (_wcsnicmp(s, *dev1++, 3) == 0)
                return TRUE;
    }
    static const wchar_t* dev2_arr[] = {L"COM", L"LPT", nullptr};
    if (end - s == 4 && *(end - 1) >= L'1' && *(end - 1) <= L'9')
    {
        const wchar_t** dev2 = dev2_arr;
        while (*dev2 != nullptr)
            if (_wcsnicmp(s, *dev2++, 3) == 0)
                return TRUE;
    }
    return FALSE;
}

inline BOOL IsValidFileNameComponent(const wchar_t* fileNameComponent)
{
    if (fileNameComponent == nullptr)
        return FALSE;

    const wchar_t* start = fileNameComponent;
    const size_t len = wcslen(fileNameComponent);
    if (len > 0 && (start[len - 1] <= L' ' || start[len - 1] == L'.'))
        return FALSE;

    BOOL testSimple = TRUE;
    BOOL simple = TRUE;
    BOOL wasSpace = FALSE;
    BOOL allAscii = TRUE;

    for (const wchar_t* p = start; *p != 0; p++)
    {
        if (*p > 0x7f)
            allAscii = FALSE;

        if (testSimple && *p > L' ' &&
            (*p < L'a' || *p > L'z') &&
            (*p < L'A' || *p > L'Z') &&
            (*p < L'0' || *p > L'9'))
        {
            simple = FALSE;
            testSimple = FALSE;
            if (*p == L'.' && p > start && IsDeviceNameComponent(start, p))
                return FALSE;
        }
        if (*p <= L' ')
        {
            wasSpace = TRUE;
            if (*p != L' ')
                return FALSE;
        }
        else
        {
            if (testSimple && wasSpace)
            {
                simple = FALSE;
                testSimple = FALSE;
            }
        }
        switch (*p)
        {
        case L'*':
        case L'?':
        case L'\\':
        case L'/':
        case L'<':
        case L'>':
        case L'|':
        case L'"':
        case L':':
            return FALSE;
        }
    }
    if (simple && allAscii && IsDeviceNameComponent(start, start + len))
        return FALSE;
    return TRUE;
}

inline std::wstring MakeValidFileNameComponent(const wchar_t* fileNameComponent)
{
    std::wstring result = fileNameComponent != nullptr ? fileNameComponent : L"";

    size_t end = result.length();
    while (end > 0 && (result[end - 1] <= L' ' || result[end - 1] == L'.'))
        end--;
    if (end < result.length())
        result.resize(end);
    if (result.empty())
        result = L"_";

    BOOL testSimple = TRUE;
    BOOL simple = TRUE;
    BOOL wasSpace = FALSE;

    for (size_t i = 0; i < result.length(); i++)
    {
        if (testSimple && result[i] > L' ' &&
            (result[i] < L'a' || result[i] > L'z') &&
            (result[i] < L'A' || result[i] > L'Z') &&
            (result[i] < L'0' || result[i] > L'9'))
        {
            simple = FALSE;
            testSimple = FALSE;
            if (result[i] == L'.' && i > 0 && IsDeviceNameComponent(result.c_str(), result.c_str() + i))
            {
                result.insert(result.begin() + i, L'_');
                i++;
                if (i >= result.length())
                    break;
            }
        }
        if (result[i] <= L' ')
        {
            wasSpace = TRUE;
            result[i] = L' ';
        }
        else
        {
            if (testSimple && wasSpace)
            {
                simple = FALSE;
                testSimple = FALSE;
            }
        }
        switch (result[i])
        {
        case L'*':
        case L'?':
        case L'\\':
        case L'/':
        case L'<':
        case L'>':
        case L'|':
        case L'"':
        case L':':
            result[i] = L'_';
            break;
        }
    }
    if (simple && IsDeviceNameComponent(result.c_str(), result.c_str() + result.length()))
        result += L'_';

    return result;
}
}
