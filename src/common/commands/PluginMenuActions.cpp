// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PluginMenuActions.h"
#include "../ConfigExportReg.h"
#include "../text/CaseFolding.h"
#include <algorithm>
#include <set>

namespace sally::commands
{
namespace
{
constexpr std::uint32_t LegacyDirty = 0x00010000;
constexpr wchar_t Hex[] = L"0123456789abcdef";
}

std::wstring ActionIdentityComponent(const std::wstring& value)
{
    if (value.empty())
        return {};
    const auto owner = ConfigExportUtf16Bytes(sally::text::Fold(value));
    std::wstring result;
    for (std::size_t i = 0; i < owner.size(); i += 2)
    {
        const auto ch = static_cast<wchar_t>(owner[i] | (owner[i + 1] << 8));
        if ((ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9'))
            result += ch;
        else
        {
            result += L'_';
            for (int shift = 12; shift >= 0; shift -= 4)
                result += Hex[(static_cast<unsigned>(ch) >> shift) & 15];
        }
    }
    return result;
}

std::wstring PluginOwnerIdentity(const std::wstring& ownerKey)
{
    auto owner = ownerKey;
    std::replace(owner.begin(), owner.end(), L'/', L'\\');
    return ActionIdentityComponent(owner);
}

std::wstring PluginMenuActionId(const std::wstring& ownerKey, std::int32_t command)
{
    const auto owner = PluginOwnerIdentity(ownerKey);
    return owner.empty() ? std::wstring{} : L"plugin.menu." + owner + L".command-" + std::to_wstring(command);
}

Chord DecodeLegacyPluginHotKey(std::uint16_t hotkey)
{
    const unsigned flags = hotkey >> 8;
    if (flags & ~15u)
        return {};
    return {static_cast<std::uint16_t>(hotkey & 255), static_cast<std::uint16_t>(
        ((flags & 1) ? Shift : 0) | ((flags & 2) ? Control : 0) |
        ((flags & 4) ? Alt : 0) | ((flags & 8) ? Extended : 0))};
}

std::uint16_t EncodeLegacyPluginHotKey(Chord key)
{
    if (!key.Valid())
        return 0;
    const unsigned flags = ((key.Modifiers & Shift) ? 1 : 0) | ((key.Modifiers & Control) ? 2 : 0) |
                           ((key.Modifiers & Alt) ? 4 : 0) | ((key.Modifiers & Extended) ? 8 : 0);
    return static_cast<std::uint16_t>(key.Key | (flags << 8));
}

std::shared_ptr<CommandCatalog> AddPluginMenuActions(const CommandCatalog& base,
                                                   const std::vector<LegacyPluginMenuEntry>& entries)
{
    auto result = std::make_shared<CommandCatalog>(base.Graph());
    for (const auto& pair : base.All())
        if (!result->Add(pair.second))
            return {};
    for (const auto& entry : entries)
    {
        Action action;
        action.Id = PluginMenuActionId(entry.OwnerKey, entry.Command);
        action.Label = entry.Label.substr(0, entry.Label.find(L'\t'));
        action.Category = entry.Category;
        action.Provider = entry.Category;
        action.Contexts = {L"core.main"};
        action.DefaultsKnown = entry.DefaultsKnown;
        const auto key = DecodeLegacyPluginHotKey(entry.DefaultHotKey);
        if (entry.DefaultsKnown && key.Valid())
            action.Defaults.push_back({L"core.main.panel", key});
        if (!result->Add(std::move(action)))
            return {};
    }
    return result;
}

std::uint16_t EffectivePluginHotKey(const CommandCatalog& catalog, const BindingSnapshot& effective,
                                    const std::wstring& owner, int command)
{
    const auto found = effective.Effective.find(PluginMenuActionId(owner, command));
    if (found != effective.Effective.end())
        for (const auto& binding : found->second)
            if (catalog.Graph().IsWithin(L"core.main.panel", binding.Context))
                return EncodeLegacyPluginHotKey(binding.Key);
    return 0;
}

bool EditPluginPanelAliases(const CommandCatalog& catalog, const BindingSnapshot& effective, const BindingMap& preset,
                            const std::wstring& owner, const std::vector<std::pair<int, std::uint16_t>>& changes,
                            BindingSettings& candidate)
{
    const auto stored = ResolveLayers(catalog, preset, candidate);
    const auto panel = [&](const Binding& binding)
    { return catalog.Graph().IsWithin(L"core.main.panel", binding.Context); };
    for (const auto& change : changes)
    {
        const auto id = PluginMenuActionId(owner, change.first);
        const auto found = effective.Effective.find(id);
        if (found == effective.Effective.end())
            return false;
        auto& list = candidate.Overrides[id];
        list = stored.at(id);
        const auto displayed = std::find_if(found->second.begin(), found->second.end(), panel);
        const auto selected = displayed == found->second.end() ? std::find_if(list.begin(), list.end(), panel)
                                                               : std::find(list.begin(), list.end(), *displayed);
        if (!change.second)
        {
            if (selected != list.end())
                list.erase(selected);
        }
        else
        {
            const auto key = DecodeLegacyPluginHotKey(change.second);
            if (!key.Valid())
                return false;
            if (selected == list.end())
                list.push_back({L"core.main.panel", key});
            else
                selected->Key = key;
        }
        candidate.LegacyPluginBindings.emplace(id, LegacyDirty | change.second);
    }
    return true;
}

BindingMap LegacyPluginRetiredBindings(const CommandCatalog& catalog, const BindingSettings& settings)
{
    BindingMap result;
    for (const auto& pair : settings.LegacyPluginBindings)
    {
        const auto action = catalog.Find(pair.first);
        const auto key = DecodeLegacyPluginHotKey(static_cast<std::uint16_t>(pair.second));
        if (pair.first.compare(0, 12, L"plugin.menu.") == 0 && action && key.Valid() &&
            !(pair.second & ~0x0003ffffu) && catalog.Supports(*action, L"core.main.panel"))
            result[pair.first].push_back({L"core.main.panel", key});
    }
    return result;
}

PluginMenuBindingMigration PreparePluginMenuBindings(const CommandCatalog& catalog,
    const BindingMap& preset, const BindingSettings& settings,
    const std::vector<LegacyPluginMenuEntry>& entries,
    const std::function<bool(Chord)>& protectedChord)
{
    PluginMenuBindingMigration result;
    result.Store = settings;
    for (const auto& entry : entries)
    {
        if (!(entry.AssignedHotKey & LegacyDirty))
            continue;
        const auto id = PluginMenuActionId(entry.OwnerKey, entry.Command);
        if (!catalog.Find(id) || result.Store.LegacyPluginBindings.count(id))
            continue;
        result.Store.LegacyPluginBindings.emplace(id, entry.AssignedHotKey);
        if (result.Store.Overrides.count(id))
            continue;
        auto& bindings = result.Store.Overrides[id];
        const auto hotkey = static_cast<std::uint16_t>(entry.AssignedHotKey);
        if (!hotkey)
            continue;
        const auto key = DecodeLegacyPluginHotKey(hotkey);
        if (!key.Valid() || (entry.AssignedHotKey & ~0x0003ffffu))
            result.Invalid.push_back({id, entry.AssignedHotKey});
        else
            bindings.push_back({L"core.main.panel", key});
    }
    result.Runtime = result.Store;
    auto effective = ResolveLayers(catalog, preset, result.Runtime);
    std::set<std::wstring> pluginActions;
    for (const auto& pair : catalog.All())
        if (pair.first.compare(0, 12, L"plugin.menu.") == 0)
            pluginActions.insert(pair.first);
    for (auto& pair : effective)
    {
        const auto action = catalog.Find(pair.first);
        BindingList valid;
        for (const auto& binding : pair.second)
            if (binding.Key.Valid() && catalog.Supports(*action, binding.Context) &&
                !(pluginActions.count(pair.first) && protectedChord && protectedChord(binding.Key)) &&
                std::find(valid.begin(), valid.end(), binding) == valid.end())
                valid.push_back(binding);
            else
                result.Invalid.push_back({pair.first, EncodeLegacyPluginHotKey(binding.Key)});
        if (valid != pair.second)
        {
            pair.second = std::move(valid);
            result.Runtime.Overrides[pair.first] = pair.second;
        }
    }
    result.Conflicts = FindConflicts(catalog, effective);
    for (const auto& conflict : result.Conflicts)
        for (const auto& owner : {std::pair<std::wstring, Binding>{conflict.First, conflict.FirstBinding},
                                  {conflict.Second, conflict.SecondBinding}})
        {
            auto& bindings = effective.at(owner.first);
            bindings.erase(std::remove(bindings.begin(), bindings.end(), owner.second), bindings.end());
            result.Runtime.Overrides[owner.first] = bindings;
        }
    return result;
}

bool IsPluginBindingRepair(const PluginMenuBindingMigration& previous, const PluginMenuBindingMigration& candidate)
{
    for (const auto& issue : candidate.Invalid)
        if (std::none_of(previous.Invalid.begin(), previous.Invalid.end(), [&](const LegacyBindingIssue& old)
            { return old.ActionId == issue.ActionId && old.RawHotKey == issue.RawHotKey; }))
            return false;
    for (const auto& conflict : candidate.Conflicts)
        if (std::none_of(previous.Conflicts.begin(), previous.Conflicts.end(), [&](const BindingConflict& old)
            {
                return old.First == conflict.First && old.Second == conflict.Second &&
                       old.FirstBinding == conflict.FirstBinding && old.SecondBinding == conflict.SecondBinding;
            }))
            return false;
    return true;
}
}
