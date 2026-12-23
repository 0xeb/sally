// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/Win32TextCodec.h"

#include <climits>
#include <cstddef>
#include <cwchar>
#include <string>
#include <windows.h>

namespace sally::pack
{

constexpr std::size_t kLegacyDosCommandLineLimit = 128;

inline bool DecodeOemListingText(const char* bytes, std::size_t length, std::wstring& wide)
{
    if (bytes == nullptr)
    {
        if (length != 0)
            return false;
        wide.clear();
        return true;
    }
    Win32DecodeTextLenient(CP_OEMCP, bytes, length, wide);
    return true;
}

inline const wchar_t* NextMaskFromEnd(wchar_t*& maskList)
{
    if (maskList == nullptr)
        return nullptr;

    wchar_t* const begin = maskList;
    const std::size_t length = std::wcslen(begin);
    if (length == 0)
    {
        maskList = nullptr;
        return nullptr;
    }

    std::ptrdiff_t ptr = static_cast<std::ptrdiff_t>(length) - 1;
    std::ptrdiff_t end = ptr;
    while (true)
    {
        while (ptr >= 0 && begin[ptr] == L';')
            --ptr;
        if (((end - ptr) & 1) == 1)
            begin[end--] = L'\0';

        if (end >= 0 && begin[end] <= L' ')
        {
            do
            {
                --end;
            } while (end >= 0 && begin[end] <= L' ');
            begin[end + 1] = L'\0';
            ptr = end;
        }
        else
        {
            break;
        }
    }

    if (end < 0)
    {
        maskList = nullptr;
        return nullptr;
    }

    while (ptr >= 0)
    {
        if (begin[ptr] == L';')
        {
            std::ptrdiff_t preceding = ptr - 1;
            while (preceding >= 0 && begin[preceding] == L';')
                --preceding;
            if (((ptr - preceding) & 1) == 1)
                break;
            ptr = preceding;
        }
        else
        {
            --ptr;
        }
    }

    wchar_t* result;
    if (ptr < 0)
    {
        maskList = nullptr;
        result = begin;
    }
    else
    {
        begin[ptr] = L'\0';
        result = begin + ptr + 1;
    }

    while (*result != L'\0' && *result <= L' ')
        ++result;
    for (wchar_t* text = result; *text != L'\0'; ++text)
    {
        if (*text == L';' && *(text + 1) == L';')
            std::wmemmove(text, text + 1, std::wcslen(text + 1) + 1);
    }
    return result;
}

inline bool ShouldRejectLegacyCommandLine(bool supportsLongNames, std::size_t commandLineLength, bool usesListFile)
{
    return !supportsLongNames &&
           !usesListFile &&
           commandLineLength >= kLegacyDosCommandLineLimit;
}

enum class EListFileEncoding
{
    Oem,
    Ansi,
    Utf8,
    Utf16,
};

template <typename CharT>
inline EListFileEncoding ListFileEncodingFromCommandLineImpl(const CharT* commandLine,
                                                             EListFileEncoding fallback)
{
    if (commandLine == nullptr)
        return fallback;

    for (const CharT* p = commandLine; *p != 0; ++p)
    {
        const bool atSwitchStart = (p == commandLine) || *(p - 1) == ' ' || *(p - 1) == '\t' ||
                                   *(p - 1) == '"';
        if (!atSwitchStart || (*p != '-' && *p != '/'))
            continue;
        if (*(p + 1) == 0 || *(p + 2) == 0 ||
            !(*(p + 1) == 's' && *(p + 2) == 'c'))
            continue;

        const CharT charset = *(p + 3);
        if (charset == 0)
            continue;

        bool appliesToListFiles = false;
        for (const CharT* o = p + 4; *o != 0 && *o != ' ' && *o != '\t' && *o != '"'; ++o)
        {
            if (*o == 'l')
            {
                appliesToListFiles = true;
                break;
            }
        }
        if (!appliesToListFiles)
            continue;

        switch (charset)
        {
        case 'f':
            return EListFileEncoding::Utf8;
        case 'u':
            return EListFileEncoding::Utf16;
        case 'a':
            return EListFileEncoding::Ansi;
        case 'o':
            return EListFileEncoding::Oem;
        default:
            break;
        }
    }
    return fallback;
}

inline EListFileEncoding ListFileEncodingFromCommandLine(const char* commandLine,
                                                         EListFileEncoding fallback)
{
    return ListFileEncodingFromCommandLineImpl(commandLine, fallback);
}

inline EListFileEncoding ListFileEncodingFromCommandLine(const wchar_t* commandLine,
                                                         EListFileEncoding fallback)
{
    return ListFileEncodingFromCommandLineImpl(commandLine, fallback);
}

inline EListFileEncoding ListFileEncodingFromCommandLine(std::nullptr_t,
                                                         EListFileEncoding fallback)
{
    return fallback;
}

inline bool ListFileEncodingIsUnicode(EListFileEncoding encoding)
{
    return encoding == EListFileEncoding::Utf8 || encoding == EListFileEncoding::Utf16;
}

inline std::string ListFileBom(EListFileEncoding encoding)
{
    if (encoding == EListFileEncoding::Utf16)
        return std::string("\xFF\xFE", 2);
    if (encoding == EListFileEncoding::Utf8)
        return std::string("\xEF\xBB\xBF", 3);
    return std::string();
}

inline std::string EncodeListFileEntry(EListFileEncoding encoding, const std::wstring& nameW)
{
    if (encoding == EListFileEncoding::Utf16)
    {
        const std::wstring line = nameW + L"\r\n";
        return std::string(reinterpret_cast<const char*>(line.c_str()), line.length() * sizeof(wchar_t));
    }

    std::string utf8;
    if (!Win32EncodeText(CP_UTF8, nameW, utf8))
        return {};
    utf8 += "\r\n";
    return utf8;
}

inline bool TryEncodeListFileEntry(EListFileEncoding encoding, const std::wstring& nameW,
                                   std::string& bytes)
{
    std::string encoded;
    if (encoding == EListFileEncoding::Utf16)
    {
        encoded = EncodeListFileEntry(encoding, nameW);
        bytes.swap(encoded);
        return true;
    }

    const UINT codePage = encoding == EListFileEncoding::Utf8
                              ? CP_UTF8
                              : (encoding == EListFileEncoding::Ansi ? SalGetACP() : SalGetOEMCP());
    if (!Win32EncodeTextExact(codePage, nameW, encoded))
        return false;

    encoded += "\r\n";
    bytes.swap(encoded);
    return true;
}

}
