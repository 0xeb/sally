// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "KeyBindings.h"
#include <algorithm>
#include <tuple>

namespace sally::commands
{
void BindingSnapshot::BuildIndex()
{
    for (const auto& pair : Effective)
        for (const auto& binding : pair.second)
            EffectiveIndex[binding.Context].emplace(binding.Key, pair.first);
    for (const auto& pair : Retired)
        for (const auto& binding : pair.second)
            RetiredIndex[binding.Context].insert(binding.Key);
    Indexed = true;
}

bool BindingSettings::operator==(const BindingSettings& other) const
{
    return Preset == other.Preset && LegacyTabPresetImported == other.LegacyTabPresetImported && Overrides == other.Overrides &&
           LegacyPluginBindings == other.LegacyPluginBindings && UnknownRecords == other.UnknownRecords;
}

void MigrateLegacyTabPreset(const CommandCatalog& catalog, bool enabled, BindingSettings& settings)
{
    if (settings.LegacyTabPresetImported) return;
    auto next = settings;
    if (enabled)
    {
        for (const auto& id : {L"core.afocusshortcut", L"core.reselect", L"core.tabs.new", L"core.tabs.close"})
        {
            if (next.Overrides.count(id)) continue; // Includes an explicit unbinding.
            const auto* action = catalog.Find(id);
            if (!action) continue;
            auto list = action->Defaults;
            const bool tab = std::wstring(id) == L"core.tabs.new" || std::wstring(id) == L"core.tabs.close";
            const auto key = static_cast<std::uint16_t>(std::wstring(id) == L"core.tabs.new" || std::wstring(id) == L"core.afocusshortcut" ? 'T' : 'W');
            if (tab) list.push_back({L"core.main.panel", {key, Control}});
            else list.erase(std::remove_if(list.begin(), list.end(), [key](const auto& binding) {
                return binding.Context == L"core.main.panel" && binding.Key == Chord{key, Control};
            }), list.end());
            next.Overrides.emplace(id, std::move(list));
        }
    }
    next.LegacyTabPresetImported = true;
    settings = std::move(next); // Receipt and overrides persist in the same atomic blob.
}

Resolution BindingSnapshot::Resolve(const ContextGraph& graph, const std::wstring& context,
                                    Chord key, bool protectedInteraction) const
{
    if (protectedInteraction || !key.Valid())
        return {};
    const auto outward = graph.Outward(context);
    if (Indexed)
    {
        for (const auto& scope : outward)
        {
            const auto contextBindings = EffectiveIndex.find(scope);
            if (contextBindings != EffectiveIndex.end())
            {
                const auto found = contextBindings->second.find(key);
                if (found != contextBindings->second.end())
                    return {ResolutionKind::Resolved, found->second};
            }
        }
        for (const auto& scope : outward)
        {
            const auto retired = RetiredIndex.find(scope);
            if (retired != RetiredIndex.end() && retired->second.count(key))
                return {ResolutionKind::Suppressed, {}};
        }
        return {};
    }
    // Effective bindings take precedence over removed defaults: reassigning F5
    // must dispatch its new owner instead of being swallowed by Copy's tombstone.
    for (const auto& scope : outward)
        for (const auto& pair : Effective)
            for (const auto& binding : pair.second)
                if (binding.Context == scope && binding.Key == key)
                    return {ResolutionKind::Resolved, pair.first};
    for (const auto& scope : outward)
        for (const auto& pair : Retired)
            for (const auto& binding : pair.second)
                if (binding.Context == scope && binding.Key == key)
                    return {ResolutionKind::Suppressed, {}};
    return {};
}

BindingMap ResolveLayers(const CommandCatalog& catalog, const BindingMap& preset, const BindingSettings& settings)
{
    BindingMap result;
    for (const auto& pair : catalog.All())
    {
        const auto overrideIt = settings.Overrides.find(pair.first);
        const auto presetIt = preset.find(pair.first);
        result.emplace(pair.first, overrideIt != settings.Overrides.end() ? overrideIt->second :
                                   presetIt != preset.end() ? presetIt->second : pair.second.Defaults);
    }
    return result;
}

std::vector<BindingConflict> FindConflicts(const CommandCatalog& catalog, const BindingMap& effective)
{
    struct Row
    {
        const std::wstring* Id;
        const Binding* Value;
        std::size_t Begin, End, Ordinal;
    };
    struct Conflict
    {
        BindingConflict Value;
        std::size_t FirstOrdinal, SecondOrdinal;
    };
    const auto intervals = catalog.Graph().SubtreeIntervals();
    std::map<Chord, std::vector<Row>> chords;
    std::size_t ordinal = 0;
    for (const auto& pair : effective)
        for (const auto& binding : pair.second)
        {
            const auto interval = intervals.find(binding.Context);
            if (interval != intervals.end())
                chords[binding.Key].push_back({&pair.first, &binding, interval->second.first, interval->second.second, ordinal});
            ++ordinal;
        }
    std::vector<Conflict> conflicts;
    for (auto& chord : chords)
    {
        auto& rows = chord.second;
        std::sort(rows.begin(), rows.end(), [](const Row& first, const Row& second)
            { return std::tie(first.Begin, first.Ordinal) < std::tie(second.Begin, second.Ordinal); });
        std::map<std::wstring, std::map<std::size_t, Row>> active;
        std::multimap<std::size_t, std::pair<std::wstring, std::size_t>> expiry;
        for (const auto& row : rows)
        {
            while (!expiry.empty() && expiry.begin()->first <= row.Begin)
            {
                const auto expired = expiry.begin()->second;
                auto owner = active.find(expired.first);
                owner->second.erase(expired.second);
                if (owner->second.empty())
                    active.erase(owner);
                expiry.erase(expiry.begin());
            }
            for (const auto& owner : active)
                if (owner.first != *row.Id)
                    for (const auto& candidate : owner.second)
                    {
                        const auto& other = candidate.second;
                        const auto& first = *row.Id < *other.Id ? row : other;
                        const auto& second = *row.Id < *other.Id ? other : row;
                        conflicts.push_back({{*first.Id, *second.Id, *first.Value, *second.Value}, first.Ordinal, second.Ordinal});
                    }
            active[*row.Id].emplace(row.Ordinal, row);
            expiry.emplace(row.End, std::make_pair(*row.Id, row.Ordinal));
        }
    }
    // Preserve the historical action/selected-alias order used by conflict UI.
    std::sort(conflicts.begin(), conflicts.end(), [](const Conflict& first, const Conflict& second)
        { return std::tie(first.Value.First, first.Value.Second, first.FirstOrdinal, first.SecondOrdinal) <
                 std::tie(second.Value.First, second.Value.Second, second.FirstOrdinal, second.SecondOrdinal); });
    std::vector<BindingConflict> result;
    result.reserve(conflicts.size());
    for (auto& conflict : conflicts)
        result.push_back(std::move(conflict.Value));
    return result;
}

bool ValidateBindings(const CommandCatalog& catalog, const BindingMap& effective)
{
    for (const auto& pair : effective)
    {
        const Action* action = catalog.Find(pair.first);
        if (!action)
            return false;
        std::set<std::pair<std::wstring, Chord>> seen;
        for (const auto& binding : pair.second)
        {
            if (!binding.Key.Valid() || !catalog.Supports(*action, binding.Context) ||
                !seen.emplace(binding.Context, binding.Key).second)
                return false;
        }
    }
    return FindConflicts(catalog, effective).empty();
}

BindingDraft::BindingDraft(const CommandCatalog& catalog, BindingMap preset, BindingSettings settings)
    : Catalog(catalog), Preset(std::move(preset)), Current(std::move(settings)) {}

BindingMap BindingDraft::Effective() const { return ResolveLayers(Catalog, Preset, Current); }

bool BindingDraft::Commit(BindingSettings candidate)
{
    const auto before = Effective();
    const auto after = ResolveLayers(Catalog, Preset, candidate);
    // Quarantined legacy assignments remain in the profile. An unrelated edit
    // must not require deleting every old conflict or unknown-context binding.
    for (const auto& pair : after)
    {
        const auto action = Catalog.Find(pair.first);
        std::set<std::pair<std::wstring, Chord>> seen;
        for (const auto& binding : pair.second)
            if (!binding.Key.Valid() || !Catalog.Supports(*action, binding.Context) ||
                !seen.emplace(binding.Context, binding.Key).second)
            {
                const auto& old = before.at(pair.first);
                if (std::count(pair.second.begin(), pair.second.end(), binding) > std::count(old.begin(), old.end(), binding)) return false;
            }
    }
    const auto existing = FindConflicts(Catalog, before);
    for (const auto& conflict : FindConflicts(Catalog, after))
        if (std::none_of(existing.begin(), existing.end(), [&](const BindingConflict& old)
            { return old.First == conflict.First && old.Second == conflict.Second && old.FirstBinding == conflict.FirstBinding && old.SecondBinding == conflict.SecondBinding; })) return false;
    Current = std::move(candidate);
    return true;
}

bool BindingDraft::Add(const std::wstring& id, Binding binding)
{
    if (!Catalog.Find(id))
        return false;
    auto candidate = Current;
    candidate.Overrides[id] = Effective().at(id);
    candidate.Overrides[id].push_back(std::move(binding));
    return Commit(std::move(candidate));
}

bool BindingDraft::Replace(const std::wstring& id, std::size_t index, Binding binding)
{
    const auto effective = Effective();
    const auto it = effective.find(id);
    if (it == effective.end() || index >= it->second.size())
        return false;
    auto candidate = Current;
    candidate.Overrides[id] = it->second;
    candidate.Overrides[id][index] = std::move(binding);
    return Commit(std::move(candidate));
}

bool BindingDraft::Remove(const std::wstring& id, std::size_t index)
{
    const auto effective = Effective();
    const auto it = effective.find(id);
    if (it == effective.end() || index >= it->second.size())
        return false;
    auto candidate = Current;
    candidate.Overrides[id] = it->second;
    auto& list = candidate.Overrides[id];
    list.erase(list.begin() + index);
    return Commit(std::move(candidate));
}

bool BindingDraft::Unbind(const std::wstring& id)
{
    if (!Catalog.Find(id))
        return false;
    auto candidate = Current;
    candidate.Overrides[id] = {};
    return Commit(std::move(candidate));
}

bool BindingDraft::Reset(const std::wstring& id)
{
    if (!Catalog.Find(id))
        return false;
    auto candidate = Current;
    candidate.Overrides.erase(id);
    return Commit(std::move(candidate));
}

bool BindingDraft::ResetAll()
{
    auto candidate = Current;
    for (const auto& pair : Catalog.All())
        candidate.Overrides.erase(pair.first);
    return Commit(std::move(candidate));
}

bool BindingDraft::Swap(const std::wstring& first, std::size_t firstIndex,
                        const std::wstring& second, std::size_t secondIndex)
{
    if (first == second)
        return false;
    const auto effective = Effective();
    const auto a = effective.find(first), b = effective.find(second);
    if (a == effective.end() || b == effective.end() || firstIndex >= a->second.size() || secondIndex >= b->second.size())
        return false;
    auto candidate = Current;
    candidate.Overrides[first] = a->second;
    candidate.Overrides[second] = b->second;
    // Exchange chords, retaining the contexts where each command is valid.
    std::swap(candidate.Overrides[first][firstIndex].Key, candidate.Overrides[second][secondIndex].Key);
    return Commit(std::move(candidate));
}

std::shared_ptr<const BindingSnapshot> BindingService::Read() const
{
    std::lock_guard<std::mutex> lock(Mutex);
    return Current;
}

std::shared_ptr<BindingSnapshot> BindingService::Prepare(const CommandCatalog& catalog, const BindingMap& preset,
                                                        const BindingSettings& settings, const BindingMap& additionalRetired)
{
    auto next = std::make_shared<BindingSnapshot>();
    next->Effective = ResolveLayers(catalog, preset, settings);
    if (!ValidateBindings(catalog, next->Effective))
        return {};
    for (const auto& pair : catalog.All())
        next->Retired[pair.first] = pair.second.Defaults;
    // A preset can introduce aliases absent from the shipped defaults.
    for (const auto& pair : preset)
        for (const auto& binding : pair.second)
            next->Retired[pair.first].push_back(binding);
    for (const auto& pair : additionalRetired)
    {
        const auto action = catalog.Find(pair.first);
        if (!action)
            return {};
        for (const auto& binding : pair.second)
        {
            if (!binding.Key.Valid() || !catalog.Supports(*action, binding.Context))
                return {};
            auto& list = next->Retired[pair.first];
            if (std::find(list.begin(), list.end(), binding) == list.end())
                list.push_back(binding);
        }
    }
    // Shipped/preset/imported aliases can have competing legacy handlers.
    // A removed custom letter must become ordinary quick-search/text input again.
    next->BuildIndex();
    return next;
}

void BindingService::Install(std::shared_ptr<BindingSnapshot> snapshot)
{
    std::lock_guard<std::mutex> lock(Mutex);
    snapshot->Generation = NextGeneration++;
    Current = std::move(snapshot);
}

bool BindingService::Publish(const CommandCatalog& catalog, const BindingMap& preset, const BindingSettings& settings,
                             const BindingMap& additionalRetired)
{
    auto next = Prepare(catalog, preset, settings, additionalRetired);
    if (!next)
        return false;
    Install(std::move(next));
    return true;
}

BindingSession::BindingSession(const CommandCatalog& catalog, BindingMap preset, BindingSettings applied, BindingService& service)
    : Catalog(catalog), Preset(std::move(preset)), Applied(std::move(applied)), Service(service),
      Draft(std::make_unique<BindingDraft>(Catalog, Preset, Applied)) {}

bool BindingSession::Apply()
{
    auto settings = Draft->Settings();
    auto next = BindingService::Prepare(Catalog, Preset, settings);
    if (!next)
        return false;
    Service.Install(std::move(next));
    Applied = std::move(settings);
    return true;
}

bool BindingSession::Save(const std::function<bool(const BindingSettings&)>& writer)
{
    auto settings = Draft->Settings();
    auto next = BindingService::Prepare(Catalog, Preset, settings);
    if (!next || !writer || !writer(settings))
        return false;
    Service.Install(std::move(next));
    Applied = std::move(settings);
    return true;
}

void BindingSession::Cancel()
{
    Draft = std::make_unique<BindingDraft>(Catalog, Preset, Applied);
}
bool EquivalentContextBindings(const CommandCatalog& beforeCatalog, const BindingSnapshot& before,
    const CommandCatalog& afterCatalog, const BindingSnapshot& after, const std::wstring& context)
{
    if (!beforeCatalog.Graph().Contains(context) || !afterCatalog.Graph().Contains(context)) return false;
    std::set<Chord> chords;
    const auto collect = [&](const ContextGraph& graph, const BindingMap& values)
    {
        for (const auto& row : values)
            for (const auto& binding : row.second)
                if (graph.IsWithin(context, binding.Context)) chords.insert(binding.Key);
    };
    collect(beforeCatalog.Graph(), before.Effective); collect(beforeCatalog.Graph(), before.Retired);
    collect(afterCatalog.Graph(), after.Effective); collect(afterCatalog.Graph(), after.Retired);
    for (const auto chord : chords)
    {
        const auto old = before.Resolve(beforeCatalog.Graph(), context, chord);
        const auto current = after.Resolve(afterCatalog.Graph(), context, chord);
        if (old.Kind != current.Kind || old.ActionId != current.ActionId) return false;
    }
    return true;
}

}
