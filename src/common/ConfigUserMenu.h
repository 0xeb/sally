// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UserMenuExpansion.h"
#include "UserMenuItems.h"
#include "UserMenuVisibility.h"
#include "lang/lang.rh"

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

enum class ConfigUserMenuField
{
    Command,
    Arguments,
    InitDir,
    ShowWhenFile,
    ShowWhenFolder,
};

struct ConfigUserMenuProblem
{
    int index = -1;
    ConfigUserMenuField field = ConfigUserMenuField::Command;
    std::uint32_t textId = 0;
    std::wstring argument;
    int position1 = 0;
    int position2 = 0;
};

namespace config_user_menu_detail
{
inline bool VariablesValid(const std::wstring& text, const sally::unicode::WideVarEntry* table, sally::unicode::WideVarError& error)
{
    return sally::unicode::ValidateWideVarNames(text.c_str(), table, error);
}

inline bool Report(ConfigUserMenuProblem& problem, int index, ConfigUserMenuField field, const sally::unicode::WideVarError& error)
{
    problem.index = index;
    problem.field = field;
    problem.textId = sally::usermenu::ErrorIsShown(error) ? sally::usermenu::ErrorTextId(error.Kind) : 0;
    problem.argument = error.Argument;
    problem.position1 = error.Position1;
    problem.position2 = error.Position2;
    return false;
}

inline std::wstring Trimmed(const std::wstring& text)
{
    const size_t first = text.find_first_not_of(L" \t");
    return first == std::wstring::npos ? std::wstring() : text.substr(first, text.find_last_not_of(L" \t") - first + 1);
}

inline std::wstring Hint(std::wstring format, const std::wstring& mask)
{
    const size_t at = format.find(L"%s");
    return at == std::wstring::npos ? format : format.replace(at, 2, mask);
}
}

inline bool ConfigUserMenuCanHaveRule(const std::vector<UserMenuItemValue>& items, int index)
{
    if (index < 0 || index >= static_cast<int>(items.size()))
        return false;
    const UserMenuItemType type = items[static_cast<size_t>(index)].type;
    if (type != UserMenuItemType::Item && type != UserMenuItemType::SubmenuBegin)
        return false;
    int level = 0;
    for (int i = 0; i < index; i++)
    {
        if (items[static_cast<size_t>(i)].type == UserMenuItemType::SubmenuBegin)
            level++;
        else if (items[static_cast<size_t>(i)].type == UserMenuItemType::SubmenuEnd && level > 0)
            level--;
    }
    return level == 0;
}

inline std::wstring ConfigUserMenuRuleSummary(const std::vector<UserMenuItemValue>& items, int index, const std::wstring& fileHint,
                                              const std::wstring& folderHint)
{
    using namespace config_user_menu_detail;
    if (!ConfigUserMenuCanHaveRule(items, index))
        return std::wstring();
    const UserMenuItemValue& item = items[static_cast<size_t>(index)];
    if (!Sally::UserMenuConditions::IsActive(UserMenuRule(item)))
        return std::wstring();
    const std::wstring file = Trimmed(item.showWhenFile), folder = Trimmed(item.showWhenFolder);
    std::wstring summary = file.empty() ? std::wstring() : Hint(fileHint, file);
    if (!folder.empty())
        summary += (summary.empty() ? L"" : L" \x00B7 ") + Hint(folderHint, folder);
    return summary;
}

inline bool ConfigUserMenuRuleValid(const std::vector<UserMenuItemValue>& items, int index, ConfigUserMenuProblem& problem)
{
    if (!ConfigUserMenuCanHaveRule(items, index))
        return true;
    Sally::UserMenuConditions::RuleError error;
    if (Sally::UserMenuConditions::Validate(UserMenuRule(items[static_cast<size_t>(index)]), error))
        return true;
    const bool folder = error.Field == Sally::UserMenuConditions::RuleField::FolderMask;
    problem = ConfigUserMenuProblem();
    problem.index = index;
    problem.field = folder ? ConfigUserMenuField::ShowWhenFolder : ConfigUserMenuField::ShowWhenFile;
    problem.textId = folder ? IDS_UM_FOLDERMASK_INCORRECT : IDS_INCORRECTSYNTAX;
    problem.position1 = error.Position;
    problem.position2 = error.Position + 1;
    return false;
}

