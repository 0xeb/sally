// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The User Menu page of the configuration (CCfgPageUserMenu, IDD_CFGPAGE_USERMENU), toolkit-neutral: its OK check
// (Validate: each item's command, arguments and initial directory, the first wrong one reported with the part to
// select) and what its check boxes do to the items (the Submenu box adds or removes the submenu's end).

#include "UserMenuExpansion.h"
#include "UserMenuItems.h"
#include "UserMenuVisibility.h"
#include "lang/lang.rh"

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

// Which field of the item is wrong (the edit focused): IDE_COMMAND, IDE_ARGUMENTS, IDE_INITDIR,
// IDE_UM_SHOWWHEN_FILE, IDE_UM_SHOWWHEN_FOLDER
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
    int index = -1; // the item (EditLB->SetCurSel)
    ConfigUserMenuField field = ConfigUserMenuField::Command;
    std::uint32_t textId = 0; // the message (gPrompter->ShowError, "Error"); 0: none shown
    std::wstring argument;    // at the message's %s
    int position1 = 0;        // EM_SETSEL (-1 as the end: the whole text)
    int position2 = 0;
};

namespace config_user_menu_detail
{
// ValidateWideVarStringW over a variable table: the syntax and the names (an environment variable is not looked up)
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
} // namespace config_user_menu_detail

// CCfgPageUserMenu::CanHaveShowWhen: a "Show only when" rule belongs to a command or a submenu of the top level
inline bool ConfigUserMenuCanHaveRule(const std::vector<UserMenuItemValue>& items, int index)
{
    if (index < 0 || index >= static_cast<int>(items.size()))
        return false;
    const UserMenuItemType type = items[static_cast<size_t>(index)].type;
    if (type != UserMenuItemType::Item && type != UserMenuItemType::SubmenuBegin)
        return false;
    int level = 0; // the nesting the bar and the F9 menu use
    for (int i = 0; i < index; i++)
    {
        if (items[static_cast<size_t>(i)].type == UserMenuItemType::SubmenuBegin)
            level++;
        else if (items[static_cast<size_t>(i)].type == UserMenuItemType::SubmenuEnd && level > 0)
            level--;
    }
    return level == 0;
}

// CCfgPageUserMenu::ShowWhenSummary: the note at the right of the item's row, empty without an active rule;
// 'fileHint' and 'folderHint' are IDS_UM_SHOWWHEN_FILE_HINT and IDS_UM_SHOWWHEN_FOLDER_HINT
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

// The rule part of CCfgPageUserMenu::Validate: a ticked rule's masks must be well formed; an unticked one keeps its
// text unchecked, and a nested item's rule is ignored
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

// CCfgPageUserMenu::Validate: each item (not a submenu, its end or a separator) by ValidateCommandFile (not empty or
// spaces only: "The path is invalid.", all selected; then CommandExpArrayW's variables), ValidateUserMenuArguments
// and ValidateInitDir (empty: "Empty string is not allowed here."; then InitDirExpArrayW's variables); then its rule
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

// The Submenu box (BN_CLICKED on IDC_UM_SUBMENU): checked, the item becomes a submenu with "(Submenu End)" right
// after it; cleared, its end is deleted (DeleteSubmenuEnd: GetSubmenuEndIndex) and it is an item again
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

// What can be done with the list's row 'index' (EDTLBN_ENABLECOMMANDS, and CEditListBox's own bounds). A submenu's end is
// neither renamed nor deleted (only one without a start, to repair a damaged menu) and does not pass another submenu's
// start or end
struct ConfigUserMenuCommands
{
    bool modify = false, remove = false, up = false, down = false;
};

inline ConfigUserMenuCommands ConfigUserMenuCommandsAt(const std::vector<UserMenuItemValue>& items, int index)
{
    ConfigUserMenuCommands can;
    const int count = static_cast<int>(items.size());
    if (index < 0 || index >= count) // the empty row: typing a name there adds an item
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

// CUserMenuItem(): the item a name typed in the empty row starts
inline UserMenuItemValue ConfigNewUserMenuItem(const std::wstring& name)
{
    UserMenuItemValue item;
    item.name = name;
    item.arguments = L"\"$(Name)\"";
    item.initDir = L"$(FullPath)";
    item.throughShell = item.closeShell = item.useWindow = item.showInToolbar = true;
    return item;
}

// EDTLBN_MOVEITEM (the header's Up and Down, Alt+Up and Alt+Down): an item swapped with its neighbour; a submenu with
// an end moves as a block, the item next to it going to its other side. The selection's new index (unchanged when
// it cannot move).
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
