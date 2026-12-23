// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <cstring>
#include <cwchar>
#include <string>

#include "../../common/Win32TextCodec.h"

inline constexpr UINT RAR_LEGACY_CODE_PAGE = CP_ACP;

inline bool DecodeRarLegacyName(const char* bytes, std::wstring& name)
{
    if (bytes == NULL)
    {
        std::wstring empty;
        name.swap(empty);
        return true;
    }
    Win32DecodeTextLenient(RAR_LEGACY_CODE_PAGE, bytes, strlen(bytes), name);
    return true;
}

inline bool CopyRarLegacyNameToWideExact(const char* bytes, wchar_t* target, size_t targetCount)
{
    if (target == NULL || targetCount == 0)
        return false;

    std::wstring decoded;
    if (!DecodeRarLegacyName(bytes, decoded) || decoded.size() >= targetCount)
    {
        target[0] = L'\0';
        return false;
    }

    memcpy(target, decoded.c_str(), (decoded.size() + 1) * sizeof(wchar_t));
    return true;
}

inline bool EncodeRarPasswordExact(const wchar_t* password, std::string& bytes)
{
    if (password == NULL)
    {
        std::string empty;
        bytes.swap(empty);
        return true;
    }
    std::string encoded;
    if (!Win32EncodeText(RAR_LEGACY_CODE_PAGE, password, wcslen(password), encoded).Succeeded())
    {
        bytes.clear();
        return false;
    }
    bytes.swap(encoded);
    return true;
}

inline std::string ProjectRarFileNameToAnsiExactOrPlaceholder(const wchar_t* wideName)
{
    if (wideName == NULL)
        return std::string();

    std::string out;
    if (!Win32EncodeText(RAR_LEGACY_CODE_PAGE, wideName, wcslen(wideName), out))
        return "?";
    return out;
}
