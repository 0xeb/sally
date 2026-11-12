// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SavedFindActions.h"
#include <algorithm>

namespace sally::commands
{
std::wstring SavedFindActionId(const SavedFindDefinition& definition)
{
    std::wstring value;
    for (const auto* part : {&definition.Named, &definition.Location, &definition.Content})
        value += std::to_wstring(part->size()) + L":" + *part;
    value += L"|" + std::to_wstring(definition.Values.size()) + L":";
    for (const auto number : definition.Values) value += std::to_wstring(number) + L";";
    constexpr wchar_t hex[] = L"0123456789abcdef";
    std::wstring result = L"core.find.saved-options.";
    for (const auto unit : value)
        for (int shift = 12; shift >= 0; shift -= 4)
            result += hex[(static_cast<unsigned>(unit) >> shift) & 15];
    return result;
}
std::shared_ptr<CommandCatalog> AddSavedFindActions(const CommandCatalog& base,
    const std::vector<SavedFindAction>& rows, std::uint32_t category)
{
    auto result = std::make_shared<CommandCatalog>(base.Graph());
    for (const auto& pair : base.All())
        if (!result->Add(pair.second)) return {};
    std::map<std::wstring, Action> actions;
    for (const auto& row : rows)
    {
        if (row.Id.rfind(L"core.find.saved-options.", 0) != 0 || !ValidIdentity(row.Id)) return {};
        const auto label = row.Label.substr(0, row.Label.find(L'\t'));
        if (label.empty()) continue;
        auto& action = actions[row.Id];
        if (action.Id.empty())
        {
            action.Id = row.Id;
            action.Label = label;
            action.CategoryResource = category;
            action.Contexts = {L"core.find"};
            action.Adapter = SavedFindActionAdapter;
        }
        else if (label != action.Label && std::find(action.Aliases.begin(), action.Aliases.end(), label) == action.Aliases.end())
            action.Aliases.push_back(label);
    }
    for (auto& pair : actions)
        if (!result->Add(std::move(pair.second))) return {};
    return result;
}
}
