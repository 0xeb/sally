// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>

namespace winscp {
inline std::uint16_t ReadSftpSmallCardinal(const void* source)
{
    const auto* value = static_cast<const std::uint8_t*>(source);
    return static_cast<std::uint16_t>((std::uint16_t(value[0]) << 8) | value[1]);
}
// The caller checks that four bytes are available. Width is independent of
// sizeof(long), which differs between Windows and POSIX hosts.
inline std::uint32_t ReadSftpCardinal(const void* source)
{
    const auto* value = static_cast<const std::uint8_t*>(source);
    return (std::uint32_t(value[0]) << 24) | (std::uint32_t(value[1]) << 16) |
           (std::uint32_t(value[2]) << 8) | std::uint32_t(value[3]);
}
inline void WriteSftpCardinal(void* destination, std::uint32_t value)
{
    auto* bytes = static_cast<std::uint8_t*>(destination);
    bytes[0] = static_cast<std::uint8_t>(value >> 24);
    bytes[1] = static_cast<std::uint8_t>(value >> 16);
    bytes[2] = static_cast<std::uint8_t>(value >> 8);
    bytes[3] = static_cast<std::uint8_t>(value);
}
}
