// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SftpPacket.h"
#include <array>

namespace winscp {
// PacketLength/ReceivePacket's length-prefixed input, independent of the SSH
// frontend. A length is validated before any body allocation or read.
class SftpFramer
{
public:
    std::vector<SftpPacket> Feed(const void* bytes, std::size_t length);
    void Finish();
    void Reset() noexcept;
    std::size_t BufferedBytes() const noexcept { return payload_.size(); }
private:
    [[noreturn]] void Fail(const char* message);
    std::array<std::uint8_t, 4> prefix_{};
    std::size_t prefixUsed_ = 0;
    std::uint32_t expected_ = 0;
    std::vector<std::uint8_t> payload_;
    bool failed_ = false;
};
}
