// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "SftpPacket.h"
#include "SftpWire.h"
#include <algorithm>
#include <limits>
#include <utility>

namespace winscp {
namespace {
void PutCardinal(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    std::uint8_t encoded[4];
    WriteSftpCardinal(encoded, value);
    bytes.insert(bytes.end(), encoded, encoded + 4);
}
}
SftpPacket::SftpPacket(std::vector<std::uint8_t> bytes) : bytes_(std::move(bytes))
{
    if (bytes_.size() > MaxLength)
        throw PacketError("SFTP packet exceeds maximum length");
}
void SftpPacket::Need(std::size_t length) const
{
    if (length > Remaining())
        throw PacketError("SFTP field exceeds remaining packet bytes");
}
void SftpPacket::Grow(std::size_t length)
{
    if (length > MaxLength - bytes_.size())
        throw PacketError("SFTP packet exceeds maximum length");
    if (bytes_.capacity() < bytes_.size() + length)
        bytes_.reserve((std::min)(MaxLength, (std::max)(bytes_.size() + length, bytes_.capacity() * 2)));
}
void SftpPacket::AddByte(std::uint8_t value)
{
    Grow(1);
    bytes_.push_back(value);
}
void SftpPacket::AddCardinal(std::uint32_t value)
{
    Grow(4);
    PutCardinal(bytes_, value);
}
void SftpPacket::AddInt64(std::uint64_t value)
{
    Grow(8);
    PutCardinal(bytes_, static_cast<std::uint32_t>(value >> 32));
    PutCardinal(bytes_, static_cast<std::uint32_t>(value));
}
void SftpPacket::AddString(std::string_view value)
{
    if (value.size() > MaxLength - 4)
        throw PacketError("SFTP string exceeds maximum length");
    // A caller may pass a view into this packet. Capture before Grow reallocates.
    const std::string captured(value);
    Grow(4 + captured.size());
    PutCardinal(bytes_, static_cast<std::uint32_t>(captured.size()));
    bytes_.insert(bytes_.end(), captured.begin(), captured.end());
}
std::uint8_t SftpPacket::GetByte()
{
    Need(1);
    return bytes_[position_++];
}
std::uint32_t SftpPacket::GetCardinal()
{
    Need(4);
    const auto value = ReadSftpCardinal(bytes_.data() + position_);
    position_ += 4;
    return value;
}
std::uint64_t SftpPacket::GetInt64()
{
    Need(8);
    const auto value = (std::uint64_t(ReadSftpCardinal(bytes_.data() + position_)) << 32) |
                      ReadSftpCardinal(bytes_.data() + position_ + 4);
    position_ += 8;
    return value;
}
std::string SftpPacket::GetString()
{
    Need(4);
    const auto length = ReadSftpCardinal(bytes_.data() + position_);
    if (length > Remaining() - 4)
        throw PacketError("SFTP string exceeds remaining packet bytes");
    const std::string value(reinterpret_cast<const char*>(bytes_.data() + position_ + 4), length);
    position_ += 4 + length;
    return value;
}
std::vector<std::uint8_t> SftpPacket::Frame() const
{
    if (bytes_.empty())
        throw PacketError("SFTP packet has no message type");
    std::vector<std::uint8_t> frame;
    frame.reserve(4 + bytes_.size());
    PutCardinal(frame, static_cast<std::uint32_t>(bytes_.size()));
    frame.insert(frame.end(), bytes_.begin(), bytes_.end());
    return frame;
}
SftpPacket SftpPacket::FromFrame(const std::vector<std::uint8_t>& frame)
{
    if (frame.size() < 5)
        throw PacketError("SFTP frame is truncated");
    const auto length = ReadSftpCardinal(frame.data());
    if (length > MaxLength || length != frame.size() - 4)
        throw PacketError("SFTP frame length is invalid");
    return SftpPacket(std::vector<std::uint8_t>(frame.begin() + 4, frame.end()));
}
std::uint32_t SftpRequests::Reserve()
{
    if (std::uint64_t(live_.size()) >= (std::uint64_t(1) << 32))
        throw PacketError("SFTP request identity space is exhausted");
    auto identity = next_;
    while (Contains(identity))
        ++identity;
    live_.insert(identity);
    next_ = identity + 1;
    return identity;
}
}
