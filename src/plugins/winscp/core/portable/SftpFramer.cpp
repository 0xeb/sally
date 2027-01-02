// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SftpFramer.h"
#include "SftpWire.h"
#include <algorithm>
#include <utility>

namespace winscp {
void SftpFramer::Reset() noexcept
{
    prefixUsed_ = 0;
    expected_ = 0;
    payload_.clear();
    failed_ = false;
}
void SftpFramer::Fail(const char* message)
{
    Reset();
    failed_ = true;
    throw PacketError(message);
}
std::vector<SftpPacket> SftpFramer::Feed(const void* bytes, std::size_t length)
{
    if (failed_)
        throw PacketError("SFTP decoder requires a new connection after a framing error");
    if (length != 0 && bytes == nullptr)
        throw std::invalid_argument("SFTP input has no bytes");
    const auto* input = static_cast<const std::uint8_t*>(bytes);
    std::vector<SftpPacket> packets;
    while (length != 0)
    {
        if (prefixUsed_ != prefix_.size())
        {
            const auto count = (std::min)(length, prefix_.size() - prefixUsed_);
            std::copy_n(input, count, prefix_.begin() + prefixUsed_);
            prefixUsed_ += count;
            input += count;
            length -= count;
            if (prefixUsed_ != prefix_.size())
                break;
            expected_ = ReadSftpCardinal(prefix_.data());
            if (expected_ == 0 || expected_ > SftpPacket::MaxLength)
                Fail("SFTP packet length is invalid");
            payload_.reserve(expected_);
        }
        const auto count = (std::min)(length, std::size_t(expected_) - payload_.size());
        payload_.insert(payload_.end(), input, input + count);
        input += count;
        length -= count;
        if (payload_.size() == expected_)
        {
            packets.emplace_back(std::move(payload_));
            payload_.clear();
            prefixUsed_ = 0;
            expected_ = 0;
        }
    }
    return packets;
}
void SftpFramer::Finish()
{
    if (failed_)
        throw PacketError("SFTP decoder failed");
    if (prefixUsed_ != 0)
        Fail("SFTP connection ended inside a packet");
}
}
