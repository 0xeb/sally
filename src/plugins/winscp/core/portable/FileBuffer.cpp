// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "FileBuffer.h"
#include <algorithm>
#include <istream>
#include <limits>
#include <ostream>
#include <stdexcept>

namespace winscp {
namespace {
std::streamsize StreamLength(std::size_t length)
{
    if (length > static_cast<std::size_t>((std::numeric_limits<std::streamsize>::max)()))
        throw std::length_error("Transfer range exceeds stream capacity");
    return static_cast<std::streamsize>(length);
}
}
void FileBuffer::SetPosition(std::size_t position)
{
    if (position > bytes_.size())
        throw std::out_of_range("Transfer position exceeds buffer");
    position_ = position;
}
void FileBuffer::Insert(std::size_t index, const void* data, std::size_t length)
{
    if (index > bytes_.size())
        throw std::out_of_range("Transfer insertion exceeds buffer");
    if (length > bytes_.max_size() - bytes_.size())
        throw std::length_error("Transfer insertion exceeds capacity");
    if (length == 0)
        return;
    if (data == nullptr)
        throw std::invalid_argument("Transfer insertion has no data");
    const auto* first = static_cast<const std::uint8_t*>(data);
    // The source may be inside bytes_: capture before a resize invalidates it.
    const std::vector<std::uint8_t> value(first, first + length);
    bytes_.insert(bytes_.begin() + index, value.begin(), value.end());
}
void FileBuffer::Delete(std::size_t index, std::size_t length)
{
    if (index > bytes_.size() || length > bytes_.size() - index)
        throw std::out_of_range("Transfer removal exceeds buffer");
    bytes_.erase(bytes_.begin() + index, bytes_.begin() + index + length);
    position_ = (std::min)(position_, bytes_.size());
}
std::size_t FileBuffer::Read(std::istream& stream, std::size_t length, bool forceLength)
{
    const auto requested = StreamLength(length);
    if (length > bytes_.max_size() - position_)
        throw std::length_error("Transfer read exceeds capacity");
    if (length == 0)
        return 0;
    std::vector<std::uint8_t> incoming(length);
    stream.read(reinterpret_cast<char*>(incoming.data()), requested);
    const auto received = static_cast<std::size_t>(stream.gcount());
    if (stream.bad() || (stream.fail() && !stream.eof()) || (forceLength && received != length))
        throw std::runtime_error("Transfer stream read failed");
    bytes_.resize(position_ + received);
    std::copy_n(incoming.begin(), received, bytes_.begin() + position_);
    position_ += received;
    return received;
}
void FileBuffer::Write(std::ostream& stream, std::size_t length)
{
    if (length > bytes_.size() - position_)
        throw std::out_of_range("Transfer write exceeds buffer");
    const auto requested = StreamLength(length);
    if (length == 0)
        return;
    stream.write(reinterpret_cast<const char*>(bytes_.data() + position_), requested);
    if (!stream)
        throw std::runtime_error("Transfer stream write failed");
    position_ += length;
}
}
