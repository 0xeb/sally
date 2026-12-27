// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "SiteStore.h"
#include <set>
#include <limits>

namespace winscp {
namespace {
constexpr const char* Magic = "Sally WinSCP sites";
constexpr std::uint32_t Version = 9, MaxSites = 10000, MaxLegacyFields = 1024;
void Text(const std::string& value)
{ if (value.find('\0') != std::string::npos) throw std::invalid_argument("Saved session text contains a zero byte"); }
void Validate(const std::vector<SavedSite>& sites)
{
    if (sites.size() > MaxSites) throw std::invalid_argument("Too many saved sessions");
    std::set<std::string> names;
    for (const auto& site : sites) {
        if ((site.name.empty() != (site.kind == SiteKind::Defaults)) || !names.insert(site.name).second)
            throw std::invalid_argument("Saved session names must be distinct; only the defaults record has an empty name");
        for (const auto* value : {&site.name, &site.connection.host, &site.connection.user, &site.connection.fingerprint,
            &site.connection.privateKeyFile, &site.remoteDirectory, &site.localDirectory, &site.connection.sftp.filenameEncoding,
            &site.connection.proxy.host, &site.connection.proxy.user, &site.connection.proxy.privateKeyFile, &site.connection.proxy.fingerprint,
            &site.connection.proxy.command, &site.connection.sftpServerCommand,
            &site.connection.upstreamProxy.host, &site.connection.upstreamProxy.user, &site.connection.upstreamProxy.command}) Text(*value);
        if (static_cast<unsigned>(site.kind) > static_cast<unsigned>(SiteKind::Defaults) ||
            static_cast<unsigned>(site.protocol) > static_cast<unsigned>(SessionProtocol::Unsupported) ||
            site.connection.port == 0 || site.connection.port > 65535 || site.connection.timeout.count() <= 0 ||
            site.connection.keepAliveSeconds > 86400 || static_cast<unsigned>(site.connection.addressFamily) > 2 ||
            site.connection.sftp.maximumVersion > 5 || static_cast<unsigned>(site.connection.sftp.symlinkOrder) > 2 ||
            site.connection.sftp.filenameEncoding.empty() || site.connection.sftp.filenameEncoding.size() > 80 ||
            static_cast<unsigned>(site.connection.proxy.method) > 6 || static_cast<unsigned>(site.connection.proxy.dns) > 2 ||
            !site.connection.proxy.port || site.connection.proxy.port > 65535 ||
            site.legacyValues.size() > MaxLegacyFields || site.legacyPasswordEnvelopes.size() > MaxLegacyFields) throw std::invalid_argument("Saved session fields are outside their bounds");
        for (const auto& value : site.legacyValues) Text(value.first);
        const auto& upstream = site.connection.upstreamProxy;
        if (static_cast<unsigned>(upstream.method) > 6 || upstream.method == ProxyMethod::SshJump || static_cast<unsigned>(upstream.dns) > 2 ||
            !upstream.port || upstream.port > 65535 || (upstream.method != ProxyMethod::None && site.connection.proxy.method != ProxyMethod::SshJump))
            throw std::invalid_argument("Saved upstream proxy settings are outside their bounds");
        std::set<std::string> protectedNames;
        for (const auto& value : site.legacyPasswordEnvelopes) {
            Text(value.first);
            if (value.first.empty() || value.second.empty() || !protectedNames.insert(value.first).second)
                throw std::invalid_argument("Retained credential envelopes have invalid fields");
        }
    }
}
bool Flag(SftpPacket& packet)
{ const auto value = packet.GetByte(); if (value > 1) throw PacketError("Saved session flag is invalid"); return value != 0; }
}
std::vector<std::uint8_t> EncodeSites(const std::vector<SavedSite>& sites)
{
    Validate(sites); SftpPacket packet;
    packet.AddString(Magic); packet.AddCardinal(Version); packet.AddCardinal(static_cast<std::uint32_t>(sites.size()));
    for (const auto& site : sites) {
        packet.AddString(site.name); packet.AddByte(static_cast<std::uint8_t>(site.protocol));
        packet.AddString(site.connection.host); packet.AddString(site.connection.user);
        packet.AddString(site.connection.fingerprint); packet.AddString(site.connection.privateKeyFile);
        packet.AddCardinal(site.connection.port); packet.AddByte(site.connection.useAgent);
        packet.AddInt64(static_cast<std::uint64_t>(site.connection.timeout.count()));
        packet.AddString(site.remoteDirectory); packet.AddString(site.localDirectory); packet.AddByte(site.updateDirectories);
        packet.AddString(site.passwordEnvelope.empty() ? std::string_view{} :
            std::string_view(reinterpret_cast<const char*>(site.passwordEnvelope.data()), site.passwordEnvelope.size()));
        packet.AddCardinal(static_cast<std::uint32_t>(site.legacyValues.size()));
        for (const auto& value : site.legacyValues) { packet.AddString(value.first); packet.AddString(value.second); }
        packet.AddCardinal(site.connection.keepAliveSeconds); packet.AddByte(site.connection.compression);
        packet.AddByte(static_cast<std::uint8_t>(site.connection.addressFamily));
        packet.AddCardinal(site.connection.sftp.maximumVersion); packet.AddByte(site.connection.sftp.signedLegacyTimes);
        packet.AddByte(static_cast<std::uint8_t>(site.connection.sftp.symlinkOrder));
        packet.AddString(site.connection.sftp.filenameEncoding);
        packet.AddByte(static_cast<std::uint8_t>(site.kind));
        packet.AddCardinal(static_cast<std::uint32_t>(site.legacyPasswordEnvelopes.size()));
        for (const auto& credential : site.legacyPasswordEnvelopes) {
            packet.AddString(credential.first);
            packet.AddString(std::string_view(reinterpret_cast<const char*>(credential.second.data()), credential.second.size()));
        }
        const auto& proxy = site.connection.proxy;
        packet.AddByte(static_cast<std::uint8_t>(proxy.method)); packet.AddString(proxy.host); packet.AddCardinal(proxy.port);
        packet.AddString(proxy.user); packet.AddString(proxy.privateKeyFile); packet.AddString(proxy.fingerprint);
        packet.AddByte(proxy.useAgent); packet.AddByte(proxy.proxyLocalhost); packet.AddByte(static_cast<std::uint8_t>(proxy.dns));
        packet.AddString(site.proxyPasswordEnvelope.empty() ? std::string_view{} : std::string_view(reinterpret_cast<const char*>(site.proxyPasswordEnvelope.data()), site.proxyPasswordEnvelope.size()));
        packet.AddString(site.connection.sftpServerCommand); packet.AddString(proxy.command);
        const auto& upstream = site.connection.upstreamProxy;
        packet.AddByte(static_cast<std::uint8_t>(upstream.method)); packet.AddString(upstream.host); packet.AddCardinal(upstream.port);
        packet.AddString(upstream.user); packet.AddByte(upstream.proxyLocalhost); packet.AddByte(static_cast<std::uint8_t>(upstream.dns)); packet.AddString(upstream.command);
        packet.AddString(site.upstreamPasswordEnvelope.empty() ? std::string_view{} : std::string_view(reinterpret_cast<const char*>(site.upstreamPasswordEnvelope.data()), site.upstreamPasswordEnvelope.size()));
    }
    return packet.Bytes();
}
std::vector<SavedSite> DecodeSites(const std::vector<std::uint8_t>& bytes)
{
    SftpPacket packet(bytes);
    if (packet.GetString() != Magic) throw PacketError("Saved session snapshot has an invalid signature");
    const auto version = packet.GetCardinal();
    if (version < 1 || version > Version) throw SiteVersionError("Saved session snapshot version is not supported; its data was retained");
    const auto count = packet.GetCardinal();
    if (count > MaxSites) throw PacketError("Saved session count exceeds its bound");
    std::vector<SavedSite> sites; sites.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        SavedSite site; site.name = packet.GetString(); site.protocol = static_cast<SessionProtocol>(packet.GetByte());
        site.connection.host = packet.GetString(); site.connection.user = packet.GetString();
        site.connection.fingerprint = packet.GetString(); site.connection.privateKeyFile = packet.GetString();
        site.connection.port = packet.GetCardinal(); site.connection.useAgent = Flag(packet);
        const auto timeout = packet.GetInt64();
        if (timeout > std::uint64_t((std::numeric_limits<std::chrono::milliseconds::rep>::max)())) throw PacketError("Saved session timeout exceeds its bound");
        site.connection.timeout = std::chrono::milliseconds(timeout);
        site.remoteDirectory = packet.GetString(); site.localDirectory = packet.GetString(); site.updateDirectories = Flag(packet);
        const auto envelope = packet.GetString(); site.passwordEnvelope.assign(envelope.begin(), envelope.end());
        const auto fields = packet.GetCardinal();
        if (fields > MaxLegacyFields || fields > packet.Remaining()/8) throw PacketError("Saved legacy-field count exceeds its bound");
        for (std::uint32_t field = 0; field < fields; ++field) {
            auto name = packet.GetString(); auto value = packet.GetString(); site.legacyValues.emplace_back(std::move(name), std::move(value));
        }
        if (version >= 2) {
            site.connection.keepAliveSeconds = packet.GetCardinal(); site.connection.compression = Flag(packet);
            site.connection.addressFamily = static_cast<AddressFamily>(packet.GetByte());
        }
        if (version >= 3) {
            site.connection.sftp.maximumVersion = packet.GetCardinal(); site.connection.sftp.signedLegacyTimes = Flag(packet);
            site.connection.sftp.symlinkOrder = static_cast<SymlinkOrder>(packet.GetByte());
        } else site.connection.sftp.maximumVersion = 3; // retain the previous port's actual wire limit
        if (version >= 4) site.connection.sftp.filenameEncoding = packet.GetString();
        if (version >= 5) site.kind = static_cast<SiteKind>(packet.GetByte());
        if (version >= 6) {
            const auto envelopeCount = packet.GetCardinal();
            if (envelopeCount > MaxLegacyFields || envelopeCount > packet.Remaining()/8) throw PacketError("Retained credential count exceeds its bound");
            for (std::uint32_t envelopeIndex = 0; envelopeIndex < envelopeCount; ++envelopeIndex) {
                auto name = packet.GetString(); const auto value = packet.GetString();
                site.legacyPasswordEnvelopes.emplace_back(std::move(name), std::vector<std::uint8_t>(value.begin(), value.end()));
            }
        }
        if (version >= 7) {
            auto& proxy = site.connection.proxy;
            proxy.method = static_cast<ProxyMethod>(packet.GetByte()); proxy.host = packet.GetString(); proxy.port = packet.GetCardinal();
            proxy.user = packet.GetString(); proxy.privateKeyFile = packet.GetString(); proxy.fingerprint = packet.GetString();
            proxy.useAgent = Flag(packet); proxy.proxyLocalhost = Flag(packet); proxy.dns = static_cast<ProxyDns>(packet.GetByte());
            const auto secret = packet.GetString(); site.proxyPasswordEnvelope.assign(secret.begin(), secret.end());
        }
        if (version >= 8) { site.connection.sftpServerCommand = packet.GetString(); site.connection.proxy.command = packet.GetString(); }
        if (version >= 9) {
            auto& upstream = site.connection.upstreamProxy;
            upstream.method = static_cast<ProxyMethod>(packet.GetByte()); upstream.host = packet.GetString(); upstream.port = packet.GetCardinal();
            upstream.user = packet.GetString(); upstream.proxyLocalhost = Flag(packet); upstream.dns = static_cast<ProxyDns>(packet.GetByte()); upstream.command = packet.GetString();
            const auto secret = packet.GetString(); site.upstreamPasswordEnvelope.assign(secret.begin(), secret.end());
        }
        sites.push_back(std::move(site));
    }
    if (packet.Remaining()) throw PacketError("Saved session snapshot has trailing bytes");
    try { Validate(sites); } catch (const std::invalid_argument& error) { throw PacketError(error.what()); }
    return sites;
}
SiteSnapshot LoadSites(SiteStorage& storage)
{
    const auto active = storage.ActiveSlot();
    if (active && *active > 1) throw PacketError("Saved session active-snapshot marker is invalid");
    const auto preferred = active.value_or(0);
    bool found = false;
    for (const auto slot : {preferred, 1-preferred}) {
        try {
            const auto bytes = storage.ReadSlot(slot);
            if (!bytes) continue;
            found = true;
            return {DecodeSites(*bytes), slot, slot != preferred};
        }
        catch (const SiteVersionError&) { throw; }
        catch (const PacketError&) { found = true; }
    }
    if (found || active) throw PacketError("No valid saved session snapshot; configuration was retained");
    return {};
}
unsigned SaveSites(SiteStorage& storage, const std::vector<SavedSite>& sites, unsigned previousSlot)
{
    if (previousSlot > 1) throw std::invalid_argument("Saved session snapshot slot is invalid");
    const auto bytes = EncodeSites(sites); const auto next = 1-previousSlot;
    // A recovered slot may not be the marker's currently selected slot. Select
    // that known-good snapshot before reusing the other slot, so a failed final
    // activation cannot expose the newly staged record as already committed.
    if (storage.ActiveSlot() != std::optional<unsigned>(previousSlot)) {
        if (const auto previous = storage.ReadSlot(previousSlot)) { DecodeSites(*previous); storage.Activate(previousSlot); }
    }
    storage.WriteSlot(next, bytes); storage.Activate(next); return next;
}
void RewriteSitePasswords(std::vector<SavedSite>& sites,
    const std::function<std::vector<std::uint8_t>(const std::vector<std::uint8_t>&)>& rewrite)
{
    if (!rewrite) throw std::invalid_argument("Password manager rewrite is unavailable");
    auto staged = sites;
    for (auto& site : staged) {
        if (!site.passwordEnvelope.empty()) site.passwordEnvelope = rewrite(site.passwordEnvelope);
        if (!site.proxyPasswordEnvelope.empty()) site.proxyPasswordEnvelope = rewrite(site.proxyPasswordEnvelope);
        if (!site.upstreamPasswordEnvelope.empty()) site.upstreamPasswordEnvelope = rewrite(site.upstreamPasswordEnvelope);
        for (auto& credential : site.legacyPasswordEnvelopes) credential.second = rewrite(credential.second);
    }
    sites.swap(staged);
}
}
