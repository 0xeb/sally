// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

// The Windows shell's context menus in a disk panel (rule/context-menus/items-menu, folder-menu, background-menu,
// own-verbs, shell-verbs; native ShellAction(saContextMenu), shellsup.cpp): the Windows Qt build hosts the shell's
// menu in Sally's popup, runs the verbs Sally owns itself (common/ShellVerbPolicy.h, as native decides them) and
// lets the shell run the rest in the panel's folder.

#include "QtMainClient.h"
#include "QtMainClientInternal.h"
#include "QtFolderTreePane.h"
#include "../platform/QtNetworkServices.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtShellMenuWin.h"
#include "common/IEnvironment.h"
#include "common/fsutil.h" // IsUNCRootPathW
#include "common/IFileSystem.h"
#include "common/PathModel.h"
#include "common/ShellVerbPolicy.h"
#include "resource.rh2"
#include "texts.rh2" // the tree rows' labels

#include <QEventLoop>
#include <QClipboard>
#include <QGuiApplication>
#include <QPointer>

#include <windows.h>

#include <iterator>
#include <set>

namespace sally::qt
{
    namespace
    {
        std::wstring RootOf(const std::wstring& path)
        {
            const size_t root = PathRootLength(PathFlavor::Windows, path);
            return path.substr(0, root);
        }

        bool SameRoot(const std::wstring& a, const std::wstring& b) // HasTheSameRootPath
        {
            const std::wstring ra = RootOf(a), rb = RootOf(b);
            return !ra.empty() && QtPlatformPathsEqual(ra, rb);
        }

        // the UNC root the connect dialog shows read-only: \\server\share, no trailing separator (ConnectNet's GetRootPath)
        std::wstring UncRoot(const std::wstring& path)
        {
            return PathTrimTrailingSeparators(PathFlavor::Windows, RootOf(path));
        }
    } // namespace

