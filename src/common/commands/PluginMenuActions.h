// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "KeyBindings.h"
#include <functional>

namespace sally::commands
{
struct LegacyPluginMenuEntry
{
    // The configured, installation-relative DLL identity, never translated text,
    // a menu position, SUID, HMODULE, registry ordinal or CPluginData pointer.
    std::wstring OwnerKey;
    std::int32_t Command = 0;
    std::wstring Label;
    std::wstring Category;
    std::uint16_t DefaultHotKey = 0;
    std::uint32_t AssignedHotKey = 0;
    bool DefaultsKnown = true;
};

std::wstring PluginOwnerIdentity(const std::wstring& ownerKey);
// Opaque text components preserve separators (not every argument is a path).
std::wstring ActionIdentityComponent(const std::wstring& value);
std::wstring PluginMenuActionId(const std::wstring& ownerKey, std::int32_t command);
Chord DecodeLegacyPluginHotKey(std::uint16_t hotkey);
std::uint16_t EncodeLegacyPluginHotKey(Chord key);
BindingMap LegacyPluginRetiredBindings(const CommandCatalog& catalog, const BindingSettings& settings);

// Entry text/defaults are copied. Discovery and search need no plugin callbacks.
// Only executable entries belong here; submenu markers and separators do not.
std::shared_ptr<CommandCatalog> AddPluginMenuActions(const CommandCatalog& base,
                                                    const std::vector<LegacyPluginMenuEntry>& entries);

struct LegacyBindingIssue
{
    std::wstring ActionId;
    std::uint32_t RawHotKey = 0;
};

struct PluginMenuBindingMigration
{
    // Store preserves all assignments, even conflicting ones, and one-time
    // receipts. Runtime removes ambiguous/invalid bindings until explicitly
    // repaired. An ambiguity never selects an arbitrary owner or an old handler.
    BindingSettings Store;
    BindingSettings Runtime;
    std::vector<LegacyBindingIssue> Invalid;
    std::vector<BindingConflict> Conflicts;
};

PluginMenuBindingMigration PreparePluginMenuBindings(const CommandCatalog& catalog,
    const BindingMap& preset, const BindingSettings& settings,
    const std::vector<LegacyPluginMenuEntry>& entries,
    const std::function<bool(Chord)>& protectedChord = {});

// Existing quarantined problems may remain while a draft repairs them one at a
// time. New invalid assignments or collisions must be explained before mutation.
bool IsPluginBindingRepair(const PluginMenuBindingMigration& previous, const PluginMenuBindingMigration& candidate);
}
