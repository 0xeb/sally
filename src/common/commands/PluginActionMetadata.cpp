// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PluginActionMetadata.h"
#include "PluginMenuActions.h"
#pragma push_macro("free")
#undef free
#include "../dep/yyjson/yyjson.h"
#pragma pop_macro("free")
#include <algorithm>
#include <deque>
#include <initializer_list>
#include <limits>
#include <memory>
#include <set>

namespace sally::commands
{
namespace
{
// Untrusted resource/descriptor input bounds, not capacities for semantic text.
constexpr std::size_t MaxBytes = 4 * 1024 * 1024;
constexpr std::size_t MaxRecords = 65536;

bool Fields(yyjson_val* value, std::initializer_list<std::string_view> allowed)
{
    if (!yyjson_is_obj(value))
        return false;
    std::set<std::string_view> seen;
    auto iterator = yyjson_obj_iter_with(value);
    while (auto key = yyjson_obj_iter_next(&iterator))
    {
        const std::string_view name(yyjson_get_str(key), yyjson_get_len(key));
        if (std::find(allowed.begin(), allowed.end(), name) == allowed.end() || !seen.insert(name).second)
            return false;
    }
    return true;
}

bool Number(yyjson_val* value, std::uint64_t maximum, std::uint64_t& result)
{
    if (!yyjson_is_uint(value) || yyjson_get_uint(value) > maximum)
        return false;
    result = yyjson_get_uint(value);
    return true;
}

bool Identity(yyjson_val* value, std::wstring& result, bool allowEmpty = false)
{
    if (!yyjson_is_str(value))
        return false;
    const std::string_view text(yyjson_get_str(value), yyjson_get_len(value));
    if (std::any_of(text.begin(), text.end(), [](unsigned char ch) { return ch > 127; }))
        return false;
    result.assign(text.begin(), text.end());
    return (allowEmpty && result.empty()) || ValidIdentity(result);
}

bool Array(yyjson_val* value)
{
    return yyjson_is_arr(value) && yyjson_arr_size(value) <= MaxRecords;
}

bool AddCount(std::size_t& count, std::size_t value)
{
    if (value > MaxRecords - count)
        return false;
    count += value;
    return true;
}

bool Resource(std::uint32_t id) { return id > 0 && id <= 0xffff; }
}

PluginMetadataError ValidatePluginActionMetadata(const PluginActionMetadata& metadata)
{
    std::size_t count = 0;
    if (!AddCount(count, metadata.Contexts.size()) || !AddCount(count, metadata.Actions.size()))
        return PluginMetadataError::TooLarge;
    std::map<std::wstring, std::wstring> parents;
    std::map<std::wstring, std::vector<std::wstring>> children;
    std::deque<std::wstring> ready;
    for (const auto& context : metadata.Contexts)
    {
        if (!ValidIdentity(context.Id) || (!context.Parent.empty() && !ValidIdentity(context.Parent)))
            return PluginMetadataError::InvalidIdentity;
        if (!parents.emplace(context.Id, context.Parent).second)
            return PluginMetadataError::DuplicateIdentity;
    }
    for (const auto& pair : parents)
        if (pair.second.empty())
            ready.push_back(pair.first);
        else if (!parents.count(pair.second))
            return PluginMetadataError::InvalidContext;
        else
            children[pair.second].push_back(pair.first);
    ContextGraph graph;
    std::size_t added = 0;
    while (!ready.empty())
    {
        auto id = std::move(ready.front());
        ready.pop_front();
        if (!graph.Add(id, parents.at(id)))
            return PluginMetadataError::InvalidContext;
        ++added;
        const auto descendants = children.find(id);
        if (descendants != children.end())
            for (const auto& child : descendants->second)
                ready.push_back(child);
    }
    if (added != parents.size())
        return PluginMetadataError::InvalidContext;
    // Number each subtree as a half-open interval. Per-chord interval sets below
    // detect overlapping owners without quadratic scans of sibling contexts.
    std::map<std::wstring, std::pair<std::size_t, std::size_t>> intervals;
    std::vector<std::pair<std::wstring, bool>> stack;
    for (const auto& parent : parents)
        if (parent.second.empty())
            stack.emplace_back(parent.first, false);
    std::size_t next = 0;
    while (!stack.empty())
    {
        auto entry = std::move(stack.back());
        stack.pop_back();
        if (entry.second)
            intervals.at(entry.first).second = next;
        else
        {
            intervals.emplace(entry.first, std::make_pair(next++, 0));
            stack.emplace_back(entry.first, true);
            const auto descendants = children.find(entry.first);
            if (descendants != children.end())
                for (const auto& child : descendants->second)
                    stack.emplace_back(child, false);
        }
    }
    std::set<std::wstring> identities;
    struct Owner { std::size_t End; std::wstring ActionId; };
    std::map<Chord, std::map<std::size_t, Owner>> chordOwners;
    std::set<std::int32_t> menuCommands;
    std::map<Chord, std::wstring> menuChordOwners;
    for (const auto& row : metadata.Actions)
    {
        const auto& action = row.Definition;
        if (!AddCount(count, action.Contexts.size()) || !AddCount(count, action.Defaults.size()) ||
            !AddCount(count, row.AliasResources.size()) || !AddCount(count, action.Aliases.size()))
            return PluginMetadataError::TooLarge;
        if (!ValidIdentity(action.Id))
            return PluginMetadataError::InvalidIdentity;
        if (!identities.insert(action.Id).second)
            return PluginMetadataError::DuplicateIdentity;
        if (row.MenuCommand)
        {
            if (action.Adapter || action.Contexts != std::vector<std::wstring>{L"main"})
                return PluginMetadataError::InvalidContext;
            if (!menuCommands.insert(*row.MenuCommand).second)
                return PluginMetadataError::DuplicateIdentity;
        }
        if ((!Resource(action.LabelResource) && (action.LabelResource || action.Label.empty())) ||
            (action.CategoryResource && !Resource(action.CategoryResource)))
            return PluginMetadataError::InvalidResource;
        if (action.Contexts.empty())
            return PluginMetadataError::InvalidContext;
        std::set<std::wstring> contexts;
        std::vector<std::pair<std::size_t, std::size_t>> scopes;
        for (const auto& context : action.Contexts)
        {
            if (row.MenuCommand) continue;
            if (!graph.Contains(context) || !contexts.insert(context).second)
                return PluginMetadataError::InvalidContext;
            scopes.push_back(intervals.at(context));
        }
        std::sort(scopes.begin(), scopes.end());
        std::vector<std::pair<std::size_t, std::size_t>> covered;
        for (const auto scope : scopes)
            if (!covered.empty() && covered.back().second >= scope.first)
                covered.back().second = (std::max)(covered.back().second, scope.second);
            else
                covered.push_back(scope);
        std::set<std::uint32_t> aliases;
        for (const auto resource : row.AliasResources)
            if (!Resource(resource) || !aliases.insert(resource).second)
                return PluginMetadataError::InvalidResource;
        std::set<std::pair<std::wstring, Chord>> bindings;
        for (const auto& binding : action.Defaults)
        {
            if (!binding.Key.Valid() || !bindings.emplace(binding.Context, binding.Key).second)
                return PluginMetadataError::InvalidBinding;
            if (row.MenuCommand)
            {
                // Host menu defaults retain the legacy panel-only scope. The
                // normal profile editor can propose other supported contexts.
                if (binding.Context != L"main.panel") return PluginMetadataError::InvalidBinding;
                const auto found = menuChordOwners.emplace(binding.Key, action.Id);
                if (!found.second && found.first->second != action.Id)
                    return PluginMetadataError::InvalidBinding;
                continue;
            }
            const auto found = intervals.find(binding.Context);
            if (found == intervals.end())
                return PluginMetadataError::InvalidBinding;
            auto interval = found->second;
            auto scope = std::upper_bound(covered.begin(), covered.end(), interval.first,
                [](std::size_t start, const auto& candidate) { return start < candidate.first; });
            if (scope == covered.begin() || std::prev(scope)->second < interval.second)
                return PluginMetadataError::InvalidBinding;
            auto& owners = chordOwners[binding.Key];
            auto owner = owners.lower_bound(interval.first);
            if (owner != owners.begin() && std::prev(owner)->second.End > interval.first)
                --owner;
            while (owner != owners.end() && owner->first < interval.second)
            {
                if (owner->second.ActionId != action.Id)
                    return PluginMetadataError::InvalidBinding;
                interval.first = (std::min)(interval.first, owner->first);
                interval.second = (std::max)(interval.second, owner->second.End);
                owner = owners.erase(owner);
            }
            owners.emplace(interval.first, Owner{interval.second, action.Id});
        }
    }
    return PluginMetadataError::None;
}

PluginMetadataError ParsePluginActionMetadata(std::string_view json, PluginActionMetadata& result)
{
    if (json.size() > MaxBytes)
        return PluginMetadataError::TooLarge;
    using Document = std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)>;
    Document document(yyjson_read(json.data(), json.size(), 0), yyjson_doc_free);
    if (!document)
        return PluginMetadataError::InvalidJson;
    auto root = yyjson_doc_get_root(document.get());
    if (!Fields(root, {"version", "contexts", "actions", "SPDX-FileCopyrightText", "SPDX-License-Identifier"}))
        return PluginMetadataError::InvalidSchema;
    std::uint64_t number = 0;
    if (!Number(yyjson_obj_get(root, "version"), (std::numeric_limits<std::uint32_t>::max)(), number))
        return PluginMetadataError::InvalidSchema;
    if (number != 1)
        return PluginMetadataError::UnsupportedVersion;
    auto contexts = yyjson_obj_get(root, "contexts");
    auto actions = yyjson_obj_get(root, "actions");
    if (!Array(contexts) || !Array(actions))
        return PluginMetadataError::InvalidSchema;
    PluginActionMetadata parsed;
    for (std::size_t i = 0; i < yyjson_arr_size(contexts); ++i)
    {
        auto value = yyjson_arr_get(contexts, i);
        if (!Fields(value, {"id", "parent"}))
            return PluginMetadataError::InvalidSchema;
        PluginActionContext context;
        if (!Identity(yyjson_obj_get(value, "id"), context.Id))
            return PluginMetadataError::InvalidIdentity;
        if (auto parent = yyjson_obj_get(value, "parent"))
            if (!Identity(parent, context.Parent, true))
                return PluginMetadataError::InvalidIdentity;
        parsed.Contexts.push_back(std::move(context));
    }
    for (std::size_t i = 0; i < yyjson_arr_size(actions); ++i)
    {
        auto value = yyjson_arr_get(actions, i);
        if (!Fields(value, {"id", "adapter", "menuCommand", "label", "category", "contexts", "bindings", "aliases", "palette"}))
            return PluginMetadataError::InvalidSchema;
        PluginResourceAction row;
        auto& action = row.Definition;
        if (const auto palette = yyjson_obj_get(value, "palette"))
        {
            if (!yyjson_is_bool(palette)) return PluginMetadataError::InvalidSchema;
            action.OpensPalette = yyjson_get_bool(palette);
            if (action.OpensPalette && yyjson_obj_get(value, "menuCommand")) return PluginMetadataError::InvalidSchema;
        }
        if (!Identity(yyjson_obj_get(value, "id"), action.Id))
            return PluginMetadataError::InvalidIdentity;
        if (const auto command = yyjson_obj_get(value, "menuCommand"))
        {
            if (yyjson_obj_get(value, "adapter") || !yyjson_is_int(command))
                return PluginMetadataError::InvalidSchema;
            if (yyjson_is_uint(command) && yyjson_get_uint(command) > static_cast<std::uint64_t>((std::numeric_limits<std::int32_t>::max)()))
                return PluginMetadataError::InvalidSchema;
            const auto id = yyjson_get_sint(command);
            if (id < (std::numeric_limits<std::int32_t>::min)() || id > (std::numeric_limits<std::int32_t>::max)())
                return PluginMetadataError::InvalidSchema;
            row.MenuCommand = static_cast<std::int32_t>(id);
        }
        else if (!Number(yyjson_obj_get(value, "adapter"), (std::numeric_limits<std::uint64_t>::max)(), action.Adapter))
            return PluginMetadataError::InvalidSchema;
        if (!Number(yyjson_obj_get(value, "label"), 0xffff, number) || number == 0)
            return PluginMetadataError::InvalidResource;
        action.LabelResource = static_cast<std::uint32_t>(number);
        if (auto category = yyjson_obj_get(value, "category"))
        {
            if (!Number(category, 0xffff, number))
                return PluginMetadataError::InvalidResource;
            action.CategoryResource = static_cast<std::uint32_t>(number);
        }
        auto applicable = yyjson_obj_get(value, "contexts");
        if (!Array(applicable))
            return PluginMetadataError::InvalidContext;
        for (std::size_t j = 0; j < yyjson_arr_size(applicable); ++j)
        {
            std::wstring context;
            if (!Identity(yyjson_arr_get(applicable, j), context))
                return PluginMetadataError::InvalidIdentity;
            action.Contexts.push_back(std::move(context));
        }
        if (auto bindings = yyjson_obj_get(value, "bindings"))
        {
            if (!Array(bindings))
                return PluginMetadataError::InvalidBinding;
            for (std::size_t j = 0; j < yyjson_arr_size(bindings); ++j)
            {
                auto bindingValue = yyjson_arr_get(bindings, j);
                if (!Fields(bindingValue, {"context", "key", "modifiers"}))
                    return PluginMetadataError::InvalidSchema;
                Binding binding;
                if (!Identity(yyjson_obj_get(bindingValue, "context"), binding.Context))
                    return PluginMetadataError::InvalidIdentity;
                if (!Number(yyjson_obj_get(bindingValue, "key"), 0xffff, number))
                    return PluginMetadataError::InvalidBinding;
                binding.Key.Key = static_cast<std::uint16_t>(number);
                if (!Number(yyjson_obj_get(bindingValue, "modifiers"), 0xffff, number))
                    return PluginMetadataError::InvalidBinding;
                binding.Key.Modifiers = static_cast<std::uint16_t>(number);
                action.Defaults.push_back(std::move(binding));
            }
        }
        if (auto aliases = yyjson_obj_get(value, "aliases"))
        {
            if (!Array(aliases))
                return PluginMetadataError::InvalidResource;
            for (std::size_t j = 0; j < yyjson_arr_size(aliases); ++j)
            {
                if (!Number(yyjson_arr_get(aliases, j), 0xffff, number) || number == 0)
                    return PluginMetadataError::InvalidResource;
                row.AliasResources.push_back(static_cast<std::uint32_t>(number));
            }
        }
        parsed.Actions.push_back(std::move(row));
    }
    const auto error = ValidatePluginActionMetadata(parsed);
    if (error == PluginMetadataError::None)
        result = std::move(parsed);
    return error;
}