    bool QtMainClient::ShellContextMenu(int panel, bool items, bool folderMenu, const std::vector<int>& subject, const QPoint& global)
    {
        if (archive_[panel] || pluginFs_[panel] || livePaths_[panel].empty())
            return false; // archives and plugin file systems keep Sally's own menus
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        const QtPaneModel& model = box->Model();
        QtShellMenuRequest request;
        request.kind = items ? QtShellMenuKind::Items : folderMenu ? QtShellMenuKind::Folder
                                                                   : QtShellMenuKind::Background;
        request.folder = livePaths_[panel];
        bool oneFolder = false;
        if (items) // the folder's and the background's menus have no items (native's count 0)
            for (const int row : subject)
                request.names.push_back(model.Row(row).name);
        if (items && subject.size() == 1)
            oneFolder = model.Row(subject.front()).kind == PaneRowKind::Dir;
        request.extended = (QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier) != 0; // CMF_EXTENDEDVERBS
        // the background's Paste ("Paste (Change Directory)" for a path) and Paste Shortcut, enabled as the Edit menu's
        const bool pasteable = ClipboardSelection(panel).has_value();
        const bool text = !pasteable && !QGuiApplication::clipboard()->text().isEmpty();
        request.paste = Text(IDS_MENU_EDIT_PASTE);
        if (text)
            request.paste = DecorateMenuAction(request.paste, Text(IDS_PASTE_CHANGE_DIRECTORY));
        request.pasteEnabled = pasteable || text;
        request.pasteShortcut = Text(IDS_MENU_EDIT_PASTELINKS);
        request.pasteShortcutEnabled = pasteable;
        request.newTitle = Text(IDS_MENUNEWTITLE);
        const std::shared_ptr<QtShellMenu> menu = QtShellMenu::Build(static_cast<std::uintptr_t>(window()->winId()), request);
        if (menu == nullptr)
        {
            if (items) // Windows could not provide a context menu for the selected item(s)
                ShowError(IDS_ERRORTITLE, Text(IDS_SHELLMENU_NOSHELLITEMS));
            return true;
        }
        const std::wstring folder = livePaths_[panel];
        const std::wstring pasteFolder = !items ? folder : oneFolder ? PathJoin(PathFlavor::Windows, folder, request.names.front())
                                                                     : std::wstring();
        const size_t count = request.names.size();
        std::set<std::wstring> before; // the panel's names: the first new one is focused (FocusFirstNewItem)
        for (int i = 0; i < model.RowCount(); i++)
            before.insert(model.Row(i).name);
        QPointer<QtMainClient> self(this);
        openMenu_(menu->Rows(), global, [self, panel, items, menu, folder, pasteFolder, count, before, global](unsigned id)
                  {
        if (self == nullptr || id == 0 || self->ActivePanel() != panel || self->livePaths_[panel] != folder)
            return;
        if (id == QtShellMenuPaste) // our Paste into the panel's folder (a path on the clipboard: Change Directory)
        {
            self->NavigationCommand(CM_CLIPPASTE);
            return;
        }
        if (id == QtShellMenuPasteShortcut)
        {
            self->NavigationCommand(CM_CLIPPASTELINKS);
            return;
        }
        const bool shellCommand = id < QtShellMenuBackgroundFirst;
        const std::wstring verb = menu->Verb(id);
        switch (OwnShellMenuCommand(shellCommand, verb, items, count, !pasteFolder.empty(), IsUNCRootPathW(folder.c_str()) != FALSE))
        {
        case ShellMenuOwnCommand::Paste:
            if (pasteFolder == folder)
                self->NavigationCommand(CM_CLIPPASTE);
            else
                self->ClipboardPaste(panel, pasteFolder);
            return;
        case ShellMenuOwnCommand::Copy: self->NavigationCommand(CM_CLIPCOPY); return;
        case ShellMenuOwnCommand::Cut: self->NavigationCommand(CM_CLIPCUT); return;
        case ShellMenuOwnCommand::Delete: self->NavigationCommand(CM_DELETEFILES); return;
        case ShellMenuOwnCommand::MapNetworkDrive: // ConnectNet(TRUE): the panel's UNC root, read-only
            QtPlatformConnectNetworkDrive(static_cast<std::uintptr_t>(self->window()->winId()), UncRoot(folder));
            return;
        case ShellMenuOwnCommand::Rename: self->QuickRename(); return;
        case ShellMenuOwnCommand::None: break;
        }
        IFileSystem& files = QtPlatformFileSystem();
        const DWORD drives = files.QueryLogicalDrives();
        const bool newCommand = !shellCommand && menu->IsNewCommand(id);
        bool released[2] = {false, false};
        // a panel Format sent off the drive stays off it: the drive is never read again
        const bool leftDrive = self->InvokeShellVerb(*menu, id, verb, folder, items, !pasteFolder.empty(), global, released);
        if (self == nullptr)
            return;
        // the folder read again, the first new item focused; a New command's renamed in place (RenameFirstNewItem)
        if (!(leftDrive && released[panel]))
        {
            PathChange refresh;
            refresh.isRefresh = true;
            refresh.focusFirstNew = true;
            self->ChangePath(panel, folder, std::move(refresh));
        }
        if (newCommand)
        {
            auto rename = [self, panel, before] {
                if (self == nullptr)
                    return;
                QtPanelItemsBox* b = (panel == 0 ? self->left_ : self->right_)->ItemsBox();
                const int caret = b->Caret();
                if (self->ActivePanel() == panel && caret >= 0 && caret < b->Model().RowCount() && !before.count(b->Model().Row(caret).name))
                    b->BeginQuickRename(caret);
            };
            if (self->reading_[panel].active || self->pending_[panel].active)
                self->heldCommands_[panel].push_back(rename);
            else
                rename();
        }
        if (files.QueryLogicalDrives() < drives) // a drive unmapped: a panel on it goes to a rescue path
            for (int side = 0; side < 2; side++)
                if (self->listers_[side] != nullptr && files.GetFileAttributes(self->livePaths_[side].c_str()) == INVALID_FILE_ATTRIBUTES)
                    self->ChangeToRescuePath(side);
        if (!(leftDrive && released[1 - panel]))
            self->RefreshPanel(1 - panel); });
        return true;
    }

