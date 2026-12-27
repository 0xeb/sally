// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "HostKeys.h"
#include <algorithm>
#include <set>
#include <tuple>

namespace winscp {
namespace {
std::string Host(std::string value)
{
    for (auto& character : value) if (character >= 'A' && character <= 'Z') character += 'a' - 'A';
    return value;
}
bool Endpoint(const HostKeyRecord& key, const HostKeyQuestion& question)
{ return Host(key.host) == Host(question.host) && key.port == question.port && key.keyType == question.keyType; }
void Validate(const std::vector<HostKeyRecord>& keys)
{
    if (keys.size() > 10000) throw std::invalid_argument("Too many remembered SSH server keys");
    std::set<std::tuple<std::string, unsigned, std::string, std::string>> identities;
    for (const auto& key : keys) {
        if (key.port == 0 || key.port > 65535 || key.fingerprint.empty() || key.key.empty() || key.keyType.empty() || key.host.empty())
            throw std::invalid_argument("An SSH server key has invalid identity fields");
        for (const auto* field : {&key.host, &key.keyType, &key.key, &key.fingerprint})
            if (field->size() > 65536 || field->find('\0') != std::string::npos) throw std::invalid_argument("An SSH server key field exceeds its bound");
        if (!identities.emplace(Host(key.host), key.port, key.keyType, key.key).second) throw std::invalid_argument("SSH server key identities are duplicated");
    }
}
}
HostKeyState ClassifyHostKey(const std::vector<HostKeyRecord>& keys, const HostKeyQuestion& question)
{
    bool known = false, trusted = false;
    for (const auto& key : keys) if (Endpoint(key, question)) {
        known = true;
        if (key.key == question.key) { if (key.revoked) return HostKeyState::Revoked; trusted = true; }
    }
    return trusted ? HostKeyState::Trusted : known ? HostKeyState::Changed : HostKeyState::Unknown;
}
void TrustHostKey(std::vector<HostKeyRecord>& keys, const HostKeyQuestion& question)
{
    if (ClassifyHostKey(keys, question) == HostKeyState::Revoked) throw std::invalid_argument("This SSH server key was revoked");
    auto staged = keys;
    staged.erase(std::remove_if(staged.begin(), staged.end(), [&](const auto& key) { return Endpoint(key, question) && !key.revoked; }), staged.end());
    staged.push_back({Host(question.host), question.keyType, question.key, question.fingerprint, question.port, false});
    Validate(staged); keys.swap(staged);
}
std::vector<std::uint8_t> EncodeHostKeys(const std::vector<HostKeyRecord>& keys)
{
    Validate(keys); SftpPacket packet;
    packet.AddString("Sally WinSCP host keys"); packet.AddCardinal(1); packet.AddCardinal(static_cast<std::uint32_t>(keys.size()));
    for (const auto& key : keys) {
        packet.AddString(key.host); packet.AddCardinal(key.port); packet.AddString(key.keyType);
        packet.AddString(key.key); packet.AddString(key.fingerprint); packet.AddByte(key.revoked);
    }
    return packet.Bytes();
}
std::vector<HostKeyRecord> DecodeHostKeys(const std::vector<std::uint8_t>& bytes)
{
    SftpPacket packet(bytes);
    if (packet.GetString() != "Sally WinSCP host keys") throw PacketError("SSH server key snapshot signature is invalid");
    if (packet.GetCardinal() != 1) throw SiteVersionError("SSH server key snapshot version is not supported; its data was retained");
    const auto count = packet.GetCardinal();
    if (count > 10000) throw PacketError("SSH server key count exceeds its bound");
    std::vector<HostKeyRecord> keys; keys.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        HostKeyRecord key;
        key.host = packet.GetString(); key.port = packet.GetCardinal(); key.keyType = packet.GetString();
        key.key = packet.GetString(); key.fingerprint = packet.GetString();
        const auto revoked = packet.GetByte(); if (revoked > 1) throw PacketError("SSH server key revocation flag is invalid");
        key.revoked = revoked != 0; keys.push_back(std::move(key));
    }
    if (packet.Remaining()) throw PacketError("SSH server key snapshot has trailing bytes");
    try { Validate(keys); } catch (const std::invalid_argument& error) { throw PacketError(error.what()); }
    return keys;
}
HostKeySnapshot LoadHostKeys(SiteStorage& storage)
{
    const auto active = storage.ActiveSlot();
    if (active && *active > 1) throw PacketError("SSH server key active snapshot is invalid");
    const auto preferred = active.value_or(0); bool found = false;
    for (const auto slot : {preferred, 1 - preferred}) {
        try {
            const auto bytes = storage.ReadSlot(slot); if (!bytes) continue;
            found = true; return {DecodeHostKeys(*bytes), slot, slot != preferred};
        } catch (const SiteVersionError&) { throw; }
        catch (const PacketError&) { found = true; }
    }
    if (found || active) throw PacketError("No valid SSH server key snapshot; stored identities were retained");
    return {};
}
unsigned SaveHostKeys(SiteStorage& storage, const std::vector<HostKeyRecord>& keys, unsigned previousSlot)
{
    if (previousSlot > 1) throw std::invalid_argument("SSH server key snapshot slot is invalid");
    const auto bytes = EncodeHostKeys(keys); const auto next = 1 - previousSlot;
    if (storage.ActiveSlot() != std::optional<unsigned>(previousSlot)) {
        if (const auto previous = storage.ReadSlot(previousSlot)) { DecodeHostKeys(*previous); storage.Activate(previousSlot); }
    }
    storage.WriteSlot(next, bytes); storage.Activate(next); return next;
}
}
