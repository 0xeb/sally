// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "Frontend.h"
#include "SiteStore.h"

namespace winscp::sdk {
class RegistrySites final : public SiteStorage
{
public:
    RegistrySites(HKEY key, CSalamanderRegistryAbstract* registry, std::wstring prefix = L"SavedSites") : key_(key), registry_(registry), prefix_(std::move(prefix))
    { if (!key_ || !registry_) throw std::invalid_argument("Saved session storage is unavailable"); }
    std::optional<unsigned> ActiveSlot() override;
    std::optional<std::vector<std::uint8_t>> ReadSlot(unsigned) override;
    void WriteSlot(unsigned, const std::vector<std::uint8_t>&) override;
    void Activate(unsigned) override;
private:
    HKEY key_;
    CSalamanderRegistryAbstract* registry_;
    std::wstring prefix_;
};
Secret DecryptSitePassword(CSalamanderGeneralAbstract*, HWND, const std::vector<std::uint8_t>&);
std::vector<std::uint8_t> EncryptSitePassword(CSalamanderGeneralAbstract*, HWND, const Secret&);
void ReencryptSitePasswords(CSalamanderGeneralAbstract*, HWND, std::vector<SavedSite>&);
}
