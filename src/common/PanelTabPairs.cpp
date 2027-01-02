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
            if (tab.PairKey == key)
            {
                if (tab.TreeModeCompanion && !tab.ShowFolders)
                    tab.ShowFolders = true;
                tab.PairKey = 0;
                tab.SyncMarker = 0;
                tab.PendingLocation.reset();
                tab.ClearTreeModeClaim();
            }
}

std::uint64_t PanelTabPairs::TakeTreeModeToken()
{
    for (const auto* set : Panels)
        for (const auto& record : set->Records())
            for (const auto token : {record.TreeModeEntry, record.TreeModeReturn, record.ReturnAnchor})
                NextTreeModeToken = (std::max)(NextTreeModeToken, token == UINT64_MAX ? UINT64_MAX : token + 1);
    return NextTreeModeToken == UINT64_MAX ? 0 : NextTreeModeToken++;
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
    const auto entryToken = TakeTreeModeToken(), anchorToken = TakeTreeModeToken();
    if (!entryToken || !anchorToken) return PairResult::Exhausted;
    const FilesTabPreferences before{original->ShowFolders, original->ViewTemplate, original->SortType,
        original->ReverseSort, original->FilterEnabled, original->Filter, original->Primary};
    auto staged = std::array<PanelTabSet, 2>{Panel(0), Panel(1)};
    auto& tree = staged[source.Panel].At(staged[source.Panel].IndexOf(source.Id));
    tree.Role = TabRole::Tree;
    TabRecord files = tree; Ordinary(files); files.ShowFolders = showFolders;
    tree.SortType = 0; tree.ReverseSort = false;
    files.Title.clear(); files.Locked = false; files.SelectedNames.clear();
    auto& opposite = staged[1 - source.Panel];
    if (!opposite.ActiveTab().ReturnAnchor) opposite.ActiveTab().ReturnAnchor = anchorToken;
    const auto returnAnchor = opposite.ActiveTab().ReturnAnchor;
    const auto at = Insert(opposite, std::move(files), opposite.Active() + 1);
    if (at == PanelTabSet::npos) return PairResult::Exhausted;
    PanelTabPairs transaction(staged[0], staged[1]);
    const auto other = transaction.Handle(1 - source.Panel, at);
    const auto result = transaction.Connect(source, other);
    if (result != PairResult::Ok) return result;
    auto& owner = staged[source.Panel].At(staged[source.Panel].IndexOf(source.Id));
    auto& generated = staged[other.Panel].At(staged[other.Panel].IndexOf(other.Id));
    owner.BeforeTree = before; owner.TreeModeEntry = entryToken; owner.TreeModeReturn = returnAnchor;
    owner.TreeModeCompanion = owner.TreeModeCleanup = false;
    generated.BeforeTree.reset(); generated.ReturnAnchor = 0;
    generated.TreeModeEntry = entryToken; generated.TreeModeReturn = 0;
    generated.TreeModeCompanion = generated.TreeModeCleanup = true;
    staged[source.Panel].Activate(staged[source.Panel].IndexOf(source.Id)); opposite.Activate(at);
    Commit(std::move(staged[0]), std::move(staged[1]));
    if (companion) *companion = Handle(1 - source.Panel, at);
    return PairResult::Ok;
}
catch (const std::bad_alloc&) { return PairResult::NoMemory; }

TreeExitPlan PanelTabPairs::PlanTreeExit(TabHandle origin) const
{
    TreeExitPlan plan;
    const auto* record = Resolve(origin);
    if (!record) return plan;
    if (record->Role == TabRole::Tree) plan.Tree = origin;
    else if (record->Role == TabRole::Browser && record->TreeModeCompanion && record->TreeModeEntry)
    {
        const auto peer = Mate(origin);
        const auto* tree = Resolve(peer);
        if (tree && tree->Role == TabRole::Tree && tree->TreeModeEntry == record->TreeModeEntry && !tree->TreeModeCompanion)
            plan.Tree = peer;
    }
    if (!plan.Tree) return plan;
    const auto* tree = Resolve(plan.Tree);
    const auto peer = Mate(plan.Tree);
    const auto* files = Resolve(peer);
    if (!tree->TreeModeEntry || !tree->BeforeTree || !files || !files->TreeModeCompanion || files->TreeModeEntry != tree->TreeModeEntry || files->Role != TabRole::Browser)
        return plan;
    size_t owners = 0;
    for (const auto* set : Panels) for (const auto& tab : set->Records()) if (tab.TreeModeEntry == tree->TreeModeEntry) ++owners;
    if (owners != 2) return plan;
    plan.Companion = peer;
    plan.CleanupCompanion = files->TreeModeCleanup && files->Kind == LocationKind::Disk && CanClose(peer) == PairResult::Ok;
    if (tree->TreeModeReturn)
    {
        size_t matches = 0;
        for (int side = 0; side != 2; ++side)
            for (size_t i = 0; i < Panel(side).Count(); ++i)
                if (Panel(side).At(i).ReturnAnchor == tree->TreeModeReturn)
                {
                    ++matches;
                    if (side == peer.Panel && Panel(side).At(i).Id != peer.Id) plan.ReturnTab = Handle(side, i);
                }
        if (matches > 1 || (matches == 1 && !plan.ReturnTab)) { plan.ReturnTab = {}; plan.CleanupCompanion = false; }
    }
    return plan;
}

