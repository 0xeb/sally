// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CommandCatalog.h"
#include <algorithm>
#include <set>
#include <tuple>

namespace sally::commands
{
namespace
{
bool Covered(const std::vector<std::pair<std::size_t, std::size_t>>& scopes, const std::pair<std::size_t, std::size_t>& interval)
{
    const auto scope = std::upper_bound(scopes.begin(), scopes.end(), interval.first,
        [](std::size_t start, const auto& candidate) { return start < candidate.first; });
    return scope != scopes.begin() && std::prev(scope)->second >= interval.second;
}
}

CommandCatalog::CommandCatalog(ContextGraph contexts) : Contexts(std::move(contexts)), Intervals(Contexts.SubtreeIntervals()) {}

bool Chord::Valid() const
{
    // VK_PACKET, modifier keys and the undefined VK=0xff cannot be single strokes.
    return Key > 0 && Key < 0xff && Key != 0xe7 &&
           Key != 0x10 && Key != 0x11 && Key != 0x12 &&
           !(Key >= 0xa0 && Key <= 0xa5) && (Modifiers & ~15u) == 0;
}

bool Chord::operator==(const Chord& other) const
{
    return Key == other.Key && Modifiers == other.Modifiers;
}

bool Chord::operator<(const Chord& other) const
{
    return std::tie(Key, Modifiers) < std::tie(other.Key, other.Modifiers);
}

bool Binding::operator==(const Binding& other) const
{
    return Context == other.Context && Key == other.Key;
}

bool ValidIdentity(const std::wstring& id)
{
    if (id.empty() || id.front() == L'.' || id.back() == L'.')
        return false;
    bool dot = false;
    for (wchar_t ch : id)
    {
        if (!((ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9') || ch == L'.' || ch == L'-' || ch == L'_'))
            return false;
        if (ch == L'.' && dot)
            return false;
        dot = ch == L'.';
    }
    return true;
}

bool CommandCatalog::Add(Action action)
{
    if (!ValidIdentity(action.Id) || Actions.count(action.Id) || action.Contexts.empty())
        return false;
    std::vector<Interval> scopes;
    for (const auto& context : action.Contexts)
    {
        const auto interval = Intervals.find(context);
        if (interval == Intervals.end())
            return false;
        scopes.push_back(interval->second);
    }
    std::sort(scopes.begin(), scopes.end());
    std::vector<Interval> covered;
    for (const auto scope : scopes)
        if (!covered.empty() && covered.back().second >= scope.first)
            covered.back().second = (std::max)(covered.back().second, scope.second);
        else
            covered.push_back(scope);
    std::set<std::pair<std::wstring, Chord>> defaults;
    for (const auto& binding : action.Defaults)
    {
        const auto interval = Intervals.find(binding.Context);
        if (!binding.Key.Valid() || interval == Intervals.end() || !Covered(covered, interval->second) ||
            !defaults.emplace(binding.Context, binding.Key).second)
            return false;
    }
    const auto id = action.Id;
    Actions.emplace(id, std::move(action));
    try
    {
        Scopes.emplace(id, std::move(covered));
    }
    catch (...)
    {
        Actions.erase(id);
        throw;
    }
    return true;
}

const Action* CommandCatalog::Find(const std::wstring& id) const
{
    const auto it = Actions.find(id);
    return it == Actions.end() ? nullptr : &it->second;
}

bool CommandCatalog::Supports(const Action& action, const std::wstring& context) const
{
    const auto stored = Actions.find(action.Id);
    if (stored != Actions.end() && &stored->second == &action)
    {
        const auto interval = Intervals.find(context);
        return interval != Intervals.end() && Covered(Scopes.at(action.Id), interval->second);
    }
    for (const auto& scope : action.Contexts)
        if (Contexts.IsWithin(context, scope))
            return true;
    return false;
}
}