    wchar_t QtMainClient::NetworkContextMenu(int panel, bool items, const QPoint& global, const std::wstring& path)
    {
        if (!openDropMenu_)
            return 0;
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        const QtPaneModel& model = box->Model();
        QtShellMenuRequest request;
        request.kind = QtShellMenuKind::Network;
        request.extended = (QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier) != 0;
        const auto place = [&path](const std::wstring& name) { return path == L"\\\\" ? path + name : path + L"\\" + name; };
        const auto item = [&model](int row) { return row >= 0 && row < model.RowCount() && model.Row(row).kind != PaneRowKind::UpDir; };
        if (!items)
            request.names.push_back(path);
        else
        {
            for (int i = 0; i < model.RowCount(); i++)
                if (box->Selected(i) && item(i))
                    request.names.push_back(place(model.Row(i).name));
            if (request.names.empty() && item(box->Caret()))
                request.names.push_back(place(model.Row(box->Caret()).name));
        }
        if (request.names.empty())
            return 0;
        const std::wstring focused = items && item(box->Caret()) ? place(model.Row(box->Caret()).name) : std::wstring();
        const std::uintptr_t owner = static_cast<std::uintptr_t>(window()->winId());
        const std::shared_ptr<QtShellMenu> menu = QtShellMenu::Build(owner, request);
        if (menu == nullptr)
            return 0;
        // the plugin waits for its menu (Track with MENU_TRACK_RETURNCMD)
        QPointer<QtMainClient> self(this);
        QEventLoop loop;
        unsigned chosen = 0;
        bool answered = false;
        openDropMenu_(menu->Rows(), QRect(global, QSize(0, 0)), false, [&](unsigned id) {
            chosen = id;
            answered = true;
            loop.quit();
        });
        if (!answered)
            loop.exec();
        if (self == nullptr || chosen == 0)
            return 0;
        if (menu->Verb(chosen) != L"connectNetworkDrive" || focused.empty() || path.size() <= 2)
        {
            menu->Invoke(chosen, std::wstring(), global.x(), global.y());
            return 0;
        }
        // Map Network Drive on a server's share: Windows' dialog, and the plugin shows the new drive itself
        IFileSystem& files = QtPlatformFileSystem();
        const DWORD before = files.QueryLogicalDrives();
        if (!QtPlatformConnectNetworkDrive(owner, focused))
            return 0;
        const DWORD added = files.QueryLogicalDrives() & ~before;
        for (int letter = 0; letter < 26; letter++)
            if ((added & (1u << letter)) != 0)
                return static_cast<wchar_t>(L'A' + letter);
        return 0;
    }

    bool QtMainClient::InvokeShellVerb(QtShellMenu& menu, unsigned id, const std::wstring& verb, const std::wstring& folder, bool items,
                                       bool oneFolder, const QPoint& global, bool (&released)[2])
    {
        // on a drive root's own menu the panels on that drive let go of it first
        const bool driveRoot = PathTrimTrailingSeparators(PathFlavor::Windows, folder).size() <= RootOf(folder).size();
        const ShellMenuPanelRelease release = ShellMenuReleaseFor(id < QtShellMenuBackgroundFirst, verb, items, driveRoot);
        for (int side = 0; side < 2 && release != ShellMenuPanelRelease::None; side++)
            if (listers_[side] != nullptr && SameRoot(livePaths_[side], folder))
            {
                released[side] = true;
                if (release == ShellMenuPanelRelease::ToFixedDrive)
                    ChangeToRescuePath(side); // Format: off the drive for good
                else if (notifier_)
                    notifier_->RemoveWatch(&listers_[side]); // HandsOff(TRUE)
            }
        // the verb's working folder: the system's for the folder's menu or one folder item (so the panel's disk can
        // be unmapped: SetCurrentDirectoryToSystem), else the panel's (Open With finds a name with spaces)
        std::wstring current = folder;
        if ((!items || oneFolder) && (gEnvironment == nullptr || !gEnvironment->GetSystemDirectory(current).success))
            current.clear();
        if (!current.empty() && gEnvironment != nullptr)
            gEnvironment->SetCurrentDirectory(current.c_str());
        QPointer<QtMainClient> self(this);
        menu.Invoke(id, folder, global.x(), global.y());
        for (int side = 0; self != nullptr && side < 2; side++)
            if (released[side] && release == ShellMenuPanelRelease::WhileInvoking)
                Watch(side, true); // HandsOff(FALSE)
        return release == ShellMenuPanelRelease::ToFixedDrive;
    }

