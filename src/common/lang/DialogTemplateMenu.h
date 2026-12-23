// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace sally::lang
{
inline bool DetachDialogMenu(const void* data, std::size_t size, std::vector<std::uint8_t>& out, std::uint16_t& menu)
{
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    const auto word = [&](std::size_t at) {
        return at + 2 <= size ? static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8) : std::uint16_t{0};
    };
    constexpr std::size_t MenuAt = 26;
    if (bytes == nullptr || size < MenuAt + 8 || word(0) != 1 || word(2) != 0xFFFF || word(MenuAt) != 0xFFFF)
        return false;
    const auto text = [&](std::size_t& at) {
        while (at + 2 <= size && word(at) != 0)
            at += 2;
        at += 2;
    };
    std::size_t end = MenuAt + 4;
    if (word(end) == 0xFFFF)
        end += 4;
    else
        text(end);
    text(end);
    if ((bytes[12] & 0x40) != 0)
    {
        end += 6;
        text(end);
    }
    const std::size_t controls = (end + 3) & ~std::size_t{3};
    if (end > size || (controls > size && word(16) != 0))
        return false;
    std::vector<std::uint8_t> result(bytes, bytes + MenuAt);
    result.insert(result.end(), 2, 0);
    result.insert(result.end(), bytes + MenuAt + 4, bytes + end);
    while (result.size() % 4 != 0)
        result.push_back(0);
    if (controls < size)
        result.insert(result.end(), bytes + controls, bytes + size);
    menu = word(MenuAt + 2);
    out = std::move(result);
    return true;
}
}
