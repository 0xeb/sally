// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "PanelTabPairs.h"
#include <algorithm>
#include <map>
#include <new>

namespace sally::tabs
{
PanelTabPairs::PanelTabPairs(PanelTabSet& first, PanelTabSet& second) : Panels{&first, &second} {}

TabHandle PanelTabPairs::Handle(int panel, std::size_t index) const
{
    if (panel < 0 || panel > 1 || index >= Panel(panel).Count()) return {};
    const auto& tab = Panel(panel).At(index);
    return {panel, tab.Id, tab.Lifetime};
}

const TabRecord* PanelTabPairs::Resolve(TabHandle handle) const
{
    if (!handle) return nullptr;
    const auto at = Panel(handle.Panel).IndexOf(handle.Id);
    return at != PanelTabSet::npos && Panel(handle.Panel).At(at).Lifetime == handle.Lifetime ? &Panel(handle.Panel).At(at) : nullptr;
}

TabHandle PanelTabPairs::Mate(TabHandle handle) const
{
    const auto* tab = Resolve(handle);
    if (!tab || !tab->PairKey) return {};
    const auto& opposite = Panel(1 - handle.Panel);
    for (std::size_t i = 0; i < opposite.Count(); ++i)
        if (opposite.At(i).PairKey == tab->PairKey) return Handle(1 - handle.Panel, i);
    return {};
}

std::size_t PanelTabPairs::IndependentCount(int panel) const { return Panel(panel).Count(); }

std::array<bool, 2> PanelTabPairs::SetTreeFilesShowFolders(bool showFolders)
{
    std::array<bool, 2> activeChanged{};
    for (int side = 0; side != 2; ++side)
        for (std::size_t index = 0; index < Panel(side).Count(); ++index)
        {
            auto& tab = Panel(side).At(index);
            const auto* peer = Resolve(Mate(Handle(side, index)));
            if (tab.Role != TabRole::Browser || !peer || peer->Role != TabRole::Tree || tab.ShowFolders == showFolders) continue;
            tab.ShowFolders = showFolders;
            if (index == Panel(side).Active()) activeChanged[side] = true;
        }
    return activeChanged;
}

PairResult PanelTabPairs::CanClose(TabHandle handle) const
{
    const auto* tab = Resolve(handle);
    if (!tab) return PairResult::NotFound;
    if (tab->Locked) return PairResult::Locked;
    return Panel(handle.Panel).Count() > 1 ? PairResult::Ok : PairResult::LastIndependent;
}

std::size_t PanelTabPairs::Insert(PanelTabSet& set, TabRecord record, std::size_t at)
{
    record.Id = set.TakeId();
    if (!record.Id) return PanelTabSet::npos;
    record.Lifetime = record.Id;
    at = (std::min)(at, set.Count());
    set.Tabs.insert(set.Tabs.begin() + at, std::move(record));
    if (at <= set.ActiveIndex) ++set.ActiveIndex;
    return at;
}

void PanelTabPairs::Remove(PanelTabSet& set, std::size_t at)
{
    set.Tabs.erase(set.Tabs.begin() + at);
    if (at < set.ActiveIndex) --set.ActiveIndex;
    else if (set.ActiveIndex >= set.Count()) set.ActiveIndex = set.Count() - 1;
}

void PanelTabPairs::Ordinary(TabRecord& tab)
{
    tab.Role = TabRole::Browser;
    tab.ExpandedFolders.clear(); tab.TreeTopFolder.clear();
}

void PanelTabPairs::Commit(PanelTabSet&& first, PanelTabSet&& second)
{
    *Panels[0] = std::move(first); *Panels[1] = std::move(second);
}

void PanelTabPairs::Unlink(TabHandle endpoint)
{
    const auto* source = Resolve(endpoint);
    if (!source || !source->PairKey) return;
    const auto key = source->PairKey;
    for (auto* set : Panels)
        for (auto& tab : set->Tabs)
            if (tab.PairKey == key) { tab.PairKey = 0; tab.SyncMarker = 0; tab.PendingLocation.reset(); }
}

PairResult PanelTabPairs::Connect(TabHandle first, TabHandle chosen, unsigned marker)
try
{
    const auto* a = Resolve(first); const auto* b = Resolve(chosen);
    if (!a || !b) return PairResult::NotFound;
    if (first.Panel == chosen.Panel || (a->Role == TabRole::Tree && b->Role == TabRole::Tree)) return PairResult::Unsupported;
    if (Mate(first).Id == chosen.Id && Mate(first).Panel == chosen.Panel) return PairResult::Ok;
    for (const auto* set : Panels)
        for (const auto& tab : set->Tabs)
            NextKey = (std::max)(NextKey, tab.PairKey == UINT64_MAX ? UINT64_MAX : tab.PairKey + 1);
    if (NextKey == UINT64_MAX) return PairResult::Exhausted;
    auto staged = std::array<PanelTabSet, 2>{Panel(0), Panel(1)};
    PanelTabPairs transaction(staged[0], staged[1]);
    transaction.Unlink(first); transaction.Unlink(chosen);
    auto& source = staged[first.Panel].At(staged[first.Panel].IndexOf(first.Id));
    auto& target = staged[chosen.Panel].At(staged[chosen.Panel].IndexOf(chosen.Id));
    bool used[33]{};
    for (const auto& set : staged) for (const auto& tab : set.Records()) if (tab.SyncMarker <= 32) used[tab.SyncMarker] = true;
    if (!marker || marker > 32 || used[marker]) for (marker = 1; marker <= 32 && used[marker]; ++marker) {}
    if (marker > 32) return PairResult::Full;
    source.PairKey = target.PairKey = NextKey++;
    source.SyncMarker = target.SyncMarker = marker;
    Commit(std::move(staged[0]), std::move(staged[1]));
    return PairResult::Ok;
}
catch (const std::bad_alloc&) { return PairResult::NoMemory; }

PairResult PanelTabPairs::Convert(TabHandle source, TabHandle* companion, bool showFolders)
try
{
    const auto* original = Resolve(source);
    if (!original) return PairResult::NotFound;
    if (original->Role != TabRole::Browser || original->Kind != LocationKind::Disk) return PairResult::Unsupported;
    if (Panel(1 - source.Panel).IsFull()) return PairResult::Full;
    auto staged = std::array<PanelTabSet, 2>{Panel(0), Panel(1)};
    auto& tree = staged[source.Panel].At(staged[source.Panel].IndexOf(source.Id));
    tree.Role = TabRole::Tree;
    TabRecord files = tree; Ordinary(files); files.ShowFolders = showFolders;
    // A new Tree starts in name order; its independent Files peer keeps the
    // source tab's ordinary sort. Both subsequently persist through TabRecord.
    tree.SortType = 0; tree.ReverseSort = false;
    files.Title.clear(); files.Locked = false; files.SelectedNames.clear();
    auto& opposite = staged[1 - source.Panel];
    const auto at = Insert(opposite, std::move(files), opposite.Active() + 1);
    if (at == PanelTabSet::npos) return PairResult::Exhausted;
    PanelTabPairs transaction(staged[0], staged[1]);
    const auto other = transaction.Handle(1 - source.Panel, at);
    const auto result = transaction.Connect(source, other);
    if (result != PairResult::Ok) return result;
    staged[source.Panel].Activate(staged[source.Panel].IndexOf(source.Id)); opposite.Activate(at);
    Commit(std::move(staged[0]), std::move(staged[1]));
    if (companion) *companion = Handle(1 - source.Panel, at);
    return PairResult::Ok;
}
catch (const std::bad_alloc&) { return PairResult::NoMemory; }

PairResult PanelTabPairs::LeaveTree(TabHandle source)
{
    const auto* record = Resolve(source);
    if (!record) return PairResult::NotFound;
    Ordinary(Panel(source.Panel).At(Panel(source.Panel).IndexOf(source.Id)));
    return PairResult::Ok;
}

PairResult PanelTabPairs::Activate(TabHandle source)
{
    if (!Resolve(source)) return PairResult::NotFound;
    Panel(source.Panel).Activate(Panel(source.Panel).IndexOf(source.Id));
    return PairResult::Ok;
}

PairResult PanelTabPairs::Duplicate(TabHandle source, TabHandle* duplicate)
try
{
    const auto* record = Resolve(source);
    if (!record) return PairResult::NotFound;
    if (Panel(source.Panel).IsFull()) return PairResult::Full;
    auto staged = Panel(source.Panel);
    auto copy = *record; copy.PairKey = 0; copy.SyncMarker = 0; copy.PendingLocation.reset(); copy.Locked = false;
    const auto at = Insert(staged, std::move(copy), staged.IndexOf(source.Id) + 1);
    if (at == PanelTabSet::npos) return PairResult::Exhausted;
    staged.Activate(at); Panel(source.Panel) = std::move(staged);
    if (duplicate) *duplicate = Handle(source.Panel, at);
    return PairResult::Ok;
}
catch (const std::bad_alloc&) { return PairResult::NoMemory; }

PairResult PanelTabPairs::Close(TabHandle source)
try
{
    const auto allowed = CanClose(source); if (allowed != PairResult::Ok) return allowed;
    auto first = *Panels[0]; auto second = *Panels[1];
    PanelTabPairs staged(first, second);
    staged.Unlink(source);
    if (staged.Panel(source.Panel).Close(staged.Panel(source.Panel).IndexOf(source.Id)) != PanelTabSet::CloseResult::Closed)
        return PairResult::NotFound;
    *Panels[0] = std::move(first); *Panels[1] = std::move(second);
    return PairResult::Ok;
}
catch (const std::bad_alloc&) { return PairResult::NoMemory; }

PairResult PanelTabPairs::Reopen(int side, TabHandle* reopened)
{
    if (side < 0 || side > 1) return PairResult::NotFound;
    if (Panel(side).IsFull()) return PairResult::Full;
    const auto at = Panel(side).ReopenClosed();
    if (at == PanelTabSet::npos) return PairResult::NotFound;
    Panel(side).Activate(at);
    if (reopened) *reopened = Handle(side, at);
    return PairResult::Ok;
}

PairResult PanelTabPairs::ValidateRestoredPairs(bool sameGeneration)
try
{
    std::map<std::uint64_t, std::vector<TabHandle>> links;
    for (int side = 0; side < 2; ++side)
        for (std::size_t i = 0; i < Panel(side).Count(); ++i)
        {
            auto& tab = Panel(side).At(i);
            if (tab.Role == TabRole::OwnedFiles) { tab.Role = TabRole::Browser; tab.ShowFolders = false; }
            if (tab.PairKey) links[tab.PairKey].push_back(Handle(side, i));
        }
    bool used[33]{};
    for (const auto& item : links)
    {
        const auto& ends = item.second;
        if (!sameGeneration || ends.size() != 2 || ends[0].Panel == ends[1].Panel ||
            (Resolve(ends[0])->Role == TabRole::Tree && Resolve(ends[1])->Role == TabRole::Tree) ||
            (ends.size() == 2 && (Resolve(ends[0])->DecodedSchema != Resolve(ends[1])->DecodedSchema ||
                (Resolve(ends[0])->DecodedSchema == 1 &&
                    !((Resolve(ends[0])->LegacyRole == 1 && Resolve(ends[1])->LegacyRole == 2) ||
                      (Resolve(ends[0])->LegacyRole == 2 && Resolve(ends[1])->LegacyRole == 1))))))
        { for (auto end : ends) Unlink(end); continue; }
        unsigned marker = Resolve(ends[0])->SyncMarker;
        if (!marker || marker > 32 || used[marker]) for (marker = 1; marker <= 32 && used[marker]; ++marker) {}
        if (marker > 32) return PairResult::Full;
        used[marker] = true;
        for (auto end : ends) Panel(end.Panel).At(Panel(end.Panel).IndexOf(end.Id)).SyncMarker = marker;
    }
    return PairResult::Ok;
}
catch (const std::bad_alloc&) { return PairResult::NoMemory; }
}
