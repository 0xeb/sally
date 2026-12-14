// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "PanelTabs.h"
#include <array>

namespace sally::tabs
{

struct TabHandle
{
    int Panel = -1; // coordinator registration, not visual left/right position
    std::uint32_t Id = 0;
    std::uint64_t Lifetime = 0;
    explicit operator bool() const { return Panel >= 0 && Panel < 2 && Id != 0; }
};

enum class PairResult
{
    Ok,
    NotFound,
    Unsupported,
    Full,
    Owned,
    Locked,
    LastIndependent,
    NoMemory,
    Exhausted,
};

struct TreeExitPlan
{
    TabHandle Tree, Companion, ReturnTab;
    bool CleanupCompanion = false;
    explicit operator bool() const { return static_cast<bool>(Tree); }
};

// Value-only two-panel transactions. Native adapters preflight cancellable host
// transitions before calling these operations; no UI or filesystem work occurs here.
class PanelTabPairs
{
public:
    PanelTabPairs(PanelTabSet& first, PanelTabSet& second);
    PanelTabSet& Panel(int panel) { return *Panels.at(panel); }
    const PanelTabSet& Panel(int panel) const { return *Panels.at(panel); }
    TabHandle Handle(int panel, std::size_t index) const;
    const TabRecord* Resolve(TabHandle handle) const;
    TabHandle Mate(TabHandle handle) const;
    std::size_t IndependentCount(int panel) const;
    PairResult CanClose(TabHandle handle) const;
    PairResult Convert(TabHandle browser, TabHandle* companion = nullptr, bool showFolders = false);
    PairResult Connect(TabHandle first, TabHandle chosen, unsigned marker = 0);
    void Unlink(TabHandle endpoint);
    PairResult LeaveTree(TabHandle owner);
    TreeExitPlan PlanTreeExit(TabHandle origin) const;
    PairResult Activate(TabHandle member);
    PairResult Duplicate(TabHandle source, TabHandle* duplicate = nullptr);
    PairResult Close(TabHandle owner);
    PairResult Reopen(int panel, TabHandle* reopened = nullptr);
    // Apply the configuration choice to existing Files/Tree links, including
    // hidden Files tabs. Return which active Files presentations changed.
    std::array<bool, 2> SetTreeFilesShowFolders(bool showFolders);
    // Both sets have already been decoded. Invalid links detach without deleting
    // tabs or changing their presentation; runtime IDs are assigned by Replace.
    PairResult ValidateRestoredPairs(bool sameSaveGeneration);

private:
    std::array<PanelTabSet*, 2> Panels;
    std::uint64_t NextKey = 1;
    std::uint64_t NextLifetime = 1;
    std::uint64_t NextTreeModeToken = 1;
    std::uint64_t TakeTreeModeToken();
    static std::size_t Insert(PanelTabSet& set, TabRecord record, std::size_t position);
    static void Remove(PanelTabSet& set, std::size_t index);
    static void Ordinary(TabRecord& record);
    void Commit(PanelTabSet&& first, PanelTabSet&& second);
};

} // namespace sally::tabs
