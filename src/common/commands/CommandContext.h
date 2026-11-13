// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <cstddef>
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sally::commands
{
// Contexts form a tree. A binding in a parent is visible in its descendants;
// siblings can use the same chord. Protected local interactions bypass resolution.
class ContextGraph
{
public:
    bool Add(const std::wstring& id, const std::wstring& parent = {});
    bool Contains(const std::wstring& id) const;
    bool IsWithin(const std::wstring& child, const std::wstring& ancestor) const;
    bool Overlaps(const std::wstring& a, const std::wstring& b) const;
    std::vector<std::wstring> Outward(const std::wstring& context) const;
    // Half-open DFS intervals for immutable catalogue applicability indices.
    std::map<std::wstring, std::pair<std::size_t, std::size_t>> SubtreeIntervals() const;

private:
    static constexpr std::size_t NoParent = static_cast<std::size_t>(-1);
    struct Node
    {
        std::wstring Id;
        std::size_t Parent = NoParent;
        std::size_t Depth = 0;
        std::vector<std::size_t> Ancestors;
    };
    // Numeric indices survive graph copies and vector growth. Binary ancestor
    // jumps bound ancestry queries on untrusted, deeply nested plugin contexts.
    std::map<std::wstring, std::size_t> Parents;
    std::vector<Node> Nodes;
};

// Opaque host identities, never native pointers persisted as configuration. Endpoint
// and panel instances are monotonic identities, so a reused HWND cannot revive a token.
enum class ActionSource : std::uint32_t { Direct, Keyboard, Menu, Toolbar, Palette };

struct Origin
{
    std::uint64_t Endpoint = 0;
    std::uint64_t EndpointGeneration = 0;
    std::uint64_t CatalogueGeneration = 0;
    std::uint64_t BindingGeneration = 0;
    std::uint64_t ProviderConnection = 0;
    std::uint64_t ProviderGeneration = 0;
    std::array<std::uint64_t, 8> ProviderState{};
    std::uint64_t Panel = 0;
    std::uint64_t Tab = 0;
    std::uint64_t StateGeneration = 0;
    std::uint64_t OtherPanel = 0;
    std::uint64_t OtherTab = 0;
    std::uint64_t OtherStateGeneration = 0;
    std::uint64_t ContextGeneration = 0;
    std::uint64_t FocusWindow = 0;
    std::uint64_t FocusGeneration = 0;
    ActionSource Source = ActionSource::Direct;
    std::uint16_t InputModifiers = 0; // captured input parameters, not live window state
    std::wstring Context;
    // Immutable target for an effect on another owner. This is an invocation
    // parameter; that target's owner validates it before delivering the effect.
    // Native core callers use one hop. It never crosses the optional C ABI.
    std::shared_ptr<const Origin> ContinuationTarget;
    // What a menu or palette choice acts on, recorded when it opens: a fingerprint of both panels'
    // paths, focused names and selected names (0 when not recorded). Not part of equality.
    std::uint64_t TargetFingerprint = 0;
    bool operator==(const Origin& other) const;
    bool operator!=(const Origin& other) const { return !(*this == other); }
};
// Input focus can return after panel data refresh. This never authorizes an
// action: dispatch continues to require strict Origin equality, including data.
bool SameFocusDestination(const Origin& captured, const Origin& current);
// A choice made from a menu or the palette is delivered after it opened. A routine folder refresh
// in between advances the panels' data generations without changing what the command acts on.
// True when that is the only difference and the recorded target fingerprint still matches:
// everything else (endpoint, panel, tab, focus, context, catalogue, bindings) must be equal.
bool SameTargetAfterPanelRefresh(const Origin& captured, const Origin& current, std::uint64_t currentFingerprint);

}
