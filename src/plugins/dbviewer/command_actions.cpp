// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "command_actions.h"
#include "dbviewer.rh2"
#include "lang/lang.rh"
#include "../shared/spl_actions.h"
#include <cwchar>

namespace sally::dbviewer
{
namespace
{
constexpr ActionDefinition Definitions[] = {
    {L"viewer.open", CM_FILE_OPEN, CM_FILE_OPEN, IDS_MENU_FILE_OPEN, 0},
    {L"viewer.reload", CM_FILE_REFRESH, CM_FILE_REFRESH, IDS_MENU_FILE_REFRESH, 0},
    {L"viewer.properties", CM_PROPERTIES, CM_PROPERTIES, IDS_MENU_FILE_PROPERTIES, 1},
    {L"source.previous", CM_FILE_PREV, CM_FILE_PREV, IDS_MENU_FILE_PREV, 5},
    {L"source.next", CM_FILE_NEXT, CM_FILE_NEXT, IDS_MENU_FILE_NEXT, 6},
    {L"source.previous-selected", CM_FILE_PREVSELFILE, CM_FILE_PREVSELFILE, IDS_MENU_FILE_PREVSEL, 7},
    {L"source.next-selected", CM_FILE_NEXTSELFILE, CM_FILE_NEXTSELFILE, IDS_MENU_FILE_NEXTSEL, 8},
    {L"source.first", CM_FILE_FIRST, CM_FILE_FIRST, IDS_MENU_FILE_FIRST, 9},
    {L"source.last", CM_FILE_LAST, CM_FILE_LAST, IDS_MENU_FILE_LAST, 9},
    {L"viewer.close", CM_EXIT, CM_EXIT, IDS_MENU_FILE_EXIT, 0},
    {L"selection.copy", CM_COPY, CM_COPY, IDS_MENU_EDIT_COPY, 1},
    {L"selection.all", CM_SELECT_ALL, CM_SELECT_ALL, IDS_MENU_EDIT_SELECT_ALL, 1},
    {L"search.find", CM_FIND, CM_FIND, IDS_MENU_EDIT_FIND, 1},
    {L"search.next", CM_FIND_NEXT, CM_FIND_NEXT, IDS_MENU_EDIT_FIND_NEXT, 1},
    {L"search.previous", CM_FIND_PREV, CM_FIND_PREV, IDS_MENU_EDIT_FIND_PREV, 1},
    {L"bookmarks.toggle", CM_TOGGLE_BOOKMARK, CM_TOGGLE_BOOKMARK, IDS_MENU_EDIT_TOGGLE_BM, 1},
    {L"bookmarks.next", CM_NEXT_BOOKMARK, CM_NEXT_BOOKMARK, IDS_MENU_EDIT_NEXT_BM, 3},
    {L"bookmarks.previous", CM_PREV_BOOKMARK, CM_PREV_BOOKMARK, IDS_MENU_EDIT_PREV_BM, 3},
    {L"bookmarks.clear", CM_CLEAR_ALL_BOOKMARKS, CM_CLEAR_ALL_BOOKMARKS, IDS_MENU_EDIT_CLEAR_ALL_BM, 3},
    {L"viewer.goto", CM_GOTO, CM_GOTO, IDS_MENU_VIEW_GOTO, 1},
    {L"viewer.columns", CM_FIELDS, CM_FIELDS, IDS_MENU_VIEW_FIELDS, 1},
    {L"viewer.fullscreen", CM_FULLSCREEN, CM_FULLSCREEN, IDS_MENU_VIEW_FULLSCREEN, 0},
    {L"encoding.auto", CM_CODING_RECOGNIZE, CM_CODING_RECOGNIZE, IDS_ACTION_ENCODING_AUTO, 0, IDS_MENU_CONVERT_RECOGNIZE},
    {L"encoding.none", CM_CODING_FIRST, CM_CODING_FIRST, IDS_ACTION_ENCODING_NONE, 0, IDS_MENU_CONVERT_CODING_FIRST},
    {L"encoding.set-default", CM_CODING_DEFAULT, CM_CODING_DEFAULT, IDS_ACTION_ENCODING_DEFAULT, 4, IDS_MENU_CONVERT_CODING_DEF},
    {L"encoding.next", CM_CODING_NEXT, CM_CODING_NEXT, IDS_ACTION_ENCODING_NEXT, 4, IDS_MENU_CONVERT_CODING_NEXT},
    {L"encoding.previous", CM_CODING_PREV, CM_CODING_PREV, IDS_ACTION_ENCODING_PREVIOUS, 4, IDS_MENU_CONVERT_CODING_PREV},
    {L"viewer.csv-options", CM_CSV_OPTIONS, CM_CSV_OPTIONS, IDS_MENU_OPTIONS_CSV_OPTIONS, 2},
    {L"viewer.configuration", CM_CONFIGURATION, CM_CONFIGURATION, IDS_MENU_OPTIONS_CONFIG, 0},
    {L"help.contents", CM_HELP_CONTENTS, CM_HELP_CONTENTS, IDS_MENU_HELP_CONTENTS, 0},
    {L"help.index", CM_HELP_INDEX, CM_HELP_INDEX, IDS_MENU_HELP_INDEX, 0},
    {L"help.search", CM_HELP_SEARCH, CM_HELP_SEARCH, IDS_MENU_HELP_SEARCH, 0},
    {L"help.about", CM_ABOUT, CM_ABOUT, IDS_MENU_HELP_ABOUT, 0},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CM_COMMAND_PALETTE, IDS_COMMAND_PALETTE, 0},
};
struct ContextAction
{
    const wchar_t* Context;
    ActionDefinition Action;
};
constexpr ContextAction Dialogs[] = {
    {L"columns", {L"columns.restore", IDC_COL_RESTORE, IDC_COL_RESTORE, IDS_ACTION_COLUMNS_RESTORE, 0}},
    {L"columns", {L"columns.move-up", CM_COLUMNS_MOVE_UP, CM_COLUMNS_MOVE_UP, IDS_ACTION_COLUMNS_UP, 0}},
    {L"columns", {L"columns.move-down", CM_COLUMNS_MOVE_DOWN, CM_COLUMNS_MOVE_DOWN, IDS_ACTION_COLUMNS_DOWN, 0}},
    {L"csv-options", {L"csv.set-default", IDC_CSV_SETDEF, IDC_CSV_SETDEF, IDS_ACTION_CSV_DEFAULT, 0}},
    {L"configuration", {L"configuration.font-menu", IDB_CFG_FONT, IDB_CFG_FONT, IDS_ACTION_FONT_MENU, 0}},
    {L"configuration", {L"configuration.font-default", CM_FONT_DEFAULT, CM_FONT_DEFAULT, IDS_USEDEFAULTFONT, 0}},
    {L"configuration", {L"configuration.font-custom", CM_FONT_CUSTOM, CM_FONT_CUSTOM, IDS_USECUSTOMFONT, 0}},
    {L"configuration", {L"configuration.csv-options", IDB_CFG_CSVOPTIONS, IDB_CFG_CSVOPTIONS, IDS_MENU_OPTIONS_CSV_OPTIONS, 0}},
};
bool DialogContext(const wchar_t* context)
{
    return context && (!std::wcscmp(context, L"columns") || !std::wcscmp(context, L"csv-options") || !std::wcscmp(context, L"configuration"));
}
}
const ActionDefinition* DialogActionForCommand(const wchar_t* context, unsigned command)
{
    if (!DialogContext(context)) return nullptr;
    if (command == CM_COMMAND_PALETTE) return ActionForCommand(command);
    for (const auto& entry : Dialogs)
        if (!std::wcscmp(context, entry.Context) && entry.Action.Command == command) return &entry.Action;
    return nullptr;
}
const ActionDefinition* DialogActionForAdapter(const wchar_t* context, std::uint64_t adapter)
{
    if (!DialogContext(context)) return nullptr;
    if (adapter == SALLY_ACTION_ADAPTER_PALETTE) return ActionForCommand(CM_COMMAND_PALETTE);
    for (const auto& entry : Dialogs)
        if (!std::wcscmp(context, entry.Context) && entry.Action.Adapter == adapter) return &entry.Action;
    return nullptr;
}
const ActionDefinition* ActionForCommand(unsigned command)
{
    for (const auto& action : Definitions)
        if (action.Command == command) return &action;
    return nullptr;
}
const ActionDefinition* ActionForAdapter(std::uint64_t adapter)
{
    for (const auto& action : Definitions)
        if (action.Adapter == adapter) return &action;
    return nullptr;
}
const ActionDefinition* ActionDefinitions(std::size_t& count)
{
    count = sizeof(Definitions) / sizeof(Definitions[0]);
    return Definitions;
}
}
