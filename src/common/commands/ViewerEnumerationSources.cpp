// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ViewerEnumerationSources.h"
#include <limits>
#include <utility>
namespace sally::commands
{
ViewerEnumerationSources::Mutation::Mutation(ViewerEnumerationSources* owner, std::shared_ptr<Source> target)
    : Owner(owner), Target(std::move(target)) {}
ViewerEnumerationSources::Mutation::Mutation(Mutation&& other) noexcept
    : Owner(std::exchange(other.Owner, nullptr)), Target(std::move(other.Target)) {}
ViewerEnumerationSources::Mutation::~Mutation() { if (Owner) Owner->End(Target); }
std::uint64_t ViewerEnumerationSources::Next()
{
    if (NextGeneration == (std::numeric_limits<std::uint64_t>::max)()) return NextGeneration;
    return NextGeneration++;
}
void ViewerEnumerationSources::RemoveLocked(std::uintptr_t window)
{
    const auto found = Windows.find(window);
    if (found == Windows.end()) return;
    const auto source = Sources.find(found->second->Id);
    if (source != Sources.end() && source->second == found->second) Sources.erase(source);
    found->second->Alive = false;
    Windows.erase(found);
}
bool ViewerEnumerationSources::Register(std::uintptr_t window, int source) noexcept
{
    if (!window || source < 0) return false;
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Windows.find(window);
        std::shared_ptr<Source> row;
        if (found != Windows.end())
        {
            row = found->second;
            const auto old = Sources.find(row->Id);
            if (old != Sources.end() && old->second == row) Sources.erase(old);
            row->Generation = Next(); // preserve in-progress scopes across a same-window source replacement
        }
        if (Sources.count(source) || NextGeneration == (std::numeric_limits<std::uint64_t>::max)())
        { RemoveLocked(window); return false; }
        if (!row) row = std::make_shared<Source>(Source{source, Next()});
        row->Id = source;
        Sources.emplace(source, row);
        try { if (found == Windows.end()) Windows.emplace(window, row); }
        catch (...) { Sources.erase(source); throw; }
        return true;
    }
    catch (...)
    {
        Remove(window); // no old epoch may survive a partially failed registration
        return false;
    }
}
void ViewerEnumerationSources::Remove(std::uintptr_t window) noexcept
{
    try { std::lock_guard<std::mutex> lock(Mutex); RemoveLocked(window); } catch (...) {}
}
void ViewerEnumerationSources::Invalidate(std::uintptr_t window) noexcept
{
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Windows.find(window);
        if (found != Windows.end()) found->second->Generation = Next();
    }
    catch (...) {}
}
ViewerEnumerationSources::Mutation ViewerEnumerationSources::Begin(std::uintptr_t window) noexcept
{
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Windows.find(window);
        if (found == Windows.end()) return {};
        auto& row = *found->second;
        if (row.Active == (std::numeric_limits<unsigned>::max)())
        { row.Generation = (std::numeric_limits<std::uint64_t>::max)(); return {}; }
        ++row.Active; row.Generation = Next();
        return Mutation(this, found->second);
    }
    catch (...) { return {}; }
}
void ViewerEnumerationSources::End(const std::shared_ptr<Source>& source) noexcept
{
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (source && source->Active)
        {
            --source->Active;
            if (source->Alive) source->Generation = Next();
        }
    }
    catch (...) {}
}
std::uint64_t ViewerEnumerationSources::Read(int source) const noexcept
{
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Sources.find(source);
        return found == Sources.end() ? 0 : found->second->Active ?
            (std::numeric_limits<std::uint64_t>::max)() : found->second->Generation;
    }
    catch (...) { return (std::numeric_limits<std::uint64_t>::max)(); }
}
ViewerEnumerationSources& ViewerSources()
{
    static ViewerEnumerationSources sources;
    return sources;
}
}
