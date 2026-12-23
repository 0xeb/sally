// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A name as a file or folder may have it on Windows: the check and the repair, for Sally and for its plugins

#include "SalWinTypes.h" // <windows.h> on Windows

#include <cwchar>
#include <string>

namespace sally::names
{
// Wide form of the reserved-name test. Device names are pure ASCII, so this compares
// against ASCII literals directly rather than narrowing a name that may not survive it.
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

// Validates the native-wide name directly: no trailing space or dot, no control characters
// or shell metacharacters, and no reserved device name.
inline BOOL IsValidFileNameComponent(const wchar_t* fileNameComponent)
{
    if (fileNameComponent == nullptr)
        return FALSE;

    const wchar_t* start = fileNameComponent;
    const size_t len = wcslen(fileNameComponent);
    // test white-spaces and '.' at end of name (file-system would trim them)
    if (len > 0 && (start[len - 1] <= L' ' || start[len - 1] == L'.'))
        return FALSE;

    BOOL testSimple = TRUE;
    BOOL simple = TRUE; // TRUE = risk of "lpt1", "prn" and other critical names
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
            simple = FALSE; // "prn.txt" and "prn  .txt" are reserved names
            testSimple = FALSE;
            if (*p == L'.' && p > start && IsDeviceNameComponent(start, p))
                return FALSE;
        }
        if (*p <= L' ')
        {
            wasSpace = TRUE;
            if (*p != L' ')
                return FALSE; // disallowed white-space
        }
        else
        {
            if (testSimple && wasSpace)
            {
                simple = FALSE; // "prn bla.txt" is not a reserved name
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
            return FALSE; // disallowed character
        }
    }
    if (simple && allAscii && IsDeviceNameComponent(start, start + len))
        return FALSE; // simple name + device
    return TRUE;
}

// Returns the valid native-wide form without an ACP mirror or path-sized ceiling.
inline std::wstring MakeValidFileNameComponent(const wchar_t* fileNameComponent)
{
    std::wstring result = fileNameComponent != nullptr ? fileNameComponent : L"";

    // trim white-spaces and '.' at end of name (file-system would do it anyway, at least it's clear immediately)
    size_t end = result.length();
    while (end > 0 && (result[end - 1] <= L' ' || result[end - 1] == L'.'))
        end--;
    if (end < result.length())
        result.resize(end);
    if (result.empty()) // empty string or sequence of '.' and white-spaces -> replace with name "_"
        result = L"_";

    BOOL testSimple = TRUE;
    BOOL simple = TRUE; // TRUE = risk of "lpt1", "prn" and other critical names, better add '_'
    BOOL wasSpace = FALSE;

    for (size_t i = 0; i < result.length(); i++)
    {
        if (testSimple && result[i] > L' ' &&
            (result[i] < L'a' || result[i] > L'z') &&
            (result[i] < L'A' || result[i] > L'Z') &&
            (result[i] < L'0' || result[i] > L'9'))
        {
            simple = FALSE; // "prn.txt" and "prn  .txt" are reserved names
            testSimple = FALSE;
            if (result[i] == L'.' && i > 0 && IsDeviceNameComponent(result.c_str(), result.c_str() + i))
            {
                // insert '_' right before this dot, same as the narrow version
                result.insert(result.begin() + i, L'_');
                i++; // the dot moved one position to the right - continue from it
                if (i >= result.length())
                    break;
            }
        }
        if (result[i] <= L' ')
        {
            wasSpace = TRUE;
            result[i] = L' '; // replace all white-spaces with ' '
        }
        else
        {
            if (testSimple && wasSpace)
            {
                simple = FALSE; // "prn bla.txt" is not a reserved name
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
    if (simple && IsDeviceNameComponent(result.c_str(), result.c_str() + result.length())) // for simple names add '_'
        result += L'_';

    return result;
}
} // namespace sally::names
