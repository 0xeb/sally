// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The main menu, toolkit-neutral: every row of native's MainMenuTemplate - its
// kind, text, skill levels, command, toolbar image and the enabler that greys it - so that
// native Sally (menu_builders.cpp, which gives each enabler its variable) and the Qt frontend
// build the same menus. Formerly MainMenuTemplate[] in menu_builders.cpp.

#include "MainToolBarButtons.h" // IDX_TB_*
#include "texts.rh2"            // IDS_MENU_*
#include "resource.rh2"         // CM_*, CML_*
#include "common/supporter/Supporter.rh" // IDS_SUP_* (the supporter items of the Help menu)

// MNTT_* and MNTS_* (the plugin interface's menu templates)
constexpr int MainMenuItem = 1;       // MNTT_IT
constexpr int MainMenuPopupBegin = 2; // MNTT_PB
constexpr int MainMenuPopupEnd = 3;   // MNTT_PE
constexpr int MainMenuSeparator = 4;  // MNTT_SP
constexpr unsigned char MainMenuBeginner = 0x01;     // MNTS_B
constexpr unsigned char MainMenuIntermediate = 0x02; // MNTS_I
constexpr unsigned char MainMenuAdvanced = 0x04;     // MNTS_A

// CfgSkillLevelToMenu: the configuration's level (SKILL_LEVEL_BEGINNER 0, INTERMEDIATE 1, ADVANCED 2) as the
// menus' (MENU_LEVEL_*); any other value the full menu
constexpr unsigned char MainMenuSkillFromConfig(int skillLevel)
{
    return skillLevel == 0 ? MainMenuBeginner : skillLevel == 1 ? MainMenuIntermediate : MainMenuAdvanced;
}

// The variable that enables a row (native's Enabler*; none: always enabled)
enum class MainMenuEnabler : unsigned char
{
    None,
    LeftBackward,
    LeftForward,
    LeftUpDir,
    LeftRootDir,
    CustomizeLeftView,
    QuickRename,
    ViewFile,
    FileOnDiskOrArchive,
    OnDisk,
    FilesCopy,
    FilesMove,
    FilesOnDisk,
    FilesDelete,
    ShowProperties,
    Permissions,
    ChangeAttrs,
    FilesOnDiskCompress,
    FilesOnDiskEncrypt,
    FileOnDisk,
    FilesOnDiskOrArchive,
    Paste,
    PasteLinksOnDisk,
    FileDir,
    Selected,
    SelectionStored,
    GlobalSelStored,
    FileDirANDSelected,
    Unselected,
    HiddenNames,
    SelGotoPrev,
    SelGotoNext,
    CreateDir,
    OccupiedSpace,
    CalcDirSizes,
    DriveInfo,
    Files,
    FileOrDirLinkOnDisk,
    FileHistory,
    DirHistory,
    OpenActiveFolder,
    RightBackward,
    RightForward,
    RightUpDir,
    RightRootDir,
    CustomizeRightView,
    // the active panel's, which only the toolbars use (ToolBarButtons' first enabler)
    UpDir,
    RootDir,
    Backward,
    Forward,
    ItemsContextMenu
};

struct MainMenuRow
{
    int type;
    int textResId;
    unsigned char skill;
    unsigned id;
    short imageIndex;
    unsigned state;
    MainMenuEnabler enabler;
};

