// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace pictview
{
    // Stable persisted group codes; the low WORD is the tag (including GPS tag zero).
    inline std::uint32_t ExifHighlightKey(std::wstring_view group, std::uint16_t tag)
    {
        const std::wstring_view groups[] = {L"IFD0", L"Exif", L"GPS", L"Interoperability"};
        for (std::uint32_t index = 0; index < 4; ++index)
            if (group == groups[index])
                return ((index + 1) << 16) | tag;
        return 0;
    }

    inline std::vector<std::uint32_t> ParseExifHighlights(std::wstring_view text, bool legacy)
    {
        std::vector<std::uint32_t> output;
        while (!text.empty())
        {
            const auto comma = text.find(L',');
            const auto token = text.substr(0, comma);
            std::uint32_t value = 0;
            bool valid = !token.empty();
            for (const auto letter : token)
            {
                if (letter < L'0' || letter > L'9' || value > (UINT32_MAX - (letter - L'0')) / 10)
                {
                    valid = false;
                    break;
                }
                value = value * 10 + letter - L'0';
            }
            const auto add = [&](std::uint32_t key)
            {
                if (std::find(output.begin(), output.end(), key) == output.end())
                    output.push_back(key);
            };
            if (valid && legacy && value > 0 && value <= UINT16_MAX)
                for (std::uint32_t group = 1; group <= 4; ++group)
                    add((group << 16) | value);
            if (valid && !legacy && (value >> 16) >= 1 && (value >> 16) <= 4)
                add(value);
            if (comma == std::wstring_view::npos)
                break;
            text.remove_prefix(comma + 1);
        }
        return output;
    }
} // namespace pictview
