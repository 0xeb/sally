// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/Win32TextCodec.h"

#include <climits>
#include <cstddef>
#include <string>

namespace sally::dbviewer
{
enum class LogicalCellValue
{
    Unknown,
    False,
    True,
};

inline LogicalCellValue ClassifyLogicalCellByte(char value) noexcept
{
    if (value == 'T' || value == 't' || value == 'Y' || value == 'y')
        return LogicalCellValue::True;
    if (value == 'F' || value == 'f' || value == 'N' || value == 'n' ||
        value == '0')
        return LogicalCellValue::False;
    return LogicalCellValue::Unknown;
}

inline bool DecodeLegacyDisplayText(const char* text, size_t textLen,
                                    const unsigned char* codeTable,
                                    std::wstring& output) noexcept
{
    if (text == nullptr && textLen != 0)
        return false;
    if (textLen > static_cast<size_t>(INT_MAX))
        return false;

    try
    {
        if (textLen == 0)
        {
            std::wstring staged;
            output.swap(staged);
            return true;
        }

        std::string mapped(text, textLen);
        if (codeTable != nullptr)
        {
            for (char& value : mapped)
                value = static_cast<char>(codeTable[static_cast<unsigned char>(value)]);
        }

        return Win32DecodeTextPermissive(CP_ACP, mapped.data(), mapped.size(), output)
            .Succeeded();
    }
    catch (...)
    {
        return false;
    }
}

inline bool DecodeUtf8DisplayText(const char* text, size_t textLen,
                                  std::wstring& output) noexcept
{
    return Win32DecodeTextPermissive(CP_UTF8, text, textLen, output).Succeeded();
}
}
