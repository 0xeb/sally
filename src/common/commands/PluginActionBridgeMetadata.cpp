// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PluginActionBridgeMetadata.h"
#include <new>

namespace sally::commands
{
namespace
{
constexpr std::size_t MaxRecords = 65536;
constexpr std::size_t MaxUnits = 2 * 1024 * 1024;

struct InputBudget
{
    std::size_t Records = 0;
    std::size_t Units = 0;
    bool Add(std::uint32_t count)
    {
        if (count > MaxRecords - Records)
            return false;
        Records += count;
        return true;
    }
};

bool Text(SallyActionTextV1 text, std::wstring& result, InputBudget& budget)
{
    if (text.Reserved || (text.Length && !text.Data) || text.Length > MaxUnits - budget.Units)
        return false;
    budget.Units += text.Length;
    result.clear();
    result.reserve(text.Length);
    for (std::uint32_t i = 0; i < text.Length; ++i)
    {
        auto unit = text.Data[i];
        if (unit == 0 || (unit >= 0xdc00 && unit <= 0xdfff))
            return false;
        result.push_back(static_cast<wchar_t>(unit));
        if (unit >= 0xd800 && unit <= 0xdbff)
        {
            if (++i == text.Length)
                return false;
            unit = text.Data[i];
            if (unit < 0xdc00 || unit > 0xdfff)
                return false;
            result.push_back(static_cast<wchar_t>(unit));
        }
    }
    return true;
}

template<class T>
SallyActionStatusV1 Header(const T* value)
{
    if (!value || value->Size < sizeof(T))
        return SALLY_ACTION_INVALID_ARGUMENT;
    return value->Version == SALLY_ACTIONS_ABI_V1 ? SALLY_ACTION_OK : SALLY_ACTION_UNSUPPORTED;
}
}

SallyActionStatusV1 CopyPluginDynamicActions(const SallyActionMetadataV1* const* rows, std::uint32_t count,
    const PluginActionMetadata& declared, PluginActionMetadata& result) noexcept
{
    try
    {
        InputBudget budget;
        if ((count && !rows) || !budget.Add(count) || ValidatePluginActionMetadata(declared) != PluginMetadataError::None)
            return SALLY_ACTION_INVALID_ARGUMENT;
        PluginActionMetadata candidate = declared;
        for (std::uint32_t i = 0; i < count; ++i)
        {
            const auto* row = rows[i];
            const auto status = Header(row);
            if (status != SALLY_ACTION_OK)
                return status;
            if (row->Reserved || (row->ContextCount && !row->Contexts) || (row->DefaultCount && !row->Defaults) ||
                (row->AliasCount && !row->Aliases) || !budget.Add(row->ContextCount) || !budget.Add(row->DefaultCount) || !budget.Add(row->AliasCount))
                return SALLY_ACTION_INVALID_ARGUMENT;
            PluginResourceAction copied;
            auto& action = copied.Definition;
            if (!Text(row->Id, action.Id, budget) || !Text(row->Label, action.Label, budget) || !Text(row->Category, action.Category, budget))
                return SALLY_ACTION_INVALID_ARGUMENT;
            action.Adapter = row->Adapter;
            action.LabelResource = row->LabelResource;
            action.CategoryResource = row->CategoryResource;
            for (std::uint32_t j = 0; j < row->ContextCount; ++j)
            {
                std::wstring context;
                if (!Text(row->Contexts[j], context, budget))
                    return SALLY_ACTION_INVALID_ARGUMENT;
                action.Contexts.push_back(std::move(context));
            }
            for (std::uint32_t j = 0; j < row->DefaultCount; ++j)
            {
                const auto* raw = row->Defaults[j];
                const auto bindingStatus = Header(raw);
                if (bindingStatus != SALLY_ACTION_OK)
                    return bindingStatus;
                Binding binding;
                if (raw->Reserved || !Text(raw->Context, binding.Context, budget))
                    return SALLY_ACTION_INVALID_ARGUMENT;
                binding.Key = {raw->Key.VirtualKey, raw->Key.Modifiers};
                action.Defaults.push_back(std::move(binding));
            }
            for (std::uint32_t j = 0; j < row->AliasCount; ++j)
            {
                std::wstring alias;
                if (!Text(row->Aliases[j], alias, budget))
                    return SALLY_ACTION_INVALID_ARGUMENT;
                action.Aliases.push_back(std::move(alias));
            }
            candidate.Actions.push_back(std::move(copied));
        }
        if (ValidatePluginActionMetadata(candidate) != PluginMetadataError::None)
            return SALLY_ACTION_INVALID_ARGUMENT;
        result = std::move(candidate);
        return SALLY_ACTION_OK;
    }
    catch (const std::bad_alloc&)
    {
        return SALLY_ACTION_OUT_OF_MEMORY;
    }
    catch (...)
    {
        return SALLY_ACTION_INTERNAL_ERROR;
    }
}
}
