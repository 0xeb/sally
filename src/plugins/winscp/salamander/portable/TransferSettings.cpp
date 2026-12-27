// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Frontend.h"
#include "FileMasks.h"

namespace winscp::sdk {
namespace {
constexpr const char* Magic = "Sally WinSCP copy settings";
void Validate(const TransferDialogOptions& value)
{
    if (value.speedKiB > 1048576 || value.conflictPolicy > 6 || static_cast<unsigned>(value.resumeSupport) > 2 ||
        static_cast<unsigned>(value.names.nameCase) > 4 || static_cast<unsigned>(value.names.invalid) > 2 || value.attributes.remotePermissions > 07777)
        throw PacketError("Saved copy settings are outside their bounds");
    for (const auto* text : {&value.masks, &value.textMasks, &value.nameMask})
        if (text->size() > 32768 || text->find(L'\0') != text->npos) throw PacketError("Saved copy setting text is invalid");
    FileMasks masks(Utf8(value.masks)), textMasks(Utf8(value.textMasks));
    if (value.nameMask.empty() || value.nameMask.find_first_of(L"/\\") != value.nameMask.npos) throw PacketError("Saved copy name mask is invalid");
    auto eol = [](const std::string& text, bool empty) { return (empty && text.empty()) || text == "\n" || text == "\r\n" || text == "\r"; };
    if (!eol(value.localEol, true) || !eol(value.remoteEol, false)) throw PacketError("Saved copy line endings are invalid");
    MapCopyName("validation", false, value.names);
}
bool Flag(SftpPacket& packet) { const auto value = packet.GetByte(); if (value > 1) throw PacketError("Saved copy flag is invalid"); return value != 0; }
}
std::vector<std::uint8_t> EncodeTransferSettings(const TransferDialogOptions& value)
{
    Validate(value); SftpPacket packet; packet.AddString(Magic); packet.AddCardinal(1);
    for (const auto flag : {value.textMode, value.preserveTime, value.background, value.initiallyPaused, value.automaticText, value.removeBom, value.removeCtrlZ}) packet.AddByte(flag);
    packet.AddString(Utf8(value.masks)); packet.AddString(Utf8(value.textMasks)); packet.AddString(Utf8(value.nameMask));
    packet.AddString(value.localEol); packet.AddString(value.remoteEol); packet.AddCardinal(value.speedKiB); packet.AddByte(value.conflictPolicy);
    packet.AddByte(static_cast<unsigned>(value.resumeSupport)); packet.AddCardinal(value.resumeThresholdKiB);
    const auto& attributes = value.attributes;
    for (const auto flag : {attributes.preserveReadOnly, attributes.preserveRights, attributes.ignorePermissionErrors,
        attributes.addExecuteDirectories, attributes.clearArchive, attributes.calculateSize}) packet.AddByte(flag);
    packet.AddCardinal(attributes.remotePermissions);
    packet.AddByte(static_cast<unsigned>(value.names.nameCase)); packet.AddByte(static_cast<unsigned>(value.names.invalid));
    packet.AddByte(value.names.windowsLocal); packet.AddByte(static_cast<unsigned char>(value.names.replacement));
    return packet.Bytes();
}
TransferDialogOptions DecodeTransferSettings(const std::vector<std::uint8_t>& bytes) try
{
    if (bytes.size() > 262144) throw PacketError("Saved copy settings exceed their bound");
    SftpPacket packet(bytes);
    if (packet.GetString() != Magic) throw PacketError("Saved copy settings have an invalid header");
    if (packet.GetCardinal() != 1) throw SiteVersionError("Saved copy settings use an unsupported version; the record was retained");
    TransferDialogOptions value;
    value.textMode = Flag(packet); value.preserveTime = Flag(packet); value.background = Flag(packet); value.initiallyPaused = Flag(packet);
    value.automaticText = Flag(packet); value.removeBom = Flag(packet); value.removeCtrlZ = Flag(packet);
    value.masks = Wide(packet.GetString()); value.textMasks = Wide(packet.GetString()); value.nameMask = Wide(packet.GetString());
    value.localEol = packet.GetString(); value.remoteEol = packet.GetString(); value.speedKiB = packet.GetCardinal(); value.conflictPolicy = packet.GetByte();
    value.resumeSupport = static_cast<ResumeSupport>(packet.GetByte()); value.resumeThresholdKiB = packet.GetCardinal();
    auto& attributes = value.attributes;
    attributes.preserveReadOnly = Flag(packet); attributes.preserveRights = Flag(packet); attributes.ignorePermissionErrors = Flag(packet);
    attributes.addExecuteDirectories = Flag(packet); attributes.clearArchive = Flag(packet); attributes.calculateSize = Flag(packet); attributes.remotePermissions = packet.GetCardinal();
    value.names.nameCase = static_cast<CopyNameCase>(packet.GetByte()); value.names.invalid = static_cast<InvalidNamePolicy>(packet.GetByte());
    value.names.windowsLocal = Flag(packet); value.names.replacement = static_cast<char>(packet.GetByte());
    if (packet.Remaining()) throw PacketError("Saved copy settings have trailing bytes");
    Validate(value); return value;
}
catch (const SiteVersionError&) { throw; }
catch (const std::bad_alloc&) { throw; }
catch (const std::exception& error) { throw PacketError(error.what()); }
TransferSettingsSnapshot LoadTransferSettings(SiteStorage& storage)
{
    const auto active = storage.ActiveSlot(); if (active && *active > 1) throw PacketError("Copy settings snapshot marker is invalid");
    const auto preferred = active.value_or(0); bool found = false;
    for (const auto slot : {preferred, 1-preferred}) {
        try {
            const auto bytes = storage.ReadSlot(slot); if (!bytes) continue; found = true;
            return {DecodeTransferSettings(*bytes), slot, slot != preferred};
        } catch (const SiteVersionError&) { throw; }
        catch (const PacketError&) { found = true; }
    }
    if (found || active) throw PacketError("No valid copy settings snapshot; configuration was retained");
    return {};
}
unsigned SaveTransferSettings(SiteStorage& storage, const TransferDialogOptions& value, unsigned previousSlot)
{
    if (previousSlot > 1) throw PacketError("Copy settings snapshot slot is invalid");
    const auto bytes = EncodeTransferSettings(value);
    if (storage.ActiveSlot() != std::optional<unsigned>(previousSlot)) {
        if (const auto previous = storage.ReadSlot(previousSlot)) { DecodeTransferSettings(*previous); storage.Activate(previousSlot); }
    }
    const auto next = 1-previousSlot; storage.WriteSlot(next, bytes); storage.Activate(next); return next;
}
}
