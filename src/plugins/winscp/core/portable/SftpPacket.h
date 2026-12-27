// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace winscp {
class PacketError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};
// The byte encoding used by TSFTPPacket, without VCL or the terminal/UI layer.
class SftpPacket
{
public:
    static constexpr std::size_t MaxLength = 1024000;
    SftpPacket() = default;
    explicit SftpPacket(std::vector<std::uint8_t> bytes);
    const std::vector<std::uint8_t>& Bytes() const noexcept { return bytes_; }
    std::size_t Position() const noexcept { return position_; }
    std::size_t Remaining() const noexcept { return bytes_.size() - position_; }
    void AddByte(std::uint8_t value);
    void AddCardinal(std::uint32_t value);
    void AddInt64(std::uint64_t value);
    void AddString(std::string_view value);
    std::uint8_t GetByte();
    std::uint32_t GetCardinal();
    std::uint64_t GetInt64();
    std::string GetString();
    std::vector<std::uint8_t> Frame() const;
    static SftpPacket FromFrame(const std::vector<std::uint8_t>& frame);
private:
    void Need(std::size_t length) const;
    void Grow(std::size_t length);
    std::vector<std::uint8_t> bytes_;
    std::size_t position_ = 0;
};

// Owned by a session's event-loop thread. An identity remains reserved until its
// response is consumed or the owning connection is closed.
class SftpRequests
{
public:
    explicit SftpRequests(std::uint32_t first = 0) : next_(first) {}
    SftpRequests(const SftpRequests&) = delete;
    SftpRequests& operator=(const SftpRequests&) = delete;
    std::uint32_t Reserve();
    bool Complete(std::uint32_t identity) { return live_.erase(identity) != 0; }
    bool Contains(std::uint32_t identity) const { return live_.count(identity) != 0; }
    std::size_t Outstanding() const noexcept { return live_.size(); }
    void Reset() { live_.clear(); next_ = 0; }
private:
    std::uint32_t next_;
    std::unordered_set<std::uint32_t> live_;
};
}
