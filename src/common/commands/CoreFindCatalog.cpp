// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CoreFindCatalog.h"
#include "CoreActionCatalog.h"
#include <windows.h>
#include "../../resource.rh2"
#include "../../texts.rh2"
#include "../../lang/lang.rh"

namespace sally::commands
{
namespace
{
constexpr CoreFindDialogAction Dialogs[] = {
    {L"core.find.criteria", L"core.find.criteria.defaults", IDC_FFA_DEFAULTVALS, IDS_ACTION_FIND_CRITERIA_RESET, IDS_ACTION_FIND_CRITERIA},
    {L"core.find.settings", L"core.find.settings.add-current", IDC_FFS_ADD, IDS_ACTION_FIND_ADD_CURRENT, IDS_ACTION_FIND_SETTINGS},
    {L"core.find.settings", L"core.find.settings.new", FindListNew, IDS_ACTION_FIND_LIST_NEW, IDS_ACTION_FIND_SETTINGS},
    {L"core.find.settings", L"core.find.settings.rename", FindListRename, IDS_ACTION_FIND_LIST_RENAME, IDS_ACTION_FIND_SETTINGS},
    {L"core.find.settings", L"core.find.settings.delete", FindListDelete, IDS_ACTION_FIND_LIST_DELETE, IDS_ACTION_FIND_SETTINGS},
    {L"core.find.settings", L"core.find.settings.move-up", FindListUp, IDS_ACTION_FIND_LIST_UP, IDS_ACTION_FIND_SETTINGS},
    {L"core.find.settings", L"core.find.settings.move-down", FindListDown, IDS_ACTION_FIND_LIST_DOWN, IDS_ACTION_FIND_SETTINGS},
    {L"core.find.ignore-list", L"core.find.ignore-list.reset", IDC_FFI_RESET, IDS_ACTION_FIND_IGNORE_RESET, IDS_ACTION_FIND_IGNORE_LIST},
    {L"core.find.ignore-list", L"core.find.ignore-list.new", FindListNew, IDS_ACTION_FIND_LIST_NEW, IDS_ACTION_FIND_IGNORE_LIST},
    {L"core.find.ignore-list", L"core.find.ignore-list.rename", FindListRename, IDS_ACTION_FIND_LIST_RENAME, IDS_ACTION_FIND_IGNORE_LIST},
    {L"core.find.ignore-list", L"core.find.ignore-list.delete", FindListDelete, IDS_ACTION_FIND_LIST_DELETE, IDS_ACTION_FIND_IGNORE_LIST},
    {L"core.find.ignore-list", L"core.find.ignore-list.move-up", FindListUp, IDS_ACTION_FIND_LIST_UP, IDS_ACTION_FIND_IGNORE_LIST},
    {L"core.find.ignore-list", L"core.find.ignore-list.move-down", FindListDown, IDS_ACTION_FIND_LIST_DOWN, IDS_ACTION_FIND_IGNORE_LIST},
    {L"core.find.messages", L"core.find.messages.focus", IDC_FINDLOG_FOCUS, IDS_ACTION_FIND_LOG_FOCUS, IDS_ACTION_FIND_LOG},
    {L"core.find.messages", L"core.find.messages.ignore", IDC_FINDLOG_IGNORE, IDS_ACTION_FIND_LOG_IGNORE, IDS_ACTION_FIND_LOG},
    {L"core.find.criteria", L"core.find.criteria.help", IDHELP, IDS_ACTION_FIND_HELP, IDS_ACTION_FIND_CRITERIA},
    {L"core.find.settings", L"core.find.settings.help", IDHELP, IDS_ACTION_FIND_HELP, IDS_ACTION_FIND_SETTINGS},
    {L"core.find.ignore-list", L"core.find.ignore-list.help", IDHELP, IDS_ACTION_FIND_HELP, IDS_ACTION_FIND_IGNORE_LIST},
    {L"core.find.messages", L"core.find.messages.help", IDHELP, IDS_ACTION_FIND_HELP, IDS_ACTION_FIND_LOG},
    {L"core.find.duplicates", L"core.find.duplicates.help", IDHELP, IDS_ACTION_FIND_HELP, IDS_ACTION_FIND_DUPLICATES},
    {L"core.find.criteria", L"core.find.criteria.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE, IDS_ACTION_FIND_CRITERIA},
    {L"core.find.settings", L"core.find.settings.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE, IDS_ACTION_FIND_SETTINGS},
    {L"core.find.ignore-list", L"core.find.ignore-list.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE, IDS_ACTION_FIND_IGNORE_LIST},
    {L"core.find.messages", L"core.find.messages.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE, IDS_ACTION_FIND_LOG},
    {L"core.find.duplicates", L"core.find.duplicates.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE, IDS_ACTION_FIND_DUPLICATES}
};
}
const CoreFindDialogAction* CoreFindDialogCommand(std::wstring_view context, unsigned command)
{
    if (context.size() > 5 && context.substr(context.size() - 5) == L".list") context.remove_suffix(5);
    for (const auto& row : Dialogs) if (context == row.Context && command == row.Command) return &row;
    return nullptr;
}
const wchar_t* CoreFindShellAction(std::wstring_view canonicalVerb)
{
    const struct { std::wstring_view Verb; const wchar_t* Id; } rows[] = {
        {L"cut", L"core.find.clipcut"},
        {L"copy", L"core.find.clipcopy"},
        {L"delete", L"core.find.delete"},
        {L"properties", L"core.find.properties"}};
    for (const auto& row : rows)
    {
        if (row.Verb.size() != canonicalVerb.size()) continue;
        bool equal = true;
        for (std::size_t i = 0; i < row.Verb.size(); ++i)
        {
            const auto value = canonicalVerb[i];
            const auto folded = value >= L'A' && value <= L'Z' ? value + (L'a' - L'A') : value;
            if (folded != row.Verb[i]) { equal = false; break; }
        }
        if (equal) return row.Id;
    }
    return nullptr;
}

std::vector<Action> CoreFindActions()
{
    struct Row { const wchar_t* Id; std::uint32_t Command, Label, Category; };
    const Row rows[] = {
        {L"core.find.open", CM_FIND_OPEN, IDS_FFMENU_FILES_OPEN, IDS_FFMENU_FILES},
        {L"core.find.opensel", CM_FIND_OPENSEL, IDS_FFMENU_FILES_OPENSEL, IDS_FFMENU_FILES},
        {L"core.find.focus", CM_FIND_FOCUS, IDS_FFMENU_FILES_FOCUS, IDS_FFMENU_FILES},
        {L"core.find.hidesel", CM_FIND_HIDESEL, IDS_FFMENU_FILES_HIDE, IDS_FFMENU_FILES},
        {L"core.find.hide-dup", CM_FIND_HIDE_DUP, IDS_FFMENU_FILES_HIDE_DUP, IDS_FFMENU_FILES},
        {L"core.find.view", CM_FIND_VIEW, IDS_FFMENU_FILES_VIEW, IDS_FFMENU_FILES},
        {L"core.find.view-with", CM_FIND_VIEW_WITH, IDS_FFMENU_FILES_VIEWWITH, IDS_FFMENU_FILES},
        {L"core.find.altview", CM_FIND_ALTVIEW, IDS_FFMENU_FILES_ALT_VIEW, IDS_FFMENU_FILES},
        {L"core.find.edit", CM_FIND_EDIT, IDS_FFMENU_FILES_EDIT, IDS_FFMENU_FILES},
        {L"core.find.edit-with", CM_FIND_EDIT_WITH, IDS_FFMENU_FILES_EDITWITH, IDS_FFMENU_FILES},
        {L"core.find.delete", CM_FIND_DELETE, IDS_FFMENU_FILES_DELETE, IDS_FFMENU_FILES},
        {L"core.find.usermenu", CM_FIND_USERMENU, IDS_FFMENU_FILES_USERMENU, IDS_FFMENU_FILES},
        {L"core.find.properties", CM_FIND_PROPERTIES, IDS_FFMENU_FILES_PROP, IDS_FFMENU_FILES},
        {L"core.find.save-results", CM_FIND_SAVE_RESULTS, IDS_FFMENU_FILES_SAVE_RESULTS, IDS_FFMENU_FILES},
        {L"core.find.load-results", CM_FIND_LOAD_RESULTS, IDS_FFMENU_FILES_LOAD_RESULTS, IDS_FFMENU_FILES},
        {L"core.find.now", CM_FIND_NOW, IDS_FFMENU_FIND_NOW, IDS_FFMENU_FILES_FIND},
        {L"core.find.intersect", CM_FIND_INTERSECT, IDS_FFMENU_FIND_INTERSECT, IDS_FFMENU_FILES_FIND},
        {L"core.find.subtract", CM_FIND_SUBTRACT, IDS_FFMENU_FIND_SUBTRACT, IDS_FFMENU_FILES_FIND},
        {L"core.find.append", CM_FIND_APPEND, IDS_FFMENU_FIND_APPEND, IDS_FFMENU_FILES_FIND},
        {L"core.find.duplicates", CM_FIND_DUPLICATES, IDS_FFMENU_FIND_DUPLICATES, IDS_FFMENU_FILES_FIND},
        {L"core.find.messages", CM_FIND_MESSAGES, IDS_FFMENU_OPT_ERRORS, IDS_FFMENU_FILES_FIND},
        {L"core.find.clipcut", CM_FIND_CLIPCUT, IDS_FFMENU_EDIT_CUT, IDS_FFMENU_EDIT},
        {L"core.find.clipcopy", CM_FIND_CLIPCOPY, IDS_FFMENU_EDIT_COPY, IDS_FFMENU_EDIT},
        {L"core.find.clipcopyfullname", CM_FIND_CLIPCOPYFULLNAME, IDS_FFMENU_EDIT_COPYFULLNAME, IDS_FFMENU_EDIT},
        {L"core.find.clipcopyname", CM_FIND_CLIPCOPYNAME, IDS_FFMENU_EDIT_COPYNAME, IDS_FFMENU_EDIT},
        {L"core.find.clipcopyfullpath", CM_FIND_CLIPCOPYFULLPATH, IDS_FFMENU_EDIT_COPYFULLPATH, IDS_FFMENU_EDIT},
        {L"core.find.clipcopyuncname", CM_FIND_CLIPCOPYUNCNAME, IDS_FFMENU_EDIT_COPYUNCNAME, IDS_FFMENU_EDIT},
        {L"core.find.selectall", CM_FIND_SELECTALL, IDS_FFMENU_EDIT_SELALL, IDS_FFMENU_EDIT},
        {L"core.find.invertsel", CM_FIND_INVERTSEL, IDS_FFMENU_EDIT_INVERTSEL, IDS_FFMENU_EDIT},
        {L"core.find.name", CM_FIND_NAME, IDS_FFMENU_VIEW_NAME, IDS_FFMENU_VIEW},
        {L"core.find.path", CM_FIND_PATH, IDS_FFMENU_VIEW_PATH, IDS_FFMENU_VIEW},
        {L"core.find.time", CM_FIND_TIME, IDS_FFMENU_VIEW_TIME, IDS_FFMENU_VIEW},
        {L"core.find.size", CM_FIND_SIZE, IDS_FFMENU_VIEW_SIZE, IDS_FFMENU_VIEW},
        {L"core.find.showerrors", CM_FIND_SHOWERRORS, IDS_FFMENU_OPT_SHOWERRORS, IDS_FFMENU_OPTIONS},
        {L"core.find.fullrowsel", CM_FIND_FULLROWSEL, IDS_FFMENU_OPT_FULLROWSEL, IDS_FFMENU_OPTIONS},
        {L"core.find.ignore", CM_FIND_IGNORE, IDS_FFMENU_OPT_IGNORE, IDS_FFMENU_OPTIONS},
        {L"core.find.add-current", CM_FIND_ADD_CURRENT, IDS_FFMENU_OPT_ADD, IDS_FFMENU_OPTIONS},
        {L"core.find.manage", CM_FIND_MANAGE, IDS_FFMENU_OPT_MANAGE, IDS_FFMENU_OPTIONS},
        {L"core.find.help-contents", CM_HELP_CONTENTS, IDS_MENU_HELP_CONTENTS, IDS_FFMENU_HELP},
        {L"core.find.help-index", CM_HELP_INDEX, IDS_MENU_HELP_INDEX, IDS_FFMENU_HELP},
        {L"core.find.help-search", CM_HELP_SEARCH, IDS_MENU_HELP_SEARCH, IDS_FFMENU_HELP},
        {L"core.find.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE, IDS_FFMENU_FILES_FIND},
        {L"core.find.advanced", IDC_FIND_ADVANCED, IDS_ACTION_FIND_ADVANCED, IDS_FFMENU_OPTIONS},
        {L"core.find.lookin-menu", IDC_FIND_LOOKIN_BROWSE, IDS_FF_BROWSE, IDS_FFMENU_OPTIONS},
        {L"core.find.pattern-menu", IDC_FIND_REGEXP_BROWSE, IDS_ACTION_FIND_PATTERNS, IDS_FFMENU_OPTIONS},
    };
    const auto defaults = CoreDefaults();
    std::vector<Action> actions;
    for (const auto& row : rows)
    {
        Action action;
        action.Id = row.Id;
        action.OpensPalette = row.Command == CM_COMMAND_PALETTE;
        action.Adapter = row.Command;
        action.LabelResource = row.Label;
        action.CategoryResource = row.Category;
        action.Contexts = {L"core.find"};
        for (const auto& value : defaults)
            if (value.ActionId == action.Id) action.Defaults.push_back(value.Default);
        actions.push_back(std::move(action));
    }
    const auto bind = [&](unsigned command, unsigned key, unsigned modifiers, const wchar_t* context = L"core.find.results")
    {
        for (auto& action : actions)
            if (action.Adapter == command)
                action.Defaults.push_back({context, {static_cast<std::uint16_t>(key), static_cast<std::uint16_t>(modifiers)}});
    };
    // These are the actual LVN_KEYDOWN defaults, including both physical aliases
    // for keys whose old handler ignored the extended-key bit. Escape, Tab and
    // the context menu stay protected native interactions.
    // Native WM_HELP handles F1 throughout Find, including its form controls.
    // Own that default at the parent context so unbinding prevents OS fallback.
    bind(CM_HELP_CONTENTS, VK_F1, 0, L"core.find");
    bind(CM_FIND_VIEW, VK_F3, 0);
    bind(CM_FIND_ALTVIEW, VK_F3, Alt);
    bind(CM_FIND_VIEW_WITH, VK_F3, Control | Shift);
    bind(CM_FIND_NAME, VK_F3, Control);
    bind(CM_FIND_EDIT, VK_F4, 0);
    bind(CM_FIND_EDIT_WITH, VK_F4, Control | Shift);
    bind(CM_FIND_PATH, VK_F4, Control);
    bind(CM_FIND_TIME, VK_F5, Control);
    bind(CM_FIND_SIZE, VK_F6, Control);
    bind(CM_FIND_DELETE, VK_F8, 0);
    bind(CM_FIND_USERMENU, VK_F9, 0);
    bind(CM_FIND_FOCUS, VK_SPACE, 0);
    bind(CM_FIND_SELECTALL, 'A', Control);
    bind(CM_FIND_CLIPCOPY, 'C', Control);
    bind(CM_FIND_CLIPCUT, 'X', Control);
    bind(CM_FIND_HIDESEL, 'H', Control);
    for (const unsigned extra : {0u, static_cast<unsigned>(Extended)})
    {
        bind(CM_FIND_OPEN, VK_RETURN, extra);
        bind(CM_FIND_OPENSEL, VK_RETURN, Shift | extra);
        bind(CM_FIND_DELETE, VK_DELETE, extra);
        bind(CM_FIND_DELETE, VK_DELETE, Shift | extra);
        bind(CM_FIND_PROPERTIES, VK_RETURN, Alt | extra);
        bind(CM_FIND_CLIPCOPYFULLNAME, VK_INSERT, Alt | extra);
        bind(CM_FIND_CLIPCOPYNAME, VK_INSERT, Alt | Shift | extra);
        bind(CM_FIND_CLIPCOPYFULLPATH, VK_INSERT, Control | Alt | extra);
        bind(CM_FIND_CLIPCOPYUNCNAME, VK_INSERT, Control | Shift | extra);
    }
    for (const auto& row : Dialogs)
    {
        Action action;
        action.Id = row.Id; action.Adapter = row.Command;
        action.LabelResource = row.Label; action.CategoryResource = row.Category;
        action.Contexts = {row.Context}; action.OpensPalette = row.Command == CM_COMMAND_PALETTE;
        if (row.Command == IDHELP) action.Defaults.push_back({row.Context, {VK_F1, 0}});
        const unsigned key = row.Command == FindListNew ? VK_INSERT : row.Command == FindListRename ? VK_F2 :
            row.Command == FindListDelete ? VK_DELETE : row.Command == FindListUp ? VK_UP : row.Command == FindListDown ? VK_DOWN : 0;
        if (key)
            for (unsigned modifiers = 0; modifiers < 8; ++modifiers)
                if ((key == VK_UP || key == VK_DOWN) ? (modifiers & Alt) != 0 : (modifiers & Alt) == 0)
                    for (unsigned extended : {0u, static_cast<unsigned>(Extended)})
                    {
                        if (key == VK_F2 && extended) continue;
                        action.Defaults.push_back({std::wstring(row.Context) + L".list", {static_cast<std::uint16_t>(key), static_cast<std::uint16_t>(modifiers | extended)}});
                    }
        actions.push_back(std::move(action));
    }
    return actions;
}
}
