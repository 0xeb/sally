// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "SiteConfiguration.h"
namespace winscp::sdk {
namespace {
std::wstring Slot(const std::wstring& prefix, unsigned slot)
{ if (slot > 1) throw std::invalid_argument("Snapshot slot is invalid"); return prefix + (slot ? L"1" : L"0"); }
}
std::optional<unsigned> RegistrySites::ActiveSlot()
{
    DWORD size = 0, value = 0;
    const auto active = prefix_ + L"Active";
    if (!registry_->GetSize(key_, active.c_str(), REG_DWORD, size)) return {};
    if (size != sizeof(value) || !registry_->GetValue(key_, active.c_str(), REG_DWORD, &value, sizeof(value)))
        throw PacketError("Saved session snapshot marker could not be read");
    return static_cast<unsigned>(value);
}
std::optional<std::vector<std::uint8_t>> RegistrySites::ReadSlot(unsigned slot)
{
    DWORD size = 0;
    const auto name = Slot(prefix_, slot);
    if (!registry_->GetSize(key_, name.c_str(), REG_BINARY, size)) return {};
    if (size == 0 || size > SftpPacket::MaxLength) throw PacketError("Saved session snapshot exceeds its bound");
    std::vector<std::uint8_t> bytes(size);
    if (!registry_->GetValue(key_, name.c_str(), REG_BINARY, bytes.data(), size)) throw ConnectionError("Saved session snapshot could not be read");
    return bytes;
}
void RegistrySites::WriteSlot(unsigned slot, const std::vector<std::uint8_t>& bytes)
{
    if (bytes.empty() || bytes.size() > SftpPacket::MaxLength) throw PacketError("Saved session snapshot exceeds its bound");
    if (!registry_->SetValue(key_, Slot(prefix_, slot).c_str(), REG_BINARY, bytes.data(), static_cast<DWORD>(bytes.size())))
        throw ConnectionError("Saved session snapshot could not be written; previous snapshot remains active");
}
void RegistrySites::Activate(unsigned slot)
{
    Slot(prefix_, slot); const DWORD value = slot;
    if (!registry_->SetValue(key_, (prefix_ + L"Active").c_str(), REG_DWORD, &value, sizeof(value)))
        throw ConnectionError("Saved session snapshot could not be committed; previous snapshot remains active");
}
}