std::wstring PluginResourceActionId(const std::wstring& ownerKey, const std::wstring& localId)
{
    const auto owner = PluginOwnerIdentity(ownerKey);
    return owner.empty() || !ValidIdentity(localId) ? std::wstring{} : L"plugin.action." + owner + L"." + localId;
}

std::wstring PluginResourceContextId(const std::wstring& ownerKey, const std::wstring& localId)
{
    const auto owner = PluginOwnerIdentity(ownerKey);
    return owner.empty() || !ValidIdentity(localId) ? std::wstring{} : L"plugin.context." + owner + L"." + localId;
}

std::shared_ptr<CommandCatalog> AddPluginResourceActions(const CommandCatalog& base, const std::vector<PluginActionSource>& sources)
{
    auto graph = base.Graph();
    std::set<std::wstring> owners;
    std::vector<Action> actions;
    std::set<std::wstring> declaredMenus;
    for (const auto& source : sources)
    {
        const auto owner = PluginOwnerIdentity(source.OwnerKey);
        if (owner.empty() || !owners.insert(owner).second || ValidatePluginActionMetadata(source.Metadata) != PluginMetadataError::None)
            return {};
        std::map<std::wstring, std::wstring> parents;
        for (const auto& context : source.Metadata.Contexts)
        {
            const auto id = PluginResourceContextId(source.OwnerKey, context.Id);
            if (graph.Contains(id))
                return {}; // never graft a declaration onto another live owner
            parents.emplace(id, context.Parent.empty() ? std::wstring{} : PluginResourceContextId(source.OwnerKey, context.Parent));
        }
        for (const auto& pair : parents)
        {
            std::vector<std::wstring> path;
            for (auto id = pair.first; !id.empty() && !graph.Contains(id); id = parents.at(id))
                path.push_back(id);
            for (auto id = path.rbegin(); id != path.rend(); ++id)
                if (!graph.Add(*id, parents.at(*id)))
                    return {};
        }
        for (const auto& row : source.Metadata.Actions)
        {
            auto action = row.Definition;
            action.Provider = source.DisplayName;
            if (row.MenuCommand)
            {
                action.Id = PluginMenuActionId(source.OwnerKey, *row.MenuCommand);
                declaredMenus.insert(action.Id);
                action.Contexts = {L"core.main"};
                for (auto& binding : action.Defaults) binding.Context = L"core.main.panel";
                action.DefaultsKnown = true;
            }
            else
            {
                action.Id = PluginResourceActionId(source.OwnerKey, action.Id);
                for (auto& context : action.Contexts)
                    context = PluginResourceContextId(source.OwnerKey, context);
                for (auto& binding : action.Defaults)
                    binding.Context = PluginResourceContextId(source.OwnerKey, binding.Context);
            }
            actions.push_back(std::move(action));
        }
    }
    auto result = std::make_shared<CommandCatalog>(std::move(graph));
    for (const auto& pair : base.All())
        if (!declaredMenus.count(pair.first) && !result->Add(pair.second))
            return {};
    for (auto& action : actions)
        if (!result->Add(std::move(action)))
            return {};
    return result;
}
}
