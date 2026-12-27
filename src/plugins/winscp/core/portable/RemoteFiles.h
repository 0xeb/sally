// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SftpPacket.h"
#include <optional>
#include <utility>

namespace winscp {
// Values are the SFTP file types used by the inherited engine.
enum class RemoteFileType : std::uint8_t
{
    Regular = 1, Directory = 2, Symlink = 3, Special = 4, Unknown = 5,
    Socket = 6, CharacterDevice = 7, BlockDevice = 8, Fifo = 9
};
struct RemoteToken
{
    std::string name;
    std::optional<std::uint32_t> id;
};
struct RemoteTime
{
    std::int64_t seconds = 0;
    std::uint32_t nanoseconds = 0;
};
struct RemoteAttributes
{
    RemoteFileType type = RemoteFileType::Unknown;
    std::optional<std::uint64_t> size;
    RemoteToken owner, group;
    std::optional<std::uint32_t> permissions;
    std::optional<RemoteTime> accessed, created, modified;
    std::optional<std::string> acl;
    std::optional<std::uint32_t> bits;
    std::vector<std::pair<std::string, std::string>> extensions;
};
// Port of TSFTPPacket::GetFile's attribute parsing. Filesystem names, local
// timezone formatting and legacy long-listing decoration belong to their adapters.
RemoteAttributes ReadSftpAttributes(SftpPacket& packet, unsigned version, bool signedLegacyTimes = false);
void WriteSftpAttributes(SftpPacket&, const RemoteAttributes&, unsigned version, bool signedLegacyTimes = false);
}
