// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "resource.rh2"

inline bool PanelSortCommand(unsigned command)
{
    switch (command)
    {
    case CM_ACTIVENAME:
    case CM_ACTIVETIME:
    case CM_ACTIVEEXT:
    case CM_ACTIVESIZE:
    case CM_ACTIVEATTR:
    case CM_LEFTNAME:
    case CM_LEFTTIME:
    case CM_LEFTEXT:
    case CM_LEFTSIZE:
    case CM_LEFTATTR:
    case CM_RIGHTNAME:
    case CM_RIGHTTIME:
    case CM_RIGHTEXT:
    case CM_RIGHTSIZE:
    case CM_RIGHTATTR:
        return true;
    default:
        return false;
    }
}

inline bool UnsupportedTreeSortCommand(unsigned command)
{
    switch (command)
    {
    case CM_ACTIVEEXT: case CM_ACTIVESIZE: case CM_ACTIVEATTR:
    case CM_LEFTEXT: case CM_LEFTSIZE: case CM_LEFTATTR:
    case CM_RIGHTEXT: case CM_RIGHTSIZE: case CM_RIGHTATTR:
        return true;
    default: return false;
    }
}

// Tree operations have explicit selected-folder adapters. All other row-based
// commands require a Files presentation, including direct WM_COMMAND dispatch.
inline bool RequiresPanelItems(unsigned command)
{
    if ((command >= CM_VIEWWITH_MIN && command <= CM_VIEWWITH_MAX) ||
        (command >= CM_EDITWITH_MIN && command <= CM_EDITWITH_MAX)) return true;
    switch (command)
    {
    case CM_VIEW: case CM_ALTVIEW: case CM_VIEW_WITH: case CM_EDIT: case CM_EDIT_WITH:
    case CM_CALCDIRSIZES:
    case CM_ACTIVESELECT: case CM_ACTIVEUNSELECT: case CM_ACTIVESELECTALL: case CM_ACTIVEUNSELECTALL:
    case CM_ACTIVEINVERTSEL: case CM_ACTIVEINVERTSELALL:
    case CM_RESELECT: case CM_STORESEL: case CM_RESTORESEL:
    case CM_SELECTBYFOCUSEDEXT: case CM_UNSELECTBYFOCUSEDEXT:
    case CM_SELECTBYFOCUSEDNAME: case CM_UNSELECTBYFOCUSEDNAME:
    case CM_HIDE_SELECTED_NAMES: case CM_HIDE_UNSELECTED_NAMES:
    case CM_GOTO_PREV_SEL: case CM_GOTO_NEXT_SEL:
    case CM_UNPACK:
        return true;
    default: return false;
    }
}

inline bool PanelSubjectCommand(unsigned command)
{
    switch (command)
    {
    case CM_COPYFILES:
    case CM_MOVEFILES:
    case CM_DELETEFILES:
    case CM_RENAMEFILE:
    case CM_CREATEDIR:
    case CM_CHANGEATTR:
    case CM_CONVERTFILES:
    case CM_CHANGECASE:
    case CM_OCCUPIEDSPACE:
    case CM_COMPRESS:
    case CM_UNCOMPRESS:
    case CM_ENCRYPT:
    case CM_DECRYPT:
    case CM_PACK:
    case CM_EMAILFILES:
    case CM_PROPERTIES:
    case CM_SEC_PERMISSIONS:
    case CM_FILELIST:
    case CM_CLIPCUT:
    case CM_CLIPCOPY:
    case CM_CLIPCOPYFULLNAME:
    case CM_CLIPCOPYNAME:
    case CM_CLIPCOPYUNCNAME:
    case CM_OPEN:
    case CM_OPEN_IN_OTHER_PANEL:
    case CM_OPEN_IN_OTHER_PANEL_ACT:
    case CM_AFOCUSSHORTCUT:
    case CM_PANEL_TREE_EXPAND:
    case CM_PANEL_TREE_COLLAPSE:
        return true;
    default:
        return false;
    }
}
inline bool RootSubjectCommandAllowed(unsigned command)
{
    switch (command)
    {
    case CM_COPYFILES:
    case CM_MOVEFILES:
    case CM_DELETEFILES:
    case CM_RENAMEFILE:
    case CM_CLIPCUT:
    case CM_CHANGEATTR:
    case CM_CHANGECASE:
    case CM_CONVERTFILES:
    case CM_COMPRESS:
    case CM_UNCOMPRESS:
    case CM_ENCRYPT:
    case CM_DECRYPT:
    case CM_PACK:
    case CM_EMAILFILES:
    case CM_FILELIST:
    case CM_AFOCUSSHORTCUT:
        return false;
    default:
        return true;
    }
}

// A failed synchronized Files presentation retains its accepted rows privately.
// Neither row commands nor path-level writes may use that covered listing.
inline bool RequiresReadableListing(unsigned command)
{
    if (RequiresPanelItems(command) || PanelSubjectCommand(command) || PanelSortCommand(command)) return true;
    if ((command >= CM_WT_PROFILE_MIN && command <= CM_WT_PROFILE_MAX) ||
        (command >= CM_NEWMENU_MIN && command <= CM_NEWMENU_MAX) ||
        (command >= CM_USERMENU_MIN && command <= CM_USERMENU_MAX) ||
        (command >= CM_PLUGINCMD_MIN && command <= CM_PLUGINCMD_MAX) ||
        (command >= CM_PANEL_SEARCH_FINISH && command <= CM_PANEL_SEARCH_COMPLETE)) return true;
    switch (command)
    {
    case CM_DOSSHELL: case CM_DEFAULT_SHELL_ADMIN: case CM_WT_DEFAULT_PROFILE:
    case CM_OPENACTUALFOLDER:
    case CM_SHELL_SHORTCUT1: case CM_SHELL_SHORTCUT2: case CM_SHELL_SHORTCUT3:
    case CM_CONTEXTMENU:
    case CM_CLIPCOPYFULLPATH:
    case CM_CLIPPASTE: case CM_CLIPPASTELINKS: case CM_NEWMENU:
    case CM_USERMENU: case CM_USERMENUDROP: case CM_LAST_PLUGIN_CMD:
    case CM_FINDFILE: case CM_COMPAREDIRS: case CM_DIRMENU:
    case CM_TAB_OPENFOCUSED: case CM_TAB_TREE: case CM_TAB_NEW: case CM_TAB_DUPLICATE:
    case CM_ACTIVE_AS_OTHER: case CM_LEFT_AS_OTHER: case CM_RIGHT_AS_OTHER:
        return true;
    default: return false;
    }
}

inline bool PanelNavigationCommand(unsigned command)
{
    return (command >= CM_HOTPATH_GO_FIRST && command <= CM_HOTPATH_SET_FREE) ||
           (command >= CM_PANEL_DRIVE_FIRST && command <= CM_PANEL_ENTER);
}
inline bool CommandLineInsertCommand(unsigned command)
{
    return command >= CM_COMMAND_INSERT_NAME && command <= CM_COMMAND_INSERT_ACTIVE_SHORT_PATH;
}
