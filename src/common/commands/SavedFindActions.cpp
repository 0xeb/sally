// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SavedFindActions.h"
#include <algorithm>

namespace sally::commands
{
std::wstring SavedFindActionId(const SavedFindDefinition& definition)
{
    auto suffix = L"|" + std::to_wstring(definition.Values.size()) + L":";
    for (const auto number : definition.Values)
        suffix += std::to_wstring(number) + L";";
    return L"core.find.saved-options." + EncodeActionFields(definition.Named, definition.Location, definition.Content, suffix);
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
