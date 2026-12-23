// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Windows shell's context menus as both Sally frontends host them (native ShellAction(saContextMenu) and the
// Windows Qt build): the menus bound to folders and items, the verbs of their commands, the shell's calls made
// so a misbehaving extension cannot end Sally. The folder's background menu and its New submenu:
// Win32ShellBackgroundMenu.h.

#include <windows.h>
#include <shlobj.h>
#include <string>
#include <vector>

namespace sally::shell
{
    // The folder 'dir' as a shell folder (SHParseDisplayName): null when the shell cannot bind it, or when a
    // component ends in a space or a dot (the shell would silently bind the trimmed name). The caller releases it.
    IShellFolder* BindFolderW(const wchar_t* dir);

    // The menu of 'names' in 'folder' (GetUIObjectOf): a name the folder cannot resolve is left out rather than the
    // whole menu lost; 'resolved' (optional) counts the ones resolved. Null when none is.
    IContextMenu2* ItemsContextMenu(HWND owner, const wchar_t* folder, const std::vector<std::wstring>& names, int* resolved);

    // The menu of places of the network given by their full names: two backslashes (the network itself), a server or a
    // share, all with the same parent; one the shell does not know is left out. Null when it knows none.
    IContextMenu2* NetworkContextMenu(HWND owner, const std::vector<std::wstring>& places);

    // The menu of the folder 'dir' itself, as an item of its parent (Open, Explore, Properties...).
    IContextMenu2* FolderContextMenu(HWND owner, const wchar_t* dir);

    // The shell's calls into an extension, each made so a fault in it is caught (a caller with its own crash
    // handling passes its own): GetCommandString into 'buffer' ('capacity' characters declared), QueryContextMenu,
    // a menu message (WM_INITMENUPOPUP, WM_MEASUREITEM, WM_DRAWITEM, WM_MENUCHAR: IContextMenu3 when there is one).
    using CommandStringCall = HRESULT (*)(IContextMenu2* menu, UINT_PTR command, wchar_t* buffer, UINT capacity);
    HRESULT GuardedCommandString(IContextMenu2* menu, UINT_PTR command, wchar_t* buffer, UINT capacity);
    HRESULT GuardedQueryContextMenu(IContextMenu2* menu, HMENU into, UINT first, UINT last, UINT flags);
    HRESULT GuardedMenuMessage(IContextMenu2* menu, UINT message, WPARAM wParam, LPARAM lParam, LRESULT* result);

    // The canonical verb (GCS_VERBW) of 'command': the 200 characters the contract declares, with room for the
    // extensions that count bytes; empty when the extension has none.
    HRESULT ContextMenuVerb(IContextMenu2* menu, UINT_PTR command, std::wstring& verb,
                            CommandStringCall call = GuardedCommandString);

    // Two separators in a row (the extensions' habit) become one.
    void RemoveUselessSeparators(HMENU menu);
} // namespace sally::shell