inline bool ConfigUserMenuValid(const std::vector<UserMenuItemValue>& items, ConfigUserMenuProblem& problem)
{
    using namespace config_user_menu_detail;
    for (size_t i = 0; i < items.size(); i++)
    {
        const UserMenuItemValue& item = items[i];
        const int index = static_cast<int>(i);
        if (item.type != UserMenuItemType::Item)
        {
            if (!ConfigUserMenuRuleValid(items, index, problem))
                return false;
            continue;
        }
        sally::unicode::WideVarError error;
        if (item.command.find_first_not_of(L' ') == std::wstring::npos)
        {
            problem = ConfigUserMenuProblem();
            problem.index = index;
            problem.field = ConfigUserMenuField::Command;
            problem.textId = IDS_THEPATHISINVALID;
            problem.position1 = 0;
            problem.position2 = -1;
            return false;
        }
        if (!VariablesValid(item.command, sally::usermenu::CommandVariables, error))
            return Report(problem, index, ConfigUserMenuField::Command, error);
        sally::usermenu::Validation validation;
        const sally::usermenu::Problem arguments = sally::usermenu::ValidateArguments(item.arguments, validation);
        if (arguments.kind != sally::usermenu::ProblemKind::None)
        {
            const sally::usermenu::ProblemMessage message = sally::usermenu::MessageOf(arguments);
            problem = ConfigUserMenuProblem();
            problem.index = index;
            problem.field = ConfigUserMenuField::Arguments;
            problem.textId = message.shown ? message.textId : 0;
            problem.argument = message.argument;
            if (arguments.kind == sally::usermenu::ProblemKind::Syntax)
            {
                problem.position1 = arguments.error.Position1;
                problem.position2 = arguments.error.Position2;
            }
            return false;
        }
        if (item.initDir.find_first_not_of(L' ') == std::wstring::npos)
        {
            problem = ConfigUserMenuProblem();
            problem.index = index;
            problem.field = ConfigUserMenuField::InitDir;
            problem.textId = IDS_EXP_EMPTYSTR;
            return false;
        }
        if (!VariablesValid(item.initDir, sally::usermenu::InitDirVariables, error))
            return Report(problem, index, ConfigUserMenuField::InitDir, error);
        if (!ConfigUserMenuRuleValid(items, index, problem))
            return false;
    }
    return true;
}

inline void ConfigUserMenuSetSubmenu(std::vector<UserMenuItemValue>& items, int index, bool submenu, const std::wstring& endName)
{
    if (index < 0 || index >= static_cast<int>(items.size()))
        return;
    if (submenu)
    {
        UserMenuItemValue end;
        end.name = endName;
        end.throughShell = end.closeShell = end.useWindow = end.showInToolbar = false;
        end.type = UserMenuItemType::SubmenuEnd;
        items[static_cast<size_t>(index)].type = UserMenuItemType::SubmenuBegin;
        items.insert(items.begin() + index + 1, end);
    }
    else
    {
        const int end = UserMenuSubmenuEnd(items, index);
        items[static_cast<size_t>(index)].type = UserMenuItemType::Item;
        if (end > index && end < static_cast<int>(items.size()))
            items.erase(items.begin() + end);
    }
}

struct ConfigUserMenuCommands
{
    bool modify = false, remove = false, up = false, down = false;
};

inline ConfigUserMenuCommands ConfigUserMenuCommandsAt(const std::vector<UserMenuItemValue>& items, int index)
{
    ConfigUserMenuCommands can;
    const int count = static_cast<int>(items.size());
    if (index < 0 || index >= count)
    {
        can.modify = true;
        return can;
    }
    const auto type = [&items](int i) { return items[static_cast<size_t>(i)].type; };
    const auto edge = [&type](int i) { return type(i) == UserMenuItemType::SubmenuBegin || type(i) == UserMenuItemType::SubmenuEnd; };
    can.up = index > 0;
    can.down = index + 1 < count;
    if (type(index) == UserMenuItemType::SubmenuEnd)
    {
        can.remove = UserMenuSubmenuBegin(items, index) == -1;
        can.up = can.up && !edge(index - 1);
        can.down = can.down && !edge(index + 1);
        return can;
    }
    can.modify = can.remove = true;
    if (type(index) == UserMenuItemType::SubmenuBegin)
    {
        const int end = UserMenuSubmenuEnd(items, index);
        can.down = end != -1 && end + 1 < count;
    }
    return can;
}

inline UserMenuItemValue ConfigNewUserMenuItem(const std::wstring& name)
{
    UserMenuItemValue item;
    item.name = name;
    item.arguments = L"\"$(Name)\"";
    item.initDir = L"$(FullPath)";
    item.throughShell = item.closeShell = item.useWindow = item.showInToolbar = true;
    return item;
}

inline int ConfigUserMenuMove(std::vector<UserMenuItemValue>& items, int index, bool up)
{
    const int count = static_cast<int>(items.size());
    if (index < 0 || index >= count)
        return index;
    if (items[static_cast<size_t>(index)].type == UserMenuItemType::SubmenuBegin)
    {
        const int end = UserMenuSubmenuEnd(items, index);
        if (end == -1)
            return index;
        if (up && index > 0)
        {
            UserMenuItemValue above = items[static_cast<size_t>(index - 1)];
            items.erase(items.begin() + index - 1);
            items.insert(items.begin() + end, above);
            return index - 1;
        }
        if (!up && end + 1 < count)
        {
            UserMenuItemValue below = items[static_cast<size_t>(end + 1)];
            items.erase(items.begin() + end + 1);
            items.insert(items.begin() + index, below);
            return index + 1;
        }
        return index;
    }
    const int to = up ? index - 1 : index + 1;
    if (to < 0 || to >= count)
        return index;
    std::swap(items[static_cast<size_t>(index)], items[static_cast<size_t>(to)]);
    return to;
}
