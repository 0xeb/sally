// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Find window's menu (Files, Commands, Edit, View, Options, Help), toolkit-neutral: every row of
// native's FindMenuTemplate - its kind, text, skill levels, command, toolbar image - so that native
// Sally (menu_builders.cpp) and the Qt frontend build the same menu. Formerly FindMenuTemplate[] in
// menu_builders.cpp.

#include "MainMenuTemplate.h" // MainMenuRow and its kinds

constexpr int FindMenuCloseId = 2; // IDCANCEL: Files > Close closes the window

constexpr MainMenuRow FindMenuRows[] =
    {
        {MainMenuPopupBegin, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        // TRANSLATOR_INSERT: Dialog: IDD_FIND
        // Files
        {MainMenuPopupBegin, IDS_FFMENU_FILES, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_FIND_FILES, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_OPEN, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_OPEN, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_OPENSEL, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_OPENSEL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_FOCUS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_FOCUS, IDX_TB_FOCUS, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_HIDE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_HIDESEL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_HIDE_DUP, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_HIDE_DUP, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_VIEW, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_VIEW, IDX_TB_VIEW, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_VIEWWITH, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_VIEW_WITH, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_ALT_VIEW, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_ALTVIEW, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_EDIT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_EDIT, IDX_TB_EDIT, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_EDITWITH, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_EDIT_WITH, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_DELETE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_DELETE, IDX_TB_DELETE, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_USERMENU, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_USERMENU, IDX_TB_USERMENU, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_PROP, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_PROPERTIES, IDX_TB_PROPERTIES, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_SAVE_RESULTS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_SAVE_RESULTS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_LOAD_RESULTS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_LOAD_RESULTS, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FILES_CLOSE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, FindMenuCloseId, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        // Commands
        {MainMenuPopupBegin, IDS_FFMENU_FILES_FIND, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_FIND_FIND, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_ACTION_PALETTE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_COMMAND_PALETTE, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FIND_NOW, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_NOW, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FIND_INTERSECT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_INTERSECT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FIND_SUBTRACT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_SUBTRACT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FIND_APPEND, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_APPEND, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_FIND_DUPLICATES, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_DUPLICATES, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_OPT_ERRORS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_MESSAGES, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        // Edit
        {MainMenuPopupBegin, IDS_FFMENU_EDIT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_FIND_EDIT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_EDIT_CUT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_CLIPCUT, IDX_TB_CLIPBOARDCUT, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_EDIT_COPY, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_CLIPCOPY, IDX_TB_CLIPBOARDCOPY, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_EDIT_COPYFULLNAME, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_CLIPCOPYFULLNAME, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_EDIT_COPYNAME, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_CLIPCOPYNAME, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_EDIT_COPYFULLPATH, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_CLIPCOPYFULLPATH, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_EDIT_COPYUNCNAME, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_CLIPCOPYUNCNAME, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_EDIT_SELALL, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_SELECTALL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_EDIT_INVERTSEL, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_INVERTSEL, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        // View
        {MainMenuPopupBegin, IDS_FFMENU_VIEW, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_FIND_VIEW, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_VIEW_NAME, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_NAME, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_VIEW_PATH, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_PATH, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_VIEW_TIME, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_TIME, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_VIEW_SIZE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_SIZE, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        // Options
        {MainMenuPopupBegin, IDS_FFMENU_OPTIONS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_FIND_OPTIONS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_OPT_SHOWERRORS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_SHOWERRORS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_OPT_FULLROWSEL, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_FULLROWSEL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_OPT_IGNORE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_IGNORE, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_OPT_ADD, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_ADD_CURRENT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_FFMENU_OPT_MANAGE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FIND_MANAGE, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        // Help
        {MainMenuPopupBegin, IDS_FFMENU_HELP, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_FIND_HELP, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_CONTENTS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_HELP_CONTENTS, IDX_TB_HELP, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_INDEX, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_HELP_INDEX, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_SEARCH, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_HELP_SEARCH, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuPopupEnd}, // terminator
};
