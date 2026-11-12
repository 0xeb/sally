// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "encoding_actions.h"
#include "dbviewer.rh2"
#include "../shared/actions/StableActionId.h"
#include <algorithm>
#include <set>
namespace sally::dbviewer
{
namespace
{
SallyActionTextV1 Text(const std::wstring& value)
{
    return {reinterpret_cast<const std::uint16_t*>(value.data()), static_cast<std::uint32_t>(value.size()), 0};
}
std::wstring Identity(const EncodingInput& value)
{
    std::wstring key = std::to_wstring(value.Name.size()) + L":" + value.Name;
    constexpr wchar_t hex[] = L"0123456789abcdef";
    for (unsigned char byte : value.Table) { key += hex[byte >> 4]; key += hex[byte & 15]; }
    std::wstring digest;
    return sally::plugin_actions::HashUtf16ActionIdentity(key, digest) ? L"encoding.table." + digest : L"";
}
}
const EncodingAction* EncodingSnapshot::ByAdapter(std::uint64_t adapter) const
{
    for (const auto& action : Actions) if (action.Adapter == adapter) return &action;
    return nullptr;
}
const EncodingAction* EncodingSnapshot::ByCommand(unsigned command) const
{
    for (const auto& action : Menu) if (action.Input.Command == command) return &action;
    return nullptr;
}
const EncodingAction* EncodingSnapshot::ById(const std::wstring& id) const
{
    for (const auto& action : Actions) if (action.Id == id) return &action;
    return nullptr;
}
EncodingCatalog::EncodingCatalog() : Current(std::make_shared<EncodingSnapshot>()) {}
std::shared_ptr<const EncodingSnapshot> EncodingCatalog::Read() const
{
    std::lock_guard<std::mutex> lock(Mutex);
    return Current;
}
std::shared_ptr<const EncodingSnapshot> EncodingCatalog::Replace(const std::vector<EncodingInput>& input) noexcept
{
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (input.size() == Current->Menu.size() && std::equal(input.begin(), input.end(), Current->Menu.begin(),
            [](const auto& value, const auto& action) { return value == action.Input; })) return Current;
        if (Current->Generation == UINT64_MAX) return {};
        auto candidate = std::make_shared<EncodingSnapshot>(); candidate->Generation = Current->Generation + 1;
        auto known = Known; auto next = NextAdapter;
        std::set<unsigned> commands; std::set<std::wstring> ids;
        for (const auto& value : input)
        {
            if (value.Name.empty() || value.Name.find(L'\0') != std::wstring::npos ||
                value.Command <= CM_CODING_FIRST || value.Command > CM_CODING_LAST || !commands.insert(value.Command).second) return {};
            const auto id = Identity(value);
            if (id.empty()) return {};
            auto found = known.find(id);
            if (found == known.end())
            {
                if (next == UINT64_MAX) return {};
                found = known.emplace(id, EncodingAction{value, id, next++}).first;
            }
            else if (found->second.Input.Name != value.Name || found->second.Input.Table != value.Table) return {};
            const EncodingAction action{value, id, found->second.Adapter};
            candidate->Menu.push_back(action);
            if (ids.insert(id).second) candidate->Actions.push_back(action);
        }
        Known.swap(known); NextAdapter = next; Current = candidate;
        return Current;
    }
    catch (...) { return {}; }
}
EncodingDescriptors::EncodingDescriptors(std::shared_ptr<const EncodingSnapshot> snapshot, const std::wstring& prefix)
    : Snapshot(std::move(snapshot)), Context{reinterpret_cast<const std::uint16_t*>(L"viewer"), 6, 0}
{
    Labels.resize(Snapshot->Actions.size()); Rows.resize(Labels.size()); Pointers.reserve(Rows.size());
    for (std::size_t i = 0; i < Rows.size(); ++i)
    {
        const auto& action = Snapshot->Actions[i];
        // Names carry the SDK menu mnemonics; the host strips them consistently.
        Labels[i] = prefix + action.Input.Name;
        auto& row = Rows[i]; row.Size = sizeof(row); row.Version = SALLY_ACTIONS_ABI_V1;
        row.Id = Text(action.Id); row.Adapter = action.Adapter; row.Label = Text(Labels[i]);
        row.CategoryResource = IDS_MENU_CONVERT; row.Contexts = &Context; row.ContextCount = 1;
        Pointers.push_back(&row);
    }
}
EncodingCatalog& ViewerEncodingCatalog()
{
    static EncodingCatalog catalog;
    return catalog;
}
}
