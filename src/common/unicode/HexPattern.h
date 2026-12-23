// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Sally::Unicode
{
bool ParseHexPattern(std::wstring_view text, std::vector<std::uint8_t>& bytes);

bool FormatHexPattern(const std::uint8_t* bytes, std::size_t size,
                      std::wstring& text) noexcept;

void NormalizeHexPatternInput(std::wstring& text, int& selectionStart, int& selectionEnd);
}
