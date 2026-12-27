// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "SiteStore.h"
namespace winscp {
SavedSite DefaultSavedSite(const std::vector<SavedSite>&);
SavedSite NewSavedSite(const std::vector<SavedSite>&, std::string name);
void RenameSavedSite(std::vector<SavedSite>&, const std::string& from, const std::string& to, SessionNameEqual = {});
std::vector<SavedSite> ImportWinScpIni(std::string_view utf8);
std::vector<SavedSite> ImportWinScpRegistryExport(std::string_view utf8);
std::vector<SavedSite> MergeImportedSites(const std::vector<SavedSite>& existing,
    const std::vector<SavedSite>& imported, SessionNameEqual = {});
}
