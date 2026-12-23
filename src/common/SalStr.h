// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstring>
#include <cwchar>

inline int SalStrLen(const char* text) { return text == nullptr ? 0 : int(std::strlen(text)); }
inline int SalStrLen(const wchar_t* text) { return text == nullptr ? 0 : int(std::wcslen(text)); }

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
inline char* SalStrCopy(char* dst, const char* src) { return std::strcpy(dst, src); }
inline wchar_t* SalStrCopy(wchar_t* dst, const wchar_t* src) { return std::wcscpy(dst, src); }

inline char* SalStrCat(char* dst, const char* src) { return std::strcat(dst, src); }
inline wchar_t* SalStrCat(wchar_t* dst, const wchar_t* src) { return std::wcscat(dst, src); }
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

template <typename Char>
inline Char* SalStrCopyNImpl(Char* dst, const Char* src, int max)
{
    if (max <= 0)
        return dst;
    Char* out = dst;
    Char* const end = dst + max - 1;
    while (out < end && *src != 0)
        *out++ = *src++;
    *out = 0;
    return dst;
}
inline char* SalStrCopyN(char* dst, const char* src, int max) { return SalStrCopyNImpl(dst, src, max); }
inline wchar_t* SalStrCopyN(wchar_t* dst, const wchar_t* src, int max) { return SalStrCopyNImpl(dst, src, max); }