// A popup's rows follow its MainMenuPopupBegin up to the matching MainMenuPopupEnd.
constexpr MainMenuRow MainMenuRows[] =
    {
        {MainMenuPopupBegin, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        // Left
        {MainMenuPopupBegin, IDS_MENU_LEFT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_LEFT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_CHANGEDRIVE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_LCHANGEDRIVE, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_LEFT_GO, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_LEFT_GO, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_GO_BACK, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_LBACK, IDX_TB_BACK, 0, MainMenuEnabler::LeftBackward},
        {MainMenuItem, IDS_MENU_LEFT_GO_FORWARD, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_LFORWARD, IDX_TB_FORWARD, 0, MainMenuEnabler::LeftForward},
        {MainMenuItem, IDS_MENU_LEFT_GO_UPDIR, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_LPARENTDIR, IDX_TB_PARENTDIR, 0, MainMenuEnabler::LeftUpDir},
        {MainMenuItem, IDS_MENU_LEFT_GO_ROOT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_LROOTDIR, IDX_TB_ROOTDIR, 0, MainMenuEnabler::LeftRootDir},
        {MainMenuItem, IDS_MENU_LEFT_GO_OTHER, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_LEFT_AS_OTHER, IDX_TB_AS_OTHER_PANEL, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        // TRANSLATOR_INSERT: IDS_BRIEF_VIEW, IDS_DETAILED_VIEW, IDS_ICONS_VIEW, IDS_THUMBNAILS_VIEW, IDS_TILES_VIEW, IDS_TYPES_VIEW
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_LEFT_VIEWS1, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_LEFT_VIEWS2, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_LEFT_SORTBY, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_LEFT_SORTBY, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuPopupBegin, IDS_MENU_LEFT_VSB, MainMenuAdvanced, CML_LEFT_VISIBLE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_VSB_DIRLINE, MainMenuAdvanced, CM_LEFTDIRLINE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_VSB_HDRLINE, MainMenuAdvanced, CM_LEFTHEADER, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_VSB_INFOLINE, MainMenuAdvanced, CM_LEFTSTATUS, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuItem, IDS_MENU_LEFT_VIEW, MainMenuAdvanced, CM_LCUSTOMIZEVIEW, -1, 0, MainMenuEnabler::CustomizeLeftView},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_ZOOM, MainMenuIntermediate | MainMenuAdvanced, CM_LEFTZOOMPANEL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_SWAPPANELS, MainMenuIntermediate | MainMenuAdvanced, CM_SWAPPANELS, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_FILTER, MainMenuIntermediate | MainMenuAdvanced, CM_LCHANGEFILTER, IDX_TB_FILTER, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_REFRESH, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_LEFTREFRESH, IDX_TB_REFRESH, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},

        // Files
        {MainMenuPopupBegin, IDS_MENU_FILES, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_FILES, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_FILES_RENAME, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_RENAMEFILE, IDX_TB_QUICKRENAME, 0, MainMenuEnabler::QuickRename},
        {MainMenuItem, IDS_MENU_FILES_VIEW, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_VIEW, IDX_TB_VIEW, 0, MainMenuEnabler::ViewFile},
        {MainMenuItem, IDS_MENU_FILES_ALTVIEW, MainMenuIntermediate | MainMenuAdvanced, CM_ALTVIEW, -1, 0, MainMenuEnabler::ViewFile},
        {MainMenuPopupBegin, IDS_MENU_FILES_VIEWWITH, MainMenuAdvanced, CML_FILES_VIEWWITH, -1, 0, MainMenuEnabler::ViewFile},
        {MainMenuPopupEnd},
        {MainMenuItem, IDS_MENU_FILES_EDIT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_EDIT, IDX_TB_EDIT, 0, MainMenuEnabler::FileOnDiskOrArchive},
        {MainMenuPopupBegin, IDS_MENU_FILES_EDITWITH, MainMenuAdvanced, CML_FILES_EDITWITH, -1, 0, MainMenuEnabler::FileOnDiskOrArchive},
        {MainMenuPopupEnd},
        {MainMenuItem, IDS_MENU_FILES_EDITNEW, MainMenuIntermediate | MainMenuAdvanced, CM_EDITNEW, -1, 0, MainMenuEnabler::OnDisk},
        {MainMenuItem, IDS_MENU_FILES_COPY, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_COPYFILES, IDX_TB_COPY, 0, MainMenuEnabler::FilesCopy},
        {MainMenuItem, IDS_MENU_FILES_MOVE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_MOVEFILES, IDX_TB_MOVE, 0, MainMenuEnabler::FilesMove},
        {MainMenuItem, IDS_MENU_FILES_EMAIL, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_EMAILFILES, -1, 0, MainMenuEnabler::FilesOnDisk},
        {MainMenuItem, IDS_MENU_FILES_DELETE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_DELETEFILES, IDX_TB_DELETE, 0, MainMenuEnabler::FilesDelete},
        {MainMenuItem, IDS_MENU_FILES_PROPERTIES, MainMenuIntermediate | MainMenuAdvanced, CM_PROPERTIES, IDX_TB_PROPERTIES, 0, MainMenuEnabler::ShowProperties},
        {MainMenuItem, IDS_MENU_FILES_SECURITY, MainMenuAdvanced, CM_SEC_PERMISSIONS, IDX_TB_PERMISSIONS, 0, MainMenuEnabler::Permissions},

        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_FILES_CHANGEATTR, MainMenuIntermediate | MainMenuAdvanced, CM_CHANGEATTR, IDX_TB_CHANGEATTR, 0, MainMenuEnabler::ChangeAttrs},
        {MainMenuPopupBegin, IDS_MENU_FILES_NTFS, MainMenuIntermediate | MainMenuAdvanced, CML_FILES_NTFS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_FILES_COMPRESS, MainMenuIntermediate | MainMenuAdvanced, CM_COMPRESS, -1, 0, MainMenuEnabler::FilesOnDiskCompress},
        {MainMenuItem, IDS_MENU_FILES_UNCOMPRESS, MainMenuIntermediate | MainMenuAdvanced, CM_UNCOMPRESS, -1, 0, MainMenuEnabler::FilesOnDiskCompress},
        {MainMenuItem, IDS_MENU_FILES_ENCRYPT, MainMenuIntermediate | MainMenuAdvanced, CM_ENCRYPT, -1, 0, MainMenuEnabler::FilesOnDiskEncrypt},
        {MainMenuItem, IDS_MENU_FILES_DECRYPT, MainMenuIntermediate | MainMenuAdvanced, CM_DECRYPT, -1, 0, MainMenuEnabler::FilesOnDiskEncrypt},
        {MainMenuPopupEnd},
        {MainMenuItem, IDS_MENU_FILES_CHANGECASE, MainMenuIntermediate | MainMenuAdvanced, CM_CHANGECASE, -1, 0, MainMenuEnabler::FilesOnDisk},
        {MainMenuItem, IDS_MENU_FILES_CONVERT, MainMenuAdvanced, CM_CONVERTFILES, IDX_TB_CONVERT, 0, MainMenuEnabler::FilesOnDisk},
        {MainMenuItem, IDS_MENU_FILES_PACK, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_PACK, IDX_TB_PACK, 0, MainMenuEnabler::FilesOnDisk},
        {MainMenuItem, IDS_MENU_FILES_UNPACK, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_UNPACK, IDX_TB_UNPACK, 0, MainMenuEnabler::FileOnDisk},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_FILES_NEW, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_FILES_NEW, -1, 0, MainMenuEnabler::OnDisk},
        {MainMenuPopupEnd},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_FILES_EXIT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_EXIT, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},

        // Edit
        {MainMenuPopupBegin, IDS_MENU_EDIT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_EDIT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_UNDO, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_UNDO, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_CUT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_CLIPCUT, IDX_TB_CLIPBOARDCUT, 0, MainMenuEnabler::FilesOnDisk},
        {MainMenuItem, IDS_MENU_EDIT_COPY, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_CLIPCOPY, IDX_TB_CLIPBOARDCOPY, 0, MainMenuEnabler::FilesOnDiskOrArchive},
        {MainMenuItem, IDS_MENU_EDIT_PASTE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_CLIPPASTE, IDX_TB_CLIPBOARDPASTE, 0, MainMenuEnabler::Paste}, // !ATTENTION! !WARNING!, the item is modified in CMainWindow/WM_USER_INITMENUPOPUP (when there is text on the clipboard, "Change Directory" is added)
        {MainMenuItem, IDS_MENU_EDIT_PASTELINKS, MainMenuIntermediate | MainMenuAdvanced, CM_CLIPPASTELINKS, -1, 0, MainMenuEnabler::PasteLinksOnDisk},
        {MainMenuSeparator, -1, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_COPYFULLNAME, MainMenuIntermediate | MainMenuAdvanced, CM_CLIPCOPYFULLNAME, -1, 0, MainMenuEnabler::FileDir},
        {MainMenuItem, IDS_MENU_EDIT_COPYNAME, MainMenuAdvanced, CM_CLIPCOPYNAME, -1, 0, MainMenuEnabler::FileDir},
        {MainMenuItem, IDS_MENU_EDIT_COPYFULLPATH, MainMenuAdvanced, CM_CLIPCOPYFULLPATH, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_COPYUNCNAME, MainMenuAdvanced, CM_CLIPCOPYUNCNAME, -1, 0, MainMenuEnabler::FilesOnDiskOrArchive},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_SELECT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_ACTIVESELECT, IDX_TB_SELECT, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_UNSELECT, MainMenuIntermediate | MainMenuAdvanced, CM_ACTIVEUNSELECT, IDX_TB_UNSELECT, 0, MainMenuEnabler::Selected},
        {MainMenuItem, IDS_MENU_EDIT_INVERTSEL, MainMenuIntermediate | MainMenuAdvanced, CM_ACTIVEINVERTSEL, IDX_TB_INVERTSEL, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_SELECTALL, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_ACTIVESELECTALL, IDX_TB_SELECTALL, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_UNSELECTALL, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_ACTIVEUNSELECTALL, IDX_TB_UNSELECTALL, 0, MainMenuEnabler::Selected},
        {MainMenuItem, IDS_MENU_EDIT_RESELECT, MainMenuIntermediate | MainMenuAdvanced, CM_RESELECT, IDX_TB_RESELECT, 0, MainMenuEnabler::SelectionStored},
        {MainMenuSeparator, -1, MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_EDIT_ADVANCED, MainMenuAdvanced, CML_EDIT_ADVANCED, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_STORESEL, MainMenuAdvanced, CM_STORESEL, IDX_TB_SAVESELECTION, 0, MainMenuEnabler::Selected},
        {MainMenuItem, IDS_MENU_EDIT_RESTORESEL, MainMenuAdvanced, CM_RESTORESEL, IDX_TB_LOADSELECTION, 0, MainMenuEnabler::GlobalSelStored},
        {MainMenuSeparator, -1, MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_BY_SELEXT, MainMenuAdvanced, CM_SELECTBYFOCUSEDEXT, IDX_TB_SEL_BY_EXT, 0, MainMenuEnabler::FileDir},
        {MainMenuItem, IDS_MENU_EDIT_BY_UNSELEXT, MainMenuAdvanced, CM_UNSELECTBYFOCUSEDEXT, IDX_TB_UNSEL_BY_EXT, 0, MainMenuEnabler::FileDirANDSelected},
        {MainMenuSeparator, -1, MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_BY_SELNAME, MainMenuAdvanced, CM_SELECTBYFOCUSEDNAME, IDX_TB_SEL_BY_NAME, 0, MainMenuEnabler::FileDir},
        {MainMenuItem, IDS_MENU_EDIT_BY_UNSELNAME, MainMenuAdvanced, CM_UNSELECTBYFOCUSEDNAME, IDX_TB_UNSEL_BY_NAME, 0, MainMenuEnabler::FileDirANDSelected},
        {MainMenuSeparator, -1, MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_HIDE_SEL, MainMenuAdvanced, CM_HIDE_SELECTED_NAMES, IDX_TB_HIDE_SELECTED, 0, MainMenuEnabler::Selected},
        {MainMenuItem, IDS_MENU_EDIT_HIDE_UNSEL, MainMenuAdvanced, CM_HIDE_UNSELECTED_NAMES, IDX_TB_HIDE_UNSELECTED, 0, MainMenuEnabler::Unselected},
        {MainMenuItem, IDS_MENU_EDIT_SHOW_ALL, MainMenuAdvanced, CM_SHOW_ALL_NAME, IDX_TB_SHOW_ALL, 0, MainMenuEnabler::HiddenNames},
        {MainMenuSeparator, -1, MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_EDIT_PREVSEL, MainMenuAdvanced, CM_GOTO_PREV_SEL, IDX_TB_PREV_SELECTED, 0, MainMenuEnabler::SelGotoPrev},
        {MainMenuItem, IDS_MENU_EDIT_NEXTSEL, MainMenuAdvanced, CM_GOTO_NEXT_SEL, IDX_TB_NEXT_SELECTED, 0, MainMenuEnabler::SelGotoNext},
        {MainMenuPopupEnd},
        {MainMenuPopupEnd},

        // Commands
        {MainMenuPopupBegin, IDS_MENU_CMD, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_COMMANDS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_ACTION_PALETTE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_COMMAND_PALETTE, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_CREATEDIR, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_CREATEDIR, IDX_TB_CREATEDIR, 0, MainMenuEnabler::CreateDir},
        {MainMenuItem, IDS_MENU_CMD_CHANGEDIR, MainMenuIntermediate | MainMenuAdvanced, CM_ACTIVE_CHANGEDIR, IDX_TB_CHANGE_DIR, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_COMPAREDIR, MainMenuIntermediate | MainMenuAdvanced, CM_COMPAREDIRS, IDX_TB_COMPAREDIR, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_OCCUPIED, MainMenuIntermediate | MainMenuAdvanced, CM_OCCUPIEDSPACE, -1, 0, MainMenuEnabler::OccupiedSpace},
        {MainMenuItem, IDS_MENU_CMD_CALCDIRSIZES, MainMenuIntermediate | MainMenuAdvanced, CM_CALCDIRSIZES, -1, 0, MainMenuEnabler::CalcDirSizes},
        //    {MNTT_IT,    IDS_MENU_CMD_MEMDIRSIZES,                     MNTS_A, CM_REMEMBERDIRSIZES,      -1,                      0,                 NULL},
        {MainMenuItem, IDS_MENU_CMD_DRIVEINFO, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_DRIVEINFO, IDX_TB_DRIVEINFO, 0, MainMenuEnabler::DriveInfo},
        {MainMenuItem, IDS_MENU_CMD_FINDFILE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FINDFILE, IDX_TB_FINDFILE, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FILELIST, MainMenuIntermediate | MainMenuAdvanced, CM_FILELIST, -1, 0, MainMenuEnabler::Files},
        {MainMenuItem, IDS_MENU_CMD_FOCUSLNK, MainMenuAdvanced, CM_AFOCUSSHORTCUT, -1, 0, MainMenuEnabler::FileOrDirLinkOnDisk},
        {MainMenuSeparator, -1, MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FILEHISTORY, MainMenuAdvanced, CM_FILEHISTORY, -1, 0, MainMenuEnabler::FileHistory},
        {MainMenuItem, IDS_MENU_CMD_DIRHISTORY, MainMenuAdvanced, CM_DIRHISTORY, -1, 0, MainMenuEnabler::DirHistory},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_CONNECTNET, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_CONNECTNET, IDX_TB_CONNECTNET, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_DISCONNECTNET, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_DISCONNECTNET, IDX_TB_DISCONNECTNET, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_SHARES, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_SHARES, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_SHELL, MainMenuIntermediate | MainMenuAdvanced, CM_DOSSHELL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_DEFAULT_SHELL, MainMenuIntermediate | MainMenuAdvanced, CM_DEFAULT_SHELL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_REFRESHASSOC, MainMenuAdvanced, CM_REFRESHASSOC, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_CMD_USERMENU, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_COMMANDS_USERMENU, -1, 0, MainMenuEnabler::OnDisk},
        {MainMenuPopupEnd},
        {MainMenuPopupBegin, IDS_MENU_CMD_FLD, MainMenuIntermediate | MainMenuAdvanced, CML_COMMANDS_FOLDERS, IDX_TB_OPEN_FOLDER, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_ACTUAL, MainMenuIntermediate | MainMenuAdvanced, CM_OPENACTUALFOLDER, IDX_TB_OPENACTIVE, 0, MainMenuEnabler::OpenActiveFolder},
        {MainMenuSeparator, -1, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_DESKTOP, MainMenuIntermediate | MainMenuAdvanced, CM_OPENDESKTOP, IDX_TB_OPENDESKTOP, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_MYCOMP, MainMenuIntermediate | MainMenuAdvanced, CM_OPENMYCOMP, IDX_TB_OPENMYCOMP, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_CTRLPANEL, MainMenuIntermediate | MainMenuAdvanced, CM_OPENCONROLPANEL, IDX_TB_OPENCONTROL, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_NET, MainMenuIntermediate | MainMenuAdvanced, CM_OPENNETNEIGHBOR, IDX_TB_OPENNETWORK, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_BIN, MainMenuIntermediate | MainMenuAdvanced, CM_OPENRECYCLEBIN, IDX_TB_OPENRECYCLE, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_FONTS, MainMenuIntermediate | MainMenuAdvanced, CM_OPENFONTS, IDX_TB_OPENFONTS, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_PRINTERS, MainMenuIntermediate | MainMenuAdvanced, CM_OPENPRINTERS, IDX_TB_OPENPRINTERS, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_RECENT, MainMenuIntermediate | MainMenuAdvanced, CM_OPENRECENT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_PERSONAL, MainMenuIntermediate | MainMenuAdvanced, CM_OPENPERSONAL, IDX_TB_OPENMYDOC, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_TEMPLATES, MainMenuIntermediate | MainMenuAdvanced, CM_OPENTEMPLATES, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_SENDTO, MainMenuIntermediate | MainMenuAdvanced, CM_OPENSENDTO, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_DESKTOPDIR, MainMenuIntermediate | MainMenuAdvanced, CM_OPENDESKTOPDIR, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_STARTMENU, MainMenuIntermediate | MainMenuAdvanced, CM_OPENSTARTMENU, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_PROGRAMS, MainMenuIntermediate | MainMenuAdvanced, CM_OPENPROGRAMS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_CMD_FLD_STARTUP, MainMenuIntermediate | MainMenuAdvanced, CM_OPENSTARTUP, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        // panel tabs (the active panel's)
        {MainMenuPopupBegin, IDS_MENU_CMD_TABS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_COMMANDS_TABS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_TREE_TOGGLE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_TREE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_NEW, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_NEW, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_SYNC_RETURN, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_SYNC_RETURN, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_DUPLICATE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_DUPLICATE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_OPENFOCUSED, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_OPENFOCUSED, -1, 0, MainMenuEnabler::OnDisk},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_CLOSE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_CLOSE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_CLOSEOTHERS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_CLOSEOTHERS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_REOPEN, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_REOPEN, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_NEXT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_NEXT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_PREV, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_PREV, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_MOVELEFT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_MOVELEFT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_MOVERIGHT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_MOVERIGHT, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_RENAME, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_RENAME, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_LOCK, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_LOCK, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_COLOR, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_COLOR, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_TAB_ALWAYSSHOW, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TAB_TOGGLEBAR, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuPopupEnd},

        // Plugins
        {MainMenuPopupBegin, IDS_MENU_PLG, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_PLUGINS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_PLG_PLUGINS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_PLUGINS, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_PLG_LASTCMD, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_LAST_PLUGIN_CMD, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},

        // Options
        {MainMenuPopupBegin, IDS_MENU_OPT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_OPTIONS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_CONFIGURATION, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_CONFIGURATION, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_OPT_PLUGINS_CFG, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_OPTIONS_PLUGINS, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_SKILLLEVEL, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_SKILLLEVEL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_ARCHAUTOCFG, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_AUTOCONFIG, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_OPT_VSB, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_OPTIONS_VISIBLE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_TOP, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLETOPTOOLBAR, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_PLG, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLEPLUGINSBAR, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_UM, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLEUSERMENUTOOLBAR, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_HP, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLEHOTPATHSBAR, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_DB, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLEDRIVEBAR, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_DB2, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLEDRIVEBAR2, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_MID, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLEMIDDLETOOLBAR, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_EDIT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLEEDITLINE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_BOTTOM, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLEBOTTOMTOOLBAR, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_GRIPS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLE_GRIPS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_VSB_UMLABELS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TOGGLE_UMLABELS, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuPopupBegin, IDS_MENU_OPT_CST, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_CST_TOP, MainMenuIntermediate | MainMenuAdvanced, CM_CUSTOMIZETOP, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_CST_PLG, MainMenuIntermediate | MainMenuAdvanced, CM_CUSTOMIZEPLUGINS, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_CST_UM, MainMenuIntermediate | MainMenuAdvanced, CM_CUSTOMIZEUM, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_CST_HP, MainMenuIntermediate | MainMenuAdvanced, CM_CUSTOMIZEHP, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_CST_LEFT, MainMenuIntermediate | MainMenuAdvanced, CM_CUSTOMIZELEFT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_CST_RIGHT, MainMenuIntermediate | MainMenuAdvanced, CM_CUSTOMIZERIGHT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_CST_MID, MainMenuIntermediate | MainMenuAdvanced, CM_CUSTOMIZEMIDDLE, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuItem, IDS_ALWAYSONTOP, MainMenuAdvanced, CM_ALWAYSONTOP, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_SAVECONFIG, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_SAVECONFIG, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_EXPORTCONFIG, MainMenuIntermediate | MainMenuAdvanced, CM_EXPORTCONFIG, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_OPT_IMPORTCONFIG, MainMenuIntermediate | MainMenuAdvanced, CM_IMPORTCONFIG, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},

        // Right
        {MainMenuPopupBegin, IDS_MENU_RIGHT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_RIGHT, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_RIGHT_CHANGEDRIVE, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_RCHANGEDRIVE, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_LEFT_GO, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_RIGHT_GO, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_GO_BACK, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_RBACK, IDX_TB_BACK, 0, MainMenuEnabler::RightBackward},
        {MainMenuItem, IDS_MENU_LEFT_GO_FORWARD, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_RFORWARD, IDX_TB_FORWARD, 0, MainMenuEnabler::RightForward},
        {MainMenuItem, IDS_MENU_LEFT_GO_UPDIR, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_RPARENTDIR, IDX_TB_PARENTDIR, 0, MainMenuEnabler::RightUpDir},
        {MainMenuItem, IDS_MENU_LEFT_GO_ROOT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_RROOTDIR, IDX_TB_ROOTDIR, 0, MainMenuEnabler::RightRootDir},
        {MainMenuItem, IDS_MENU_LEFT_GO_OTHER, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_RIGHT_AS_OTHER, IDX_TB_AS_OTHER_PANEL, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        // TRANSLATOR_INSERT: IDS_BRIEF_VIEW, IDS_DETAILED_VIEW, IDS_ICONS_VIEW, IDS_THUMBNAILS_VIEW, IDS_TILES_VIEW, IDS_TYPES_VIEW
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_RIGHT_VIEWS1, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_RIGHT_VIEWS2, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupBegin, IDS_MENU_LEFT_SORTBY, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_RIGHT_SORTBY, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuPopupBegin, IDS_MENU_LEFT_VSB, MainMenuAdvanced, CML_RIGHT_VISIBLE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_VSB_DIRLINE, MainMenuAdvanced, CM_RIGHTDIRLINE, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_VSB_HDRLINE, MainMenuAdvanced, CM_RIGHTHEADER, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_VSB_INFOLINE, MainMenuAdvanced, CM_RIGHTSTATUS, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuItem, IDS_MENU_LEFT_VIEW, MainMenuAdvanced, CM_RCUSTOMIZEVIEW, -1, 0, MainMenuEnabler::CustomizeRightView},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_ZOOM, MainMenuIntermediate | MainMenuAdvanced, CM_RIGHTZOOMPANEL, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_SWAPPANELS, MainMenuIntermediate | MainMenuAdvanced, CM_SWAPPANELS, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_FILTER, MainMenuIntermediate | MainMenuAdvanced, CM_RCHANGEFILTER, IDX_TB_FILTER, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_LEFT_REFRESH, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_RIGHTREFRESH, IDX_TB_REFRESH, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},

        // Help
        {MainMenuPopupBegin, IDS_MENU_HELP, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CML_HELP, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_ABOUT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_HELP_ABOUT, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_CONTENTS, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_HELP_CONTENTS, IDX_TB_HELP, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_FORUM, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_FORUM, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_TASKLIST, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_TASKLIST, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_REPORTBUG, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_REPORTBUG, -1, 0, MainMenuEnabler::None},
        {MainMenuSeparator, -1, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, 0, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_MENU_HELP_CHECKNEWVERSION, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_HELP_CHECKNEWVERSION, -1, 0, MainMenuEnabler::None},
        {MainMenuItem, IDS_SUP_SUPPORT, MainMenuBeginner | MainMenuIntermediate | MainMenuAdvanced, CM_HELP_SUPPORT, -1, 0, MainMenuEnabler::None},
        {MainMenuPopupEnd},
        {MainMenuPopupEnd}, // terminator
};
