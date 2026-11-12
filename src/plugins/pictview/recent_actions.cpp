// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include <windows.h>
#include "../shared/actions/StableActionId.h"
#include "recent_actions.h"
#include "pictview.rh2"
#include <array>
#include <limits>
#include <set>

namespace pictview
{
namespace
{
constexpr wchar_t Hex[] = L"0123456789abcdef";
SallyActionTextV1 Text(const std::wstring& text)
{
    return {reinterpret_cast<const std::uint16_t*>(text.data()), static_cast<std::uint32_t>(text.size()), 0};
}
}

bool HashRecentPath(const std::wstring& path, std::wstring& digest)
{
    return sally::plugin_actions::HashUtf16ActionIdentity(path, digest);
}

std::wstring DisplayRecentPath(const std::wstring& path)
{
    std::wstring label;
    for (std::size_t i = 0; i < path.size(); ++i)
    {
        const auto unit = static_cast<std::uint16_t>(path[i]);
        if (unit >= 0xd800 && unit <= 0xdbff && i + 1 < path.size() && path[i + 1] >= 0xdc00 && path[i + 1] <= 0xdfff)
        {
            label += path[i++];
            label += path[i];
        }
        else if (unit < 32 || (unit >= 0xd800 && unit <= 0xdfff))
        {
            label += L"\\u";
            for (int shift = 12; shift >= 0; shift -= 4) label += Hex[(unit >> shift) & 15];
        }
        else label += path[i];
    }
    return label;
}

const RecentAction* RecentActionSnapshot::Find(std::uint64_t adapter) const
{
    for (const auto& action : Actions) if (action.Adapter == adapter) return &action;
    return nullptr;
}
const RecentAction* RecentActionSnapshot::Find(RecentActionKind kind, const std::wstring& path) const
{
    for (const auto& action : Actions) if (action.Kind == kind && action.Path == path) return &action;
    return nullptr;
}
RecentActionCatalog::RecentActionCatalog(Hasher hasher)
    : Hash(std::move(hasher)), Current(std::make_shared<RecentActionSnapshot>()) {}

std::shared_ptr<const RecentActionSnapshot> RecentActionCatalog::Read() const
{
    std::lock_guard<std::mutex> lock(Mutex);
    return Current;
}
std::shared_ptr<const RecentActionSnapshot> RecentActionCatalog::Replace(const std::vector<RecentActionInput>& input)
{
    std::lock_guard<std::mutex> lock(Mutex);
    if (input == Current->Input) return Current;
    if (Current->Generation == (std::numeric_limits<std::uint64_t>::max)()) return {};
    auto candidate = std::make_shared<RecentActionSnapshot>();
    candidate->Generation = Current->Generation + 1;
    candidate->Input = input;
    std::map<std::wstring, KnownAction> added;
    auto next = NextAdapter;
    std::map<std::wstring, std::wstring> paths;
    for (const auto& item : input)
    {
        if (item.Path.empty()) continue;
        if (item.Path.find(L'\0') != std::wstring::npos) return {};
        std::wstring digest;
        if (!Hash(item.Path, digest) || digest.size() != 64 || digest.find_first_not_of(Hex) != std::wstring::npos) return {};
        const auto id = std::wstring(item.Kind == RecentActionKind::File ? L"recent.file." : L"recent.directory.") + digest;
        const auto inserted = paths.emplace(id, item.Path);
        if (!inserted.second)
        {
            if (inserted.first->second != item.Path) return {}; // no ambiguous digest alias
            continue;
        }
        const auto known = KnownAdapters.find(id);
        std::uint64_t adapter = 0;
        if (known == KnownAdapters.end())
        {
            if (next == (std::numeric_limits<std::uint64_t>::max)()) return {};
            adapter = added.emplace(id, KnownAction{item.Kind, item.Path, next++}).first->second.Adapter;
        }
        else
        {
            if (known->second.Kind != item.Kind || known->second.Path != item.Path) return {};
            adapter = known->second.Adapter;
        }
        std::wstring label;
        for (const auto unit : DisplayRecentPath(item.Path))
        {
            label += unit;
            if (unit == L'&') label += L'&'; // host labels use mnemonic markup
        }
        candidate->Actions.push_back({item.Kind, id, item.Path, std::move(label), adapter});
    }
    KnownAdapters.merge(added); // all allocating/validation work finished first
    NextAdapter = next;
    Current = std::move(candidate);
    return Current;
}

RecentActionDescriptors::RecentActionDescriptors(std::shared_ptr<const RecentActionSnapshot> snapshot,
    std::wstring fileAlias, std::wstring directoryAlias)
    : Snapshot(std::move(snapshot)), Context{reinterpret_cast<const std::uint16_t*>(L"viewer"), 6, 0},
      AliasValues{std::move(fileAlias), std::move(directoryAlias)}, Aliases{Text(AliasValues[0]), Text(AliasValues[1])}
{
    Rows.resize(Snapshot->Actions.size());
    Pointers.reserve(Rows.size());
    for (std::size_t i = 0; i < Rows.size(); ++i)
    {
        const auto& action = Snapshot->Actions[i];
        auto& row = Rows[i];
        row.Size = sizeof(row); row.Version = SALLY_ACTIONS_ABI_V1;
        row.Id = Text(action.Id); row.Adapter = action.Adapter;
        row.Label = Text(action.Label);
        row.CategoryResource = action.Kind == RecentActionKind::File ? IDS_MENU_FILE_FILES : IDS_MENU_FILE_DIRS;
        row.Contexts = &Context; row.ContextCount = 1;
        const auto alias = action.Kind == RecentActionKind::File ? 0u : 1u;
        if (!AliasValues[alias].empty()) { row.Aliases = &Aliases[alias]; row.AliasCount = 1; }
        Pointers.push_back(&row);
    }
}

bool RecentActionPublisher::Synchronize(const SallyActionHostV1& host, std::uint64_t connection,
    std::uint64_t endpoint, std::shared_ptr<const RecentActionSnapshot> snapshot, bool retryRejected,
    const std::wstring& fileAlias, const std::wstring& directoryAlias) noexcept
{
    if (!snapshot) return false;
    try
    {
        std::vector<std::wstring> ids;
        for (const auto& action : snapshot->Actions) ids.push_back(action.Id);
        return Publisher.Synchronize(host, connection, endpoint, snapshot->Generation, L"viewer", ids, [&] {
            RecentActionDescriptors descriptors(snapshot, fileAlias, directoryAlias);
            return host.ReplaceDynamicActions(connection, descriptors.Data(), descriptors.Count());
        }, retryRejected);
    }
    catch (...) { return false; }
}

}