    void QtMainClient::TreeShellMenu(int panel, const TreeSubject& subject, const QPoint& global)
    {
        const bool items = !subject.root; // a drive's root: the folder's own menu
        QtShellMenuRequest request;
        request.kind = items ? QtShellMenuKind::Items : QtShellMenuKind::Folder;
        request.folder = items ? subject.parent : subject.path;
        if (items)
            request.names.push_back(subject.name);
        request.extended = (QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier) != 0; // CMF_EXTENDEDVERBS
        const std::shared_ptr<QtShellMenu> menu = QtShellMenu::Build(static_cast<std::uintptr_t>(window()->winId()), request);
        if (menu == nullptr)
        {
            ShowError(IDS_ERRORTITLE, Text(IDS_SHELLMENU_NOSHELLITEMS));
            return;
        }
        // the tree's own rows after the shell's (shellsup.cpp:2416-2433): expand, collapse, the two orders a tree knows,
        // paste into the folder, its attributes, pack it; their commands from 12020, as native numbers them
        constexpr unsigned treeMenuFirst = 12020;
        static constexpr unsigned treeCommands[] = {CM_PANEL_TREE_EXPAND, CM_PANEL_TREE_COLLAPSE, CM_ACTIVENAME, CM_ACTIVETIME,
                                                    CM_CLIPPASTE, CM_CHANGEATTR, CM_PACK};
        static constexpr std::uint32_t treeLabels[] = {IDS_TREE_ACTION_EXPAND, IDS_TREE_ACTION_COLLAPSE, IDS_TBTT_SORTBYNAME,
                                                       IDS_TBTT_SORTBYDATE, IDS_MENU_EDIT_PASTE, IDS_MENU_FILES_CHANGEATTR,
                                                       IDS_MENU_FILES_PACK};
        std::vector<QtMenuPopupRow> rows = menu->Rows();
        rows.emplace_back().separator = true;
        for (size_t i = 0; i < std::size(treeCommands); ++i)
        {
            auto& row = rows.emplace_back();
            row.id = treeMenuFirst + static_cast<unsigned>(i);
            row.text = Text(treeLabels[i]);
            row.unavailable = treeCommands[i] == CM_CLIPPASTE ? !ClipboardSelection(panel).has_value()
                                                              : !NavigationCommandEnabled(treeCommands[i], true);
        }
        QPointer<QtMainClient> self(this);
        openMenu_(rows, global, [self, panel, items, menu, subject, global, folder = request.folder](unsigned id) {
            if (self == nullptr || id == 0 || self->ActivePanel() != panel || !self->TreeSubjectCurrent(panel, subject))
                return;
            if (id >= treeMenuFirst && id < treeMenuFirst + std::size(treeCommands)) // one of the tree's own rows
            {
                const unsigned command = treeCommands[id - treeMenuFirst];
                if (command == CM_CLIPPASTE)
                    self->ClipboardPaste(panel, subject.path);
                else
                    self->NavigationCommand(command);
                return;
            }
            const bool shellCommand = id < QtShellMenuBackgroundFirst;
            const std::wstring verb = menu->Verb(id);
            switch (OwnShellMenuCommand(shellCommand, verb, items, items ? 1 : 0, true, IsUNCRootPathW(folder.c_str()) != FALSE))
            {
            case ShellMenuOwnCommand::Paste: self->ClipboardPaste(panel, subject.path); return;
            case ShellMenuOwnCommand::Copy: self->NavigationCommand(CM_CLIPCOPY); return;
            case ShellMenuOwnCommand::Cut: self->NavigationCommand(CM_CLIPCUT); return;
            case ShellMenuOwnCommand::Delete: self->NavigationCommand(CM_DELETEFILES); return;
            case ShellMenuOwnCommand::MapNetworkDrive:
                QtPlatformConnectNetworkDrive(static_cast<std::uintptr_t>(self->window()->winId()), UncRoot(folder));
                return;
            case ShellMenuOwnCommand::Rename: self->NavigationCommand(CM_RENAMEFILE); return;
            case ShellMenuOwnCommand::None: break;
            }
            bool released[2] = {false, false};
            const bool leftDrive = self->InvokeShellVerb(*menu, id, verb, folder, items, true, global, released);
            if (self == nullptr)
                return;
            for (int side = 0; side < 2; side++) // what the verb made or removed is read again
            {
                if (leftDrive && released[side])
                    continue;
                if (auto* view = (side ? self->right_ : self->left_)->TreePane())
                    view->FolderChanged(folder);
                if (self->listers_[side] != nullptr)
                    self->RefreshPanel(side);
            }
        });
    }

