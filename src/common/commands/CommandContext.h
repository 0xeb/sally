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
class ContextGraph
{
public:
    bool Add(const std::wstring& id, const std::wstring& parent = {});
    bool Contains(const std::wstring& id) const;
    bool IsWithin(const std::wstring& child, const std::wstring& ancestor) const;
    bool Overlaps(const std::wstring& a, const std::wstring& b) const;
    std::vector<std::wstring> Outward(const std::wstring& context) const;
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
    std::map<std::wstring, std::size_t> Parents;
    std::vector<Node> Nodes;
};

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
    std::uint16_t InputModifiers = 0;
    std::wstring Context;
    std::shared_ptr<const Origin> ContinuationTarget;
    std::uint64_t TargetFingerprint = 0;
    bool operator==(const Origin& other) const;
    bool operator!=(const Origin& other) const { return !(*this == other); }
};
bool SameFocusDestination(const Origin& captured, const Origin& current);
bool SameTargetAfterPanelRefresh(const Origin& captured, const Origin& current, std::uint64_t currentFingerprint);

}
