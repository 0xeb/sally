// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainMenuTemplate.h"
#include "MainToolBarButtons.h"

inline MainMenuEnabler ToolBarButtonEnabler(int tbbe)
{
    switch (tbbe)
    {
    case TBBE_CREATE_DIR: return MainMenuEnabler::CreateDir;
    case TBBE_PARENT_DIR: return MainMenuEnabler::UpDir;
    case TBBE_ROOT_DIR: return MainMenuEnabler::RootDir;
    case TBBE_BACK: return MainMenuEnabler::Backward;
    case TBBE_FORWARD: return MainMenuEnabler::Forward;
    case TBBE_PROPERTIES: return MainMenuEnabler::ShowProperties;
    case TBBE_USER_MENU_DROP: return MainMenuEnabler::OnDisk;
    case TBBE_COPY: return MainMenuEnabler::FilesCopy;
    case TBBE_MOVE: return MainMenuEnabler::FilesMove;
    case TBBE_DELETE: return MainMenuEnabler::FilesDelete;
    case TBBE_COMPRESS: return MainMenuEnabler::FilesOnDiskCompress;
    case TBBE_UNCOMPRESS: return MainMenuEnabler::FilesOnDiskCompress;
    case TBBE_QUICK_RENAME: return MainMenuEnabler::QuickRename;
    case TBBE_CHANGE_CASE: return MainMenuEnabler::FilesOnDisk;
    case TBBE_VIEW: return MainMenuEnabler::ViewFile;
    case TBBE_EDIT: return MainMenuEnabler::FileOnDiskOrArchive;
    case TBBE_CLIPBOARD_CUT: return MainMenuEnabler::FilesOnDisk;
    case TBBE_CLIPBOARD_COPY: return MainMenuEnabler::FilesOnDiskOrArchive;
    case TBBE_CLIPBOARD_PASTE: return MainMenuEnabler::Paste;
    case TBBE_CHANGE_ATTR: return MainMenuEnabler::ChangeAttrs;
    case TBBE_DRIVE_INFO: return MainMenuEnabler::DriveInfo;
    case TBBE_UNSELECT: return MainMenuEnabler::Selected;
    case TBBE_PACK: return MainMenuEnabler::FilesOnDisk;
    case TBBE_UNPACK: return MainMenuEnabler::FileOnDisk;
    case TBBE_OPEN_ACTIVE: return MainMenuEnabler::OpenActiveFolder;
    case TBBE_PERMISSIONS: return MainMenuEnabler::Permissions;
    case TBBE_CONVERT: return MainMenuEnabler::FilesOnDisk;
    case TBBE_UNSELECT_ALL: return MainMenuEnabler::Selected;
    case TBBE_ALTVIEW: return MainMenuEnabler::ViewFile;
    case TBBE_OCCUPIEDSPACE: return MainMenuEnabler::OccupiedSpace;
    case TBBE_EDITNEW: return MainMenuEnabler::OnDisk;
    case TBBE_CONTEXTMENU: return MainMenuEnabler::ItemsContextMenu;
    case TBBE_VIEWWITH: return MainMenuEnabler::ViewFile;
    case TBBE_EDITWITH: return MainMenuEnabler::FileOnDiskOrArchive;
    case TBBE_CALCDIRSIZES: return MainMenuEnabler::CalcDirSizes;
    case TBBE_USER_MENU: return MainMenuEnabler::OnDisk;
    case TBBE_EMAIL: return MainMenuEnabler::FilesOnDisk;
    case TBBE_PREV_SELECTED: return MainMenuEnabler::SelGotoPrev;
    case TBBE_NEXT_SELECTED: return MainMenuEnabler::SelGotoNext;
    case TBBE_RESELECT: return MainMenuEnabler::SelectionStored;
    case TBBE_PASTESHORTCUT: return MainMenuEnabler::PasteLinksOnDisk;
    case TBBE_FOCUSSHORTCUT: return MainMenuEnabler::FileOrDirLinkOnDisk;
    case TBBE_SAVESELECTION: return MainMenuEnabler::Selected;
    case TBBE_LOADSELECTION: return MainMenuEnabler::GlobalSelStored;
    case TBBE_NEW: return MainMenuEnabler::OnDisk;
    case TBBE_SEL_BY_EXT: return MainMenuEnabler::FileDir;
    case TBBE_UNSEL_BY_EXT: return MainMenuEnabler::FileDirANDSelected;
    case TBBE_SEL_BY_NAME: return MainMenuEnabler::FileDir;
    case TBBE_UNSEL_BY_NAME: return MainMenuEnabler::FileDirANDSelected;
    case TBBE_HIDE_SELECTED: return MainMenuEnabler::Selected;
    case TBBE_HIDE_UNSELECTED: return MainMenuEnabler::Unselected;
    case TBBE_SHOW_ALL: return MainMenuEnabler::HiddenNames;
    default: return MainMenuEnabler::None;
    }
}
