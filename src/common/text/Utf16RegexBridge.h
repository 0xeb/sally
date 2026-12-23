// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sally::text
{

std::size_t DecodeUtf16ToUtf8(const std::uint8_t* data, std::size_t size, bool bigEndian,
                              std::string& outUtf8, std::vector<std::int64_t>& outOffsets);

}