    void QtMainClient::DriveShellMenu(const std::wstring& root, const QPoint& global)
    {
        // CDrivesList::OnContextMenu: the menu of the drive's root; the panels on it let go of it while a command runs
        QtShellMenuRequest request;
        request.kind = QtShellMenuKind::Folder;
        request.folder = root;
        request.withoutNew = true;
        const std::shared_ptr<QtShellMenu> menu = QtShellMenu::Build(static_cast<std::uintptr_t>(window()->winId()), request);
        if (menu == nullptr)
            return;
        QPointer<QtMainClient> self(this);
        openMenu_(menu->Rows(), global, [self, menu, root, global](unsigned id) {
            if (self == nullptr || id == 0)
                return;
            bool released[2] = {false, false};
            const bool leftDrive = self->InvokeShellVerb(*menu, id, menu->Verb(id), root, false, true, global, released);
            for (int side = 0; self != nullptr && side < 2; side++) // ejected or unmapped
                if (!(leftDrive && released[side]) && self->listers_[side] != nullptr && SameRoot(self->livePaths_[side], root) &&
                    QtPlatformFileSystem().GetFileAttributes(self->livePaths_[side].c_str()) == INVALID_FILE_ATTRIBUTES)
                    self->ChangeToRescuePath(side);
        });
    }

    std::vector<QtMenuPopupRow> QtMainClient::ShellNewMenuRows()
    {
        // CML_FILES_NEW's WM_USER_INITMENUPOPUP (main_window_commands_help.cpp): the active disk folder's New submenu, built
        // afresh at each opening; none (off disk, or the shell has none): a greyed "Menu New is not available."
        const int panel = ActivePanel();
        newShellMenu_.reset();
        if (listers_[panel] != nullptr && !archive_[panel] && !pluginFs_[panel] && !livePaths_[panel].empty())
        {
            QtShellMenuRequest request;
            request.kind = QtShellMenuKind::New;
            request.folder = livePaths_[panel];
            request.extended = (QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier) != 0;
            request.newFirst = CM_NEWMENU_MIN;
            request.newLast = CM_NEWMENU_MAX;
            newShellMenu_ = QtShellMenu::Build(static_cast<std::uintptr_t>(window()->winId()), request);
        }
        std::vector<QtMenuPopupRow> rows;
        if (newShellMenu_ != nullptr)
            rows = newShellMenu_->Rows();
        if (rows.empty())
        {
            QtMenuPopupRow none;
            none.text = Text(IDS_NEWISNOTAVAILABLE);
            none.unavailable = true;
            rows.push_back(none);
        }
        return rows;
    }

    void QtMainClient::ShellNewCommand(unsigned id)
    {
        // menu_new: the shell creates the item in the active panel's folder; the panel focuses the new item and renames it
        // in place (FocusFirstNewItem, RenameFirstNewItem)
        const int panel = ActivePanel();
        const std::shared_ptr<QtShellMenu> menu = newShellMenu_;
        if (menu == nullptr || listers_[panel] == nullptr || livePaths_[panel].empty())
            return;
        workDirectories_.Worked(panel); // UserWorkedOnThisPath
        const std::wstring folder = livePaths_[panel];
        std::set<std::wstring> before;
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            before.insert(box->Model().Row(i).name);
        menu->Invoke(id, folder);
        PathChange refresh;
        refresh.isRefresh = true;
        refresh.focusFirstNew = true;
        ChangePath(panel, folder, std::move(refresh));
        QPointer<QtMainClient> self(this);
        auto rename = [self, panel, before]
        {
            if (self == nullptr)
                return;
            QtPanelItemsBox* b = (panel == 0 ? self->left_ : self->right_)->ItemsBox();
            const int caret = b->Caret();
            if (self->ActivePanel() == panel && caret >= 0 && caret < b->Model().RowCount() && !before.count(b->Model().Row(caret).name))
                b->BeginQuickRename(caret);
        };
        if (reading_[panel].active || pending_[panel].active)
            heldCommands_[panel].push_back(rename);
        else
            rename();
    }
} // namespace sally::qt
