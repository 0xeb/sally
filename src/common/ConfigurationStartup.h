// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which configuration a start loads: the current version's, a shutdown backup in place of a damaged one, an older
// version's offered in the welcome dialog, or the defaults - native's FindLatestConfiguration, UI-free. The two
// questions it may ask (remove a damaged configuration; the welcome dialog) are the caller's, passed in.

#pragma once

#include "IRegistry.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::config
{

// Renames a key under 'key' by copying it and deleting the source; false when the target exists or a step fails.
bool RenameRegistryKey(IRegistry& registry, HKEY key, const wchar_t* name, const wchar_t* newName);

struct StartupQuestions
{
    // the current configuration is damaged and no backup can stand in: true to remove it, false to exit
    std::function<bool(const std::wstring& root)> removeDamaged;
    // AutoImportConfig names an older root ('oldName', its last part) while the current root holds a configuration
    // (GetUpgradeInfo's box): 0 use the existing one, 1 overwrite it with the older one, 2 exit
    std::function<int(const std::wstring& oldName)> upgradeOverExisting;
    // older configurations found, none of this version's: 'offered' holds their indexes in the roots list, newest
    // first; set 'load' to one of them or -1 (the defaults) and 'remove' to the indexes to delete; false to exit
    std::function<bool(const std::vector<int>& offered, int& load, std::vector<int>& remove)> welcome;
    // the configuration mutex around registry work (native's LoadSaveToRegistryMutex), released while asking
    std::function<void()> enter, leave;
    // native's ClearRegistryKeyTree on a damaged root's open key before it is deleted (optional)
    std::function<void(HKEY key)> clearKey;
};

struct StartupChoice
{
    bool exit = false;      // the user chose to exit
    int load = -1;          // the root to load (index into the roots list); -1: the defaults
    std::vector<int> remove; // older roots to delete once the main window is up
};

// 'roots': the current root first, then the older ones, newest first (SAL_REG_CONFIGURATION_ROOTS); a list ending
// early (-profile) is never looked past. A root counts when it has a "Configuration" subkey.
StartupChoice FindLatestConfiguration(IRegistry& registry, const std::vector<std::wstring>& roots,
                                      const StartupQuestions& questions);

// GetUpgradeInfo's search (main_window_config_persistence.cpp:962-1008, 1082-1088): the current root's
// AutoImportConfig names a sibling root (an installer leaves it), followed through the sibling's own AutoImportConfig
// up to 50 steps; the root found is returned when it holds a Configuration key and no Save In Progress. Otherwise
// the value is removed from the current root and an empty string returned.
std::wstring FindAutoImport(IRegistry& registry, const std::wstring& currentRoot);

} // namespace sally::config
