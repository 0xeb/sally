// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/Win32TextCodec.h"

#include <cstdint>
#include <cstring>
#include <string>

namespace sally::legacy_search
{

inline Win32TextConversionResult EncodePatternAcpExact(
    const std::wstring& pattern, std::string& bytes) noexcept
{
    return Win32EncodeText(SalGetACP(), pattern.data(), pattern.size(), bytes);
}

inline bool EncodePatternAcpLossy(const std::wstring& pattern,
                                  std::string& bytes) noexcept
{
    return static_cast<bool>(
        Win32EncodeTextLossy(SalGetACP(), pattern.data(), pattern.size(), bytes));
}

inline Win32TextConversionResult EncodePatternUtf8(
    const std::wstring& pattern, std::string& bytes) noexcept
{
    return Win32EncodeText(CP_UTF8, pattern.data(), pattern.size(), bytes);
}

inline bool DecodeAcp(const char* bytes, size_t length,
                      std::wstring& text) noexcept
{
    return static_cast<bool>(
        Win32DecodeTextPermissive(SalGetACP(), bytes, length, text));
}

inline std::wstring DecodeEngineAcp(const char* text) noexcept
{
    std::wstring decoded;
    if (text != nullptr)
        DecodeAcp(text, std::strlen(text), decoded);
    return decoded;
}

inline wchar_t DecodeDisplayCellAcp(std::uint8_t byte) noexcept
{
    const char source = static_cast<char>(byte);
    std::wstring decoded;
    if (!DecodeAcp(&source, 1, decoded) || decoded.size() != 1)
        return L'\xFFFD';
    return decoded[0];
}

}
