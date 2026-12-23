// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "KeyBindings.h"
#include <functional>

namespace sally::commands
{
struct LegacyPluginMenuEntry
{
    std::wstring OwnerKey;
    std::int32_t Command = 0;
    std::wstring Label;
    std::wstring Category;
    std::uint16_t DefaultHotKey = 0;
    std::uint32_t AssignedHotKey = 0;
    bool DefaultsKnown = true;
};

std::wstring PluginOwnerIdentity(const std::wstring& ownerKey);
std::wstring ActionIdentityComponent(const std::wstring& value);
std::wstring PluginMenuActionId(const std::wstring& ownerKey, std::int32_t command);
Chord DecodeLegacyPluginHotKey(std::uint16_t hotkey);
std::uint16_t EncodeLegacyPluginHotKey(Chord key);
std::uint16_t EffectivePluginHotKey(const CommandCatalog& catalog, const BindingSnapshot& effective,
                                    const std::wstring& owner, int command);
bool EditPluginPanelAliases(const CommandCatalog& catalog, const BindingSnapshot& effective, const BindingMap& preset,
                            const std::wstring& owner, const std::vector<std::pair<int, std::uint16_t>>& changes,
                            BindingSettings& candidate);
BindingMap LegacyPluginRetiredBindings(const CommandCatalog& catalog, const BindingSettings& settings);

std::shared_ptr<CommandCatalog> AddPluginMenuActions(const CommandCatalog& base,
                                                    const std::vector<LegacyPluginMenuEntry>& entries);

struct LegacyBindingIssue
{
    std::wstring ActionId;
    std::uint32_t RawHotKey = 0;
};

struct PluginMenuBindingMigration
{
    BindingSettings Store;
    BindingSettings Runtime;
    std::vector<LegacyBindingIssue> Invalid;
    std::vector<BindingConflict> Conflicts;
};

PluginMenuBindingMigration PreparePluginMenuBindings(const CommandCatalog& catalog,
    const BindingMap& preset, const BindingSettings& settings,
    const std::vector<LegacyPluginMenuEntry>& entries,
    const std::function<bool(Chord)>& protectedChord = {});

bool IsPluginBindingRepair(const PluginMenuBindingMigration& previous, const PluginMenuBindingMigration& candidate);
}
