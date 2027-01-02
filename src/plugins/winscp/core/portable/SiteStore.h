// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "SessionData.h"

namespace winscp {
class SiteVersionError : public PacketError { public: using PacketError::PacketError; };
std::vector<std::uint8_t> EncodeSites(const std::vector<SavedSite>&);
std::vector<SavedSite> DecodeSites(const std::vector<std::uint8_t>&);
class SiteStorage
{
public:
    virtual ~SiteStorage() = default;
    virtual std::optional<unsigned> ActiveSlot() = 0;
    virtual std::optional<std::vector<std::uint8_t>> ReadSlot(unsigned) = 0;
    virtual void WriteSlot(unsigned, const std::vector<std::uint8_t>&) = 0;
    virtual void Activate(unsigned) = 0;
};
struct SiteSnapshot { std::vector<SavedSite> sites; unsigned slot = 0; bool recovered = false; };
SiteSnapshot LoadSites(SiteStorage&);
unsigned SaveSites(SiteStorage&, const std::vector<SavedSite>&, unsigned previousSlot);
void RewriteSitePasswords(std::vector<SavedSite>&,
    const std::function<std::vector<std::uint8_t>(const std::vector<std::uint8_t>&)>&);
}
