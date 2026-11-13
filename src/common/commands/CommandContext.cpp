// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CommandContext.h"

namespace sally::commands
{
bool ContextGraph::Add(const std::wstring& id, const std::wstring& parent)
{
    if (id.empty() || Contains(id) || (!parent.empty() && !Contains(parent)))
        return false;
    Node node;
    node.Id = id;
    if (!parent.empty())
    {
        node.Parent = Parents.at(parent);
        node.Depth = Nodes[node.Parent].Depth + 1;
        node.Ancestors.push_back(node.Parent);
        for (std::size_t level = 1; ; ++level)
        {
            const auto previous = node.Ancestors[level - 1];
            if (Nodes[previous].Ancestors.size() < level)
                break;
            node.Ancestors.push_back(Nodes[previous].Ancestors[level - 1]);
        }
    }
    Nodes.push_back(std::move(node));
    try
    {
        Parents.emplace(id, Nodes.size() - 1);
    }
    catch (...)
    {
        Nodes.pop_back();
        throw;
    }
    return true;
}

bool ContextGraph::Contains(const std::wstring& id) const
{
    return Parents.find(id) != Parents.end();
}

bool ContextGraph::IsWithin(const std::wstring& child, const std::wstring& ancestor) const
{
    const auto childNode = Parents.find(child);
    const auto ancestorNode = Parents.find(ancestor);
    if (childNode == Parents.end() || ancestorNode == Parents.end())
        return false;
    auto index = childNode->second;
    const auto target = ancestorNode->second;
    if (Nodes[index].Depth < Nodes[target].Depth)
        return false;
    auto difference = Nodes[index].Depth - Nodes[target].Depth;
    for (std::size_t level = 0; difference; ++level, difference >>= 1)
        if (difference & 1)
            index = Nodes[index].Ancestors[level];
    return index == target;
}

bool ContextGraph::Overlaps(const std::wstring& a, const std::wstring& b) const
{
    return IsWithin(a, b) || IsWithin(b, a);
}

std::vector<std::wstring> ContextGraph::Outward(const std::wstring& context) const
{
    std::vector<std::wstring> result;
    const auto found = Parents.find(context);
    if (found != Parents.end())
        for (auto index = found->second; index != NoParent; index = Nodes[index].Parent)
            result.push_back(Nodes[index].Id);
    return result;
}

std::map<std::wstring, std::pair<std::size_t, std::size_t>> ContextGraph::SubtreeIntervals() const
{
    std::vector<std::vector<std::size_t>> children(Nodes.size());
    std::vector<std::pair<std::size_t, bool>> stack;
    for (std::size_t i = 0; i < Nodes.size(); ++i)
        if (Nodes[i].Parent == NoParent)
            stack.emplace_back(i, false);
        else
            children[Nodes[i].Parent].push_back(i);
    std::map<std::wstring, std::pair<std::size_t, std::size_t>> result;
    std::size_t next = 0;
    while (!stack.empty())
    {
        const auto entry = stack.back();
        stack.pop_back();
        if (entry.second)
            result.at(Nodes[entry.first].Id).second = next;
        else
        {
            result.emplace(Nodes[entry.first].Id, std::make_pair(next++, 0));
            stack.emplace_back(entry.first, true);
            for (const auto child : children[entry.first])
                stack.emplace_back(child, false);
        }
    }
    return result;
}

bool SameTargetAfterPanelRefresh(const Origin& captured, const Origin& current, std::uint64_t currentFingerprint)
{
    if (captured.TargetFingerprint == 0 || captured.TargetFingerprint != currentFingerprint)
        return false;
    Origin refreshed = captured;
    refreshed.StateGeneration = current.StateGeneration;
    refreshed.OtherStateGeneration = current.OtherStateGeneration;
    return refreshed == current;
}

bool Origin::operator==(const Origin& other) const
{
    return Endpoint == other.Endpoint && EndpointGeneration == other.EndpointGeneration &&
           CatalogueGeneration == other.CatalogueGeneration &&
           BindingGeneration == other.BindingGeneration &&
           ProviderConnection == other.ProviderConnection && ProviderGeneration == other.ProviderGeneration &&
           ProviderState == other.ProviderState &&
           Panel == other.Panel && Tab == other.Tab && StateGeneration == other.StateGeneration &&
           OtherPanel == other.OtherPanel && OtherTab == other.OtherTab &&
           OtherStateGeneration == other.OtherStateGeneration && ContextGeneration == other.ContextGeneration &&
           FocusWindow == other.FocusWindow && FocusGeneration == other.FocusGeneration &&
           Source == other.Source && InputModifiers == other.InputModifiers &&
           Context == other.Context && ContinuationTarget == other.ContinuationTarget;
}
bool SameFocusDestination(const Origin& captured, const Origin& current)
{
    if (!captured.Endpoint || !captured.FocusWindow || !captured.FocusGeneration) return false;
    auto destination = current;
    destination.StateGeneration = captured.StateGeneration;
    destination.OtherStateGeneration = captured.OtherStateGeneration;
    return captured == destination;
}

}
