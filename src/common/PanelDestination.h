// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <functional>
#include "PanelTabs.h"

namespace sally::tabs
{
// Saved values: append policies without renumbering existing profiles.
enum class DestinationPolicy : int
{
    RememberOrdinary = 0,
    AskWhenPaired = 1,
    NearestOrdinary = 2,
    LastSuccessful = 3,
    FixedFolder = 4,
};

inline int NormalizeDestinationPolicy(int value)
{
    return value >= 0 && value <= 4 ? value : 0;
}

// Syntax only; configuration must not connect to/probe a remote folder.
inline bool IsAbsoluteDestinationFolder(const std::wstring& path)
{
    const auto slash = [](wchar_t ch) { return ch == L'\\' || ch == L'/'; };
    if (path.size() >= 3 && ((path[0] >= L'A' && path[0] <= L'Z') || (path[0] >= L'a' && path[0] <= L'z')) &&
        path[1] == L':' && slash(path[2])) return true;
    if (path.size() < 5 || !slash(path[0]) || !slash(path[1])) return false;
    const auto server = path.find_first_of(L"\\/", 2);
    return server != std::wstring::npos && server > 2 && server + 1 < path.size() && !slash(path[server + 1]);
}

inline constexpr unsigned DestinationKind(LocationKind kind) { return 1u << static_cast<unsigned>(kind); }
inline constexpr unsigned AllDestinationKinds = 7;

struct DestinationChoice
{
    std::optional<PanelLocation> Location;
    std::uint32_t TabId = 0; // Zero for history/fixed; callers own the copied location, never a record pointer.
};

// The native adapter chooses the opposite panel BEFORE calling. No I/O or activation.
inline DestinationChoice ResolveDestination(const PanelTabSet& opposite, DestinationPolicy policy,
    const std::wstring& fixed, const std::wstring& family, unsigned supported = AllDestinationKinds,
    const std::function<bool(const PanelLocation&)>& eligible = {}, std::uint32_t excludedTab = 0,
    const std::function<bool(std::uint32_t)>& availableTab = {})
{
    const auto ordinary = [&](std::size_t at) -> DestinationChoice {
        if (at == PanelTabSet::npos || at >= opposite.Count()) return {};
        const auto& tab = opposite.At(at);
        if (tab.Id == excludedTab || tab.Role != TabRole::Browser || tab.Primary.empty() || !(supported & DestinationKind(tab.Kind))) return {};
        if (availableTab && !availableTab(tab.Id)) return {};
        PanelLocation location{tab.Kind, tab.Primary, tab.Secondary};
        if (eligible && !eligible(location)) return {};
        return {std::move(location), tab.Id};
    };
    auto result = ordinary(opposite.Active());
    if (result.Location) return result;
    if (policy == DestinationPolicy::FixedFolder)
    {
        if ((supported & DestinationKind(LocationKind::Disk)) && IsAbsoluteDestinationFolder(fixed))
        {
            PanelLocation location{LocationKind::Disk, fixed, {}};
            if (!eligible || eligible(location)) return {std::move(location), 0};
        }
        return {};
    }
    if (policy == DestinationPolicy::LastSuccessful)
    {
        const auto location = opposite.SuccessfulDestination(family);
        return location && (supported & DestinationKind(location->Kind)) && (!eligible || eligible(*location)) ? DestinationChoice{location, 0} : DestinationChoice{};
    }
    if (policy == DestinationPolicy::NearestOrdinary)
    {
        for (auto at = opposite.Active(); at > 0;)
            if ((result = ordinary(--at)).Location) return result;
        for (auto at = opposite.Active() + 1; at < opposite.Count(); ++at)
            if ((result = ordinary(at)).Location) return result;
        return {};
    }
    if (policy != DestinationPolicy::RememberOrdinary) return {};
    for (const auto id : opposite.OrdinaryRecency())
        if ((result = ordinary(opposite.IndexOf(id))).Location) return result;
    return {};
}
}
