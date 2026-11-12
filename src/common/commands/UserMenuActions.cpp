// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UserMenuActions.h"
#include <set>
#include <tuple>

namespace sally::commands
{
bool UserMenuChoice::operator==(const UserMenuChoice& other) const
{
    return std::tie(Type, Id, Label, Command, Arguments, Directory, ThroughShell, CloseShell, UseWindow) ==
        std::tie(other.Type, other.Id, other.Label, other.Command, other.Arguments, other.Directory,
            other.ThroughShell, other.CloseShell, other.UseWindow);
}
std::wstring UserMenuChoiceId(const UserMenuChoice& choice, UserMenuScope scope)
{
    if (choice.Type != UserMenuNode::Command || choice.Command.empty()) return {};
    std::wstring value;
    for (const auto* part : {&choice.Command, &choice.Arguments, &choice.Directory})
        value += std::to_wstring(part->size()) + L":" + *part;
    value += choice.ThroughShell ? L"1" : L"0";
    value += choice.CloseShell ? L"1" : L"0";
    value += choice.UseWindow ? L"1" : L"0";
    constexpr wchar_t hex[] = L"0123456789abcdef";
    std::wstring result = scope == UserMenuScope::MainPanel ? L"core.main.usermenu.command." : L"core.find.usermenu.command.";
    for (const auto unit : value)
        for (int shift = 12; shift >= 0; shift -= 4)
            result += hex[(static_cast<unsigned>(unit) >> shift) & 15];
    return result;
}
std::shared_ptr<CommandCatalog> AddUserMenuActions(const CommandCatalog& base,
    const std::vector<UserMenuChoice>& rows, std::uint32_t command, std::uint32_t category, UserMenuScope scope)
{
    auto result = std::make_shared<CommandCatalog>(base.Graph());
    for (const auto& pair : base.All())
        if (!result->Add(pair.second)) return {};
    std::set<std::wstring> added;
    for (const auto& row : rows)
    {
        if (row.Type != UserMenuNode::Command) continue;
        // An incomplete configured command stays a disabled menu row, like an
        // empty menu; it must not make the rest of the catalogue unavailable.
        if (row.Command.empty()) continue;
        if (row.Id != UserMenuChoiceId(row)) return {};
        const auto identity = UserMenuChoiceId(row, scope);
        if (!added.insert(identity).second) continue;
        Action action;
        action.Id = identity;
        action.Label = row.Label.empty() ? row.Command : row.Label.substr(0, row.Label.find(L'\t'));
        action.CategoryResource = category;
        action.Contexts = {scope == UserMenuScope::MainPanel ? L"core.main.panel" : L"core.find.results"};
        action.Adapter = UserMenuChoiceAdapter | command;
        if (!result->Add(std::move(action))) return {};
    }
    return result;
}
}