PairResult PanelTabPairs::LeaveTree(TabHandle source)
try
{
    const auto* record = Resolve(source);
    if (!record) return PairResult::NotFound;
    if (record->Role != TabRole::Tree) return PairResult::Unsupported;
    auto staged = std::array<PanelTabSet, 2>{Panel(0), Panel(1)};
    PanelTabPairs transaction(staged[0], staged[1]);
    transaction.Unlink(source);
    auto& changed = staged[source.Panel].At(staged[source.Panel].IndexOf(source.Id));
    if (changed.BeforeTree)
    {
        const auto& before = *changed.BeforeTree;
        changed.ShowFolders = before.ShowFolders; changed.ViewTemplate = before.ViewTemplate;
        changed.SortType = before.SortType; changed.ReverseSort = before.ReverseSort;
        changed.FilterEnabled = before.FilterEnabled; changed.Filter = before.Filter;
        if (before.Folder != changed.Primary) { changed.SelectedNames.clear(); changed.FocusedName.clear(); changed.TopIndex = 0; }
    }
    changed.BeforeTree.reset(); changed.ClearTreeModeClaim();
    Ordinary(changed);
    Commit(std::move(staged[0]), std::move(staged[1]));
    return PairResult::Ok;
}
catch (const std::bad_alloc&) { return PairResult::NoMemory; }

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
    copy.ClearCopiedTreeIdentity();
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
    std::map<std::uint64_t, std::vector<TabHandle>> entries, anchors;
    for (int side = 0; side != 2; ++side)
        for (size_t i = 0; i < Panel(side).Count(); ++i)
        {
            auto& tab = Panel(side).At(i);
            if (!sameGeneration) { tab.ClearCopiedTreeIdentity(); continue; }
            if (tab.TreeModeEntry) entries[tab.TreeModeEntry].push_back(Handle(side, i));
            if (tab.ReturnAnchor) anchors[tab.ReturnAnchor].push_back(Handle(side, i));
        }
    for (const auto& item : entries)
    {
        const auto& ends = item.second;
        bool valid = ends.size() == 2;
        if (valid)
        {
            const auto* a = Resolve(ends[0]); const auto* b = Resolve(ends[1]);
            if (a->Role != TabRole::Tree) std::swap(a, b);
            valid = ends[0].Panel != ends[1].Panel && a->Role == TabRole::Tree && !a->TreeModeCompanion && !a->TreeModeCleanup &&
                    a->TreeModeReturn && a->BeforeTree && b->Role == TabRole::Browser && b->TreeModeCompanion &&
                    !b->TreeModeReturn && a->PairKey && a->PairKey == b->PairKey;
        }
        if (!valid || anchors.count(item.first))
            for (const auto end : ends) Panel(end.Panel).At(Panel(end.Panel).IndexOf(end.Id)).ClearTreeModeClaim();
    }
    for (const auto& item : anchors)
        if (item.second.size() != 1 || entries.count(item.first))
        {
            for (const auto end : item.second) Panel(end.Panel).At(Panel(end.Panel).IndexOf(end.Id)).ReturnAnchor = 0;
            for (auto* set : Panels)
                for (auto& tab : set->Tabs)
                    if (tab.TreeModeReturn == item.first)
                    {
                        const auto peer = Mate(Handle(set == Panels[0] ? 0 : 1, set->IndexOf(tab.Id)));
                        if (peer) Panel(peer.Panel).At(Panel(peer.Panel).IndexOf(peer.Id)).AdoptTreeCompanion();
                        tab.TreeModeReturn = 0;
                    }
        }
    return PairResult::Ok;
}
catch (const std::bad_alloc&) { return PairResult::NoMemory; }
}
