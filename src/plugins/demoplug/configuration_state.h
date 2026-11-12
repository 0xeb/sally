// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#pragma push_macro("new")
#undef new
#include <windows.h>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#pragma pop_macro("new")

namespace sally::demo_actions
{
struct ConfigurationValues
{
    std::wstring Text = L"default";
    int Number = 0, Selection = 1;
    BOOL CheckBox = FALSE;
    int RadioBox = 13;
    BOOL SavePosition = FALSE;
    WINDOWPLACEMENT Placement{};
    DWORD LastPage = 0;
};
// UI-free ownership decisions; registry/dialog calls run outside this lock.
class ConfigurationState
{
public:
    struct Snapshot { ConfigurationValues Values; std::uint64_t Revision = 0, PlacementRevision = 0; };
    Snapshot Read() const
    {
        std::lock_guard<std::mutex> lock(Mutex);
        return {Current, Revision, PlacementRevision};
    }
    bool BeginEdit()
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (Editing || Revision == UINT64_MAX) return false;
        Editing = true; return true;
    }
    void EndEdit()
    {
        std::lock_guard<std::mutex> lock(Mutex);
        Editing = false;
    }
    bool Commit(const Snapshot& draft) { return Publish(draft, true); }
    bool Replace(const Snapshot& loaded) { return Publish(loaded, false); }
    void RememberPage(DWORD page)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        Current.LastPage = page; // navigation survives Cancel, as before
    }
    void RememberPlacement(const WINDOWPLACEMENT& placement)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (Current.SavePosition)
        {
            Current.Placement = placement;
            if (PlacementRevision != UINT64_MAX) ++PlacementRevision;
        }
    }
private:
    bool Publish(const Snapshot& snapshot, bool preservePlacement)
    {
        auto updated = snapshot.Values; // allocation failure cannot mutate Current
        std::lock_guard<std::mutex> lock(Mutex);
        if (Revision == UINT64_MAX || snapshot.Revision != Revision) return false;
        if (!preservePlacement && (PlacementRevision == UINT64_MAX || snapshot.PlacementRevision != PlacementRevision)) return false;
        if (preservePlacement) updated.Placement = Current.Placement;
        updated.LastPage = Current.LastPage;
        std::swap(Current, updated);
        ++Revision;
        return true;
    }
    mutable std::mutex Mutex;
    ConfigurationValues Current;
    std::uint64_t Revision = 1, PlacementRevision = 1;
    bool Editing = false;
};
ConfigurationState& Configuration();
}
