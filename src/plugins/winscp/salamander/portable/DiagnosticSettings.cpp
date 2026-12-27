// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Frontend.h"
namespace winscp::sdk {
namespace {
constexpr std::size_t MaxRecordBytes = 128 * 1024;

void Validate(const LogOptions& value) {
    if (value.maxBytes < 1024 || value.maxBytes > 16 * 1024 * 1024 || (value.enabled && !value.directory.is_absolute()))
        throw PacketError("Diagnostic settings are outside their bounds");
}

void CheckRecordSize(std::size_t bytes) {
    if (bytes > MaxRecordBytes) throw PacketError("Diagnostic settings exceed their bound");
}
}
std::vector<std::uint8_t> EncodeDiagnosticSettings(const LogOptions& value) {
    Validate(value); SftpPacket packet; packet.AddString("Sally WinSCP diagnostics"); packet.AddCardinal(1);
    packet.AddByte(value.enabled); packet.AddString(StrictUtf8Path(value.directory.u8string())); packet.AddInt64(value.maxBytes);
    CheckRecordSize(packet.Bytes().size());
    return packet.Bytes();
}
LogOptions DecodeDiagnosticSettings(const std::vector<std::uint8_t>& bytes) try {
    CheckRecordSize(bytes.size());
    SftpPacket packet(bytes); if (packet.GetString() != "Sally WinSCP diagnostics") throw PacketError("Diagnostic settings header is invalid");
    if (packet.GetCardinal() != 1) throw SiteVersionError("Diagnostic settings have an unsupported version; the record was retained");
    const auto enabled = packet.GetByte(); if (enabled > 1) throw PacketError("Diagnostic settings flag is invalid");
    LogOptions value; value.enabled = enabled != 0; const auto path = packet.GetString(); StrictUtf8Path(path);
    value.directory = std::filesystem::u8path(path); value.maxBytes = packet.GetInt64();
    if (packet.Remaining()) throw PacketError("Diagnostic settings have trailing bytes"); Validate(value); return value;
} catch (const SiteVersionError&) { throw; } catch (const std::bad_alloc&) { throw; } catch (const std::exception& error) { throw PacketError(error.what()); }
DiagnosticSettingsSnapshot LoadDiagnosticSettings(SiteStorage& storage) {
    const auto active = storage.ActiveSlot(); if (active && *active > 1) throw PacketError("Diagnostic settings marker is invalid");
    const auto preferred = active.value_or(0); bool found = false;
    for (const auto slot : {preferred, 1-preferred}) {
        try { const auto bytes = storage.ReadSlot(slot); if (!bytes) continue; found = true; return {DecodeDiagnosticSettings(*bytes), slot, slot != preferred}; }
        catch (const SiteVersionError&) { throw; } catch (const PacketError&) { found = true; }
    }
    if (found || active) throw PacketError("No valid diagnostic settings snapshot; configuration was retained"); return {};
}
unsigned SaveDiagnosticSettings(SiteStorage& storage, const LogOptions& value, unsigned previousSlot) {
    if (previousSlot > 1) throw PacketError("Diagnostic settings slot is invalid");
    const auto bytes = EncodeDiagnosticSettings(value);
    if (storage.ActiveSlot() != std::optional<unsigned>(previousSlot)) {
        if (const auto previous = storage.ReadSlot(previousSlot)) { DecodeDiagnosticSettings(*previous); storage.Activate(previousSlot); }
    }
    const auto next = 1-previousSlot; storage.WriteSlot(next, bytes); storage.Activate(next); return next;
}
}
