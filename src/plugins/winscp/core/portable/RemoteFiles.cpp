// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "RemoteFiles.h"
#include <limits>

namespace winscp {
namespace {
constexpr std::uint32_t Size = 1, UidGid = 2, Permissions = 4, AccessTime = 8,
    CreateTime = 0x10, ModifyTime = 0x20, Acl = 0x40, OwnerGroup = 0x80,
    Subseconds = 0x100, Bits = 0x200, Extended = 0x80000000;
RemoteTime ReadTime(SftpPacket& packet, bool subseconds)
{
    const auto value = packet.GetInt64();
    RemoteTime time;
    time.seconds = value <= std::uint64_t((std::numeric_limits<std::int64_t>::max)())
                       ? static_cast<std::int64_t>(value) : -static_cast<std::int64_t>(~value) - 1;
    if (subseconds)
    {
        time.nanoseconds = packet.GetCardinal();
        if (time.nanoseconds >= 1000000000)
            throw PacketError("SFTP timestamp has invalid nanoseconds");
    }
    return time;
}
RemoteTime LegacyTime(std::uint32_t value, bool signedTimes)
{
    return {signedTimes && value >= 0x80000000u ? std::int64_t(value) - 0x100000000LL : std::int64_t(value), 0};
}
RemoteFileType ModeType(std::uint32_t permissions)
{
    switch (permissions & 0170000)
    {
    case 0100000: return RemoteFileType::Regular;
    case 0040000: return RemoteFileType::Directory;
    case 0120000: return RemoteFileType::Symlink;
    case 0140000: return RemoteFileType::Socket;
    case 0020000: return RemoteFileType::CharacterDevice;
    case 0060000: return RemoteFileType::BlockDevice;
    case 0010000: return RemoteFileType::Fifo;
    default: return RemoteFileType::Unknown;
    }
}
}
RemoteAttributes ReadSftpAttributes(SftpPacket& packet, unsigned version, bool signedLegacyTimes)
{
    if (version > 6)
        throw PacketError("Unsupported SFTP attribute version");
    RemoteAttributes result;
    const auto flags = packet.GetCardinal();
    const auto knownFlags = version < 4 ? 0x8000000fu : 0x800003ffu;
    if ((flags & ~knownFlags) != 0)
        throw PacketError("Unsupported SFTP attribute flags");
    if (version >= 4)
    {
        const auto type = packet.GetByte();
        if (type > 9)
            throw PacketError("Unknown SFTP file type");
        result.type = type == 0 ? RemoteFileType::Unknown : static_cast<RemoteFileType>(type);
    }
    if (flags & Size)
        result.size = packet.GetInt64();
    // Some v4 servers set UIDGID but do not include the pair (inherited compatibility).
    if ((flags & UidGid) && version < 4)
    {
        result.owner.id = packet.GetCardinal();
        result.group.id = packet.GetCardinal();
    }
    if (flags & OwnerGroup)
    {
        result.owner.name = packet.GetString();
        result.group.name = packet.GetString();
    }
    if (flags & Permissions)
    {
        result.permissions = packet.GetCardinal();
        if (version < 4)
            result.type = ModeType(*result.permissions);
    }
    if (version < 4)
    {
        if (flags & AccessTime)
        {
            result.accessed = LegacyTime(packet.GetCardinal(), signedLegacyTimes);
            result.modified = LegacyTime(packet.GetCardinal(), signedLegacyTimes);
        }
    }
    else
    {
        const bool subseconds = (flags & Subseconds) != 0;
        if (flags & AccessTime) result.accessed = ReadTime(packet, subseconds);
        if (flags & CreateTime) result.created = ReadTime(packet, subseconds);
        if (flags & ModifyTime) result.modified = ReadTime(packet, subseconds);
    }
    if (flags & Acl) result.acl = packet.GetString();
    if (flags & Bits) result.bits = packet.GetCardinal();
    if (flags & Extended)
    {
        const auto count = packet.GetCardinal();
        if (count > packet.Remaining() / 8)
            throw PacketError("SFTP attribute extension count exceeds packet");
        for (std::uint32_t i = 0; i < count; ++i)
        {
            auto name = packet.GetString();
            auto value = packet.GetString();
            result.extensions.emplace_back(std::move(name), std::move(value));
        }
    }
    return result;
}
void WriteSftpAttributes(SftpPacket& packet, const RemoteAttributes& value, unsigned version, bool signedLegacyTimes)
{
    if (version > 5) throw std::invalid_argument("Unsupported SFTP attribute output version");
    const bool modern = version >= 4;
    const bool owner = value.owner.id.has_value() || !value.owner.name.empty();
    const bool group = value.group.id.has_value() || !value.group.name.empty();
    if (owner != group) throw std::invalid_argument("SFTP ownership needs both owner and group");
    if (!modern && (owner && (!value.owner.id || !value.group.id)))
        throw std::invalid_argument("Legacy SFTP ownership needs numeric IDs");
    if (!modern && (value.accessed.has_value() != value.modified.has_value() || value.created || value.acl || value.bits))
        throw std::invalid_argument("These metadata fields are unavailable in legacy SFTP");
    bool subseconds = false;
    for (const auto& time : {value.accessed, value.created, value.modified}) if (time) {
        if (time->nanoseconds >= 1000000000) throw std::invalid_argument("Invalid SFTP timestamp nanoseconds");
        if (!modern && (time->nanoseconds || time->seconds < (signedLegacyTimes ? -2147483648LL : 0LL) ||
            time->seconds > (signedLegacyTimes ? 2147483647LL : 4294967295LL)))
            throw std::invalid_argument("Timestamp is outside legacy SFTP precision or range");
        subseconds |= time->nanoseconds != 0;
    }
    if (static_cast<unsigned>(value.type) > 9) throw std::invalid_argument("Invalid SFTP file type");
    std::uint32_t flags = (value.size ? Size : 0) | (owner ? modern ? OwnerGroup : UidGid : 0) |
        (value.permissions ? Permissions : 0) | (value.accessed ? AccessTime : 0) |
        (value.created ? CreateTime : 0) | (modern && value.modified ? ModifyTime : 0) |
        (subseconds ? Subseconds : 0) | (value.acl ? Acl : 0) | (value.bits ? Bits : 0) |
        (value.extensions.empty() ? 0 : Extended);
    packet.AddCardinal(flags);
    if (modern) packet.AddByte(static_cast<std::uint8_t>(value.type));
    if (value.size) packet.AddInt64(*value.size);
    if (owner) {
        if (modern) {
            packet.AddString(value.owner.name.empty() ? std::to_string(*value.owner.id) : value.owner.name);
            packet.AddString(value.group.name.empty() ? std::to_string(*value.group.id) : value.group.name);
        } else { packet.AddCardinal(*value.owner.id); packet.AddCardinal(*value.group.id); }
    }
    if (value.permissions) packet.AddCardinal(*value.permissions);
    if (!modern) {
        if (value.accessed) { packet.AddCardinal(static_cast<std::uint32_t>(value.accessed->seconds)); packet.AddCardinal(static_cast<std::uint32_t>(value.modified->seconds)); }
    } else {
        for (const auto& time : {value.accessed, value.created, value.modified}) if (time) {
            packet.AddInt64(static_cast<std::uint64_t>(time->seconds));
            if (subseconds) packet.AddCardinal(time->nanoseconds);
        }
    }
    if (value.acl) packet.AddString(*value.acl);
    if (value.bits) packet.AddCardinal(*value.bits);
    if (!value.extensions.empty()) {
        if (value.extensions.size() > SftpPacket::MaxLength / 8) throw std::invalid_argument("Too many SFTP attribute extensions");
        packet.AddCardinal(static_cast<std::uint32_t>(value.extensions.size()));
        for (const auto& pair : value.extensions) { packet.AddString(pair.first); packet.AddString(pair.second); }
    }
}
}
