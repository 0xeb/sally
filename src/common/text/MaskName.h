// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cwchar>
#include <limits>
#include <stdexcept>
#include <string>

inline wchar_t* MaskNameInto(wchar_t* buffer, int bufSize, const wchar_t* name, const wchar_t* mask)
{
    if (buffer == nullptr || bufSize <= 0 || name == nullptr)
        return nullptr;
    if (mask == nullptr)
    {
        int i = 0;
        for (; i < bufSize - 1 && name[i] != 0; i++)
            buffer[i] = name[i];
        buffer[i] = 0;
        return buffer;
    }

    int ignPoints = 0;
    const wchar_t* n = name;
    while (*n != 0)
        if (*n++ == '.')
            ignPoints++;
    const wchar_t* s = mask;
    while (*s != 0)
        if (*s++ == '.')
        {
            ignPoints--;
            break;
        }
    if (ignPoints < 0)
        ignPoints = 0;

    n = name;
    wchar_t* d = buffer;
    wchar_t* endBuf = buffer + bufSize - 1;
    s = mask;
    while (*s != 0 && d < endBuf)
    {
        switch (*s)
        {
        case '*':
        {
            while (*n != 0)
            {
                if (*n == '.')
                {
                    if (ignPoints > 0)
                        ignPoints--;
                    else
                        break;
                }
                *d++ = *n++;
                if (d >= endBuf)
                    break;
            }
            break;
        }

        case '?':
        {
            if (*n != 0)
            {
                if (*n == '.')
                {
                    if (ignPoints > 0)
                    {
                        ignPoints--;
                        *d++ = *n++;
                    }
                }
                else
                    *d++ = *n++;
            }
            break;
        }

        case '.':
        {
            *d++ = '.';
            while (*n != 0)
            {
                if (*n == '.')
                {
                    if (ignPoints > 0)
                        ignPoints--;
                    else
                        break;
                }
                n++;
            }
            if (*n == '.')
                n++;
            break;
        }

        default:
        {
            *d++ = *s;
            if (*n != 0)
            {
                if (*n != '.')
                    n++;
                else
                {
                    if (ignPoints > 0)
                    {
                        ignPoints--;
                        n++;
                    }
                }
            }
            break;
        }
        }
        s++;
    }
    while (--d >= buffer && *d == '.')
        ;
    *++d = 0;
    return buffer;
}

inline std::wstring MaskNameOwned(const wchar_t* name, const wchar_t* mask)
{
    if (name == nullptr)
        return {};
    if (mask == nullptr)
        return name;
    const size_t nameLength = wcslen(name);
    const size_t maskLength = wcslen(mask);
    const size_t maxCapacity = static_cast<size_t>((std::numeric_limits<int>::max)());
    if (nameLength >= maxCapacity || maskLength >= maxCapacity - nameLength)
        throw std::length_error("masked name exceeds the supported string size");
    std::wstring result(nameLength + maskLength + 1, L'\0');
    MaskNameInto(result.data(), static_cast<int>(result.size()), name, mask);
    result.resize(wcslen(result.c_str()));
    return result;
}
