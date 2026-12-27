// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <vector>

namespace winscp {
// Standard C++ storage for the transfer engine's TFileBuffer operations.
// Streams are borrowed. The cursor advances only by successfully transferred bytes.
class FileBuffer
{
public:
    const std::vector<std::uint8_t>& Bytes() const noexcept { return bytes_; }
    std::size_t Position() const noexcept { return position_; }
    void SetPosition(std::size_t position);
    void Insert(std::size_t index, const void* data, std::size_t length);
    void Delete(std::size_t index, std::size_t length);
    std::size_t Read(std::istream& stream, std::size_t length, bool forceLength);
    void Write(std::ostream& stream, std::size_t length);
private:
    std::vector<std::uint8_t> bytes_;
    std::size_t position_ = 0;
};
}
