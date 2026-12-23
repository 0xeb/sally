// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <type_traits>

template <typename CharT>
inline bool ZipNameIsSlash(CharT c)
{
    return c == CharT('/') || c == CharT('\\');
}

template <typename CharT>
inline bool ZipNameIsIllegalChar(CharT c)
{
    return c == CharT('*') || c == CharT('?') || c == CharT('<') || c == CharT('>') ||
           c == CharT('|') || c == CharT('"') || c == CharT(':');
}

template <typename CharT>
inline bool ZipNameIsControlChar(CharT c)
{
    using UnsignedT = typename std::make_unsigned<CharT>::type;
    return static_cast<UnsignedT>(c) < 32;
}

template <typename CharT>
inline size_t NormalizeZipEntryName(const CharT* sour, const CharT* end, CharT* dest, bool* outWasDirBySlash)
{
    CharT* destStart = dest;
    if (outWasDirBySlash)
        *outWasDirBySlash = false;

    while (sour < end && ZipNameIsSlash(*sour))
        sour++;
    while (sour < end && *sour == CharT(' '))
    {
        *dest++ = CharT('_');
        sour++;
    }
    while (sour < end && *sour != CharT(0))
    {
        if (ZipNameIsSlash(*sour))
        {
            sour++;
            while (sour < end && ZipNameIsSlash(*sour))
                sour++;
            CharT* iter = dest - 1;
            while (iter >= destStart && *iter == CharT(' '))
                *iter-- = CharT('_');
            *dest++ = CharT('\\');
            while (sour < end && *sour == CharT(' '))
            {
                *dest++ = CharT('_');
                sour++;
            }
        }
        else if (ZipNameIsControlChar(*sour) || ZipNameIsIllegalChar(*sour))
        {
            *dest++ = CharT('_');
            sour++;
        }
        else
        {
            *dest++ = *sour++;
        }
    }
    if (dest > destStart && *(dest - 1) == CharT('\\'))
    {
        dest--;
        if (outWasDirBySlash)
            *outWasDirBySlash = true;
    }
    CharT* iter = dest - 1;
    while (iter >= destStart && *iter == CharT(' '))
        *iter-- = CharT('_');

    *dest = CharT(0);
    return static_cast<size_t>(dest - destStart);
}
