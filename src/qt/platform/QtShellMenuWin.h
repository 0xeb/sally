// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Windows shell's context menus in a disk panel (rule/context-menus/items-menu, folder-menu, background-menu;
// native ShellAction(saContextMenu), shellsup.cpp), hosted in Sally's own popup as CMenuPopup hosts them: the menu
// built through common/Win32ShellContextMenu.h and Win32ShellBackgroundMenu.h, its rows for QtMenuPopup (the shell
// fills a submenu as it opens and draws its owner-drawn rows), the chosen command's verb and its invocation.

#include "../mainwindow/QtMainFrameSpec.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sally::qt
{
    enum class QtShellMenuKind
    {
        Items,      // the selection's (or the focused item's) menu
        Folder,     // the panel's folder itself (Alt+Shift+F10), New appended
        Background, // a click below the items: Explore and Open, Paste, Paste Shortcut, the folder's background menu
        Network,    // places of the network by their full names (itself, a server, a share), all of one parent
        New,        // Files > New and the toolbar's New: the folder's New submenu alone (rule/context-menus/new-menu)
    };

    struct QtShellMenuRequest
    {
        QtShellMenuKind kind = QtShellMenuKind::Items;
        std::wstring folder;             // the panel's folder
        std::vector<std::wstring> names; // Items: the subject's names in it
        bool extended = false;           // Shift held: the extended verbs (CMF_EXTENDEDVERBS)
        bool withoutNew = false;         // Folder: nothing appended (a drive's menu)
        // Background: Sally's own rows (IDS_MENU_EDIT_PASTE, decorated "(Change Directory)" for a path on the clipboard;
        // IDS_MENU_EDIT_PASTELINKS) and whether each is enabled; Folder: the New submenu's title (IDS_MENUNEWTITLE)
        std::wstring paste;
        bool pasteEnabled = false;
        std::wstring pasteShortcut;
        bool pasteShortcutEnabled = false;
        std::wstring newTitle;
        // New: the commands' range (CM_NEWMENU_MIN..CM_NEWMENU_MAX)
        unsigned newFirst = 0;
        unsigned newLast = 0;
    };

    // the command ranges native uses: the shell's menu below 5000, the background or New menu from 5000, Sally's rows
    constexpr unsigned QtShellMenuBackgroundFirst = 5000;
    constexpr unsigned QtShellMenuPaste = 10000;
    constexpr unsigned QtShellMenuPasteShortcut = 10001;

    class QtShellMenu : public std::enable_shared_from_this<QtShellMenu>
    {
    public:
        // null when Windows provides no menu for the subject (IDS_SHELLMENU_NOSHELLITEMS); 'owner' the main window
        static std::shared_ptr<QtShellMenu> Build(std::uintptr_t owner, const QtShellMenuRequest& request);
        ~QtShellMenu();
        QtShellMenu(const QtShellMenu&) = delete;
        QtShellMenu& operator=(const QtShellMenu&) = delete;

        // the menu's rows (their ids the commands); the rows keep this menu alive
        std::vector<QtMenuPopupRow> Rows();
        // the canonical verb of a command of the shell's own menu (below QtShellMenuBackgroundFirst), else empty
        std::wstring Verb(unsigned command) const;
        // a command of the folder's New submenu (the new item is then renamed in place)
        bool IsNewCommand(unsigned command) const;
        // the shell runs 'command' in 'directory' (CMINVOKECOMMANDINFOEX), invoked at the screen point 'x', 'y'
        long Invoke(unsigned command, const std::wstring& directory, int x, int y);
        // without an invoke point (Files > New: CMainWindow's menu_new)
        long Invoke(unsigned command, const std::wstring& directory);

        struct State;

    private:
        QtShellMenu();
        std::unique_ptr<State> state_;
    };
} // namespace sally::qt
