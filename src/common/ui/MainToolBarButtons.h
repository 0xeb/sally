// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Sally's toolbar buttons, toolkit-neutral: the image strip's indices
// (IDX_TB_*, formerly consts.h), the button indices (TBBE_*, formerly
// toolbar_mainbar_assets.cpp), how each button looks (MainToolBarButtons: its image, stock
// icon, tooltip, drop-downs and SVG; the commands and enablers stay native's
// ToolBarButtons), and the toolbars' default layouts. Native Sally and the Qt frontend build
// their toolbars from the same table.

#include "StockIcons.h"
#include "texts.rh2" // IDS_TBTT_*

//******************************************************************************
//
// ToolBar Bitmap indexes
//
// Items can be added to the array.
// Array is divided into two parts. First are indexes for which there are
// actual images in the bitmap.
// Then follow indexes for the appended stock icons.
// These two groups must always be contiguous and indexes cannot be alternated.
//

#define IDX_TB_CONNECTNET 0    // Connect Network Drive
#define IDX_TB_DISCONNECTNET 1 // Disconnect Network Drive
#define IDX_TB_SHARED_DIRS 2   // Shared Directories
#define IDX_TB_CHANGE_DIR 3    // Change Directory
#define IDX_TB_CREATEDIR 4     // Create Directory
#define IDX_TB_NEW 5           // New
#define IDX_TB_FINDFILE 6      // Find Files
#define IDX_TB_PREV_SELECTED 7 // Previous Selected Item
#define IDX_TB_NEXT_SELECTED 8 // Next Selected Item
#define IDX_TB_SORTBYNAME 9    // Sort by Name
#define IDX_TB_SORTBYTYPE 10   // Sort by Type
#define IDX_TB_SORTBYSIZE 11   // Sort by Size
#define IDX_TB_SORTBYDATE 12   // Sort by Date
#define IDX_TB_PARENTDIR 13    // Parent Directory
#define IDX_TB_ROOTDIR 14      // Root Directory
#define IDX_TB_FILTER 15       // Filter
#define IDX_TB_BACK 16         // Back
#define IDX_TB_FORWARD 17      // Forward
#define IDX_TB_REFRESH 18      // Refresh
#define IDX_TB_SWAPPANELS 19   // Swap Panels
#define IDX_TB_CHANGEATTR 20   // Change Attributes
#define IDX_TB_USERMENU 21     // User Menu
#define IDX_TB_COMMANDSHELL 22 // Command Shell
#define IDX_TB_COPY 23         // Copy
#define IDX_TB_MOVE 24         // Move
#define IDX_TB_DELETE 25       // Delete
// 1x not used
#define IDX_TB_COMPRESS 27       // Compress
#define IDX_TB_UNCOMPRESS 28     // UnCompress
#define IDX_TB_QUICKRENAME 29    // Quick Rename
#define IDX_TB_CHANGECASE 30     // Change Case
#define IDX_TB_VIEW 31           // View
#define IDX_TB_CLIPBOARDCUT 32   // Clipboard Cut
#define IDX_TB_CLIPBOARDCOPY 33  // Clipboard Copy
#define IDX_TB_CLIPBOARDPASTE 34 // Clipboard Paste
#define IDX_TB_PERMISSIONS 35    // Permissions
#define IDX_TB_PROPERTIES 36     // Properties
#define IDX_TB_COMPAREDIR 37     // Comapare Directories
#define IDX_TB_DRIVEINFO 38      // Drive Information
#define IDX_TB_RESELECT 39       // Reselect
#define IDX_TB_HELP 40           // Help
#define IDX_TB_CONTEXTHELP 41    // Context Help
// 1x not used
#define IDX_TB_EDIT 43              // Edit
#define IDX_TB_SORTBYEXT 44         // Sort by Extension
#define IDX_TB_SELECT 45            // Select
#define IDX_TB_UNSELECT 46          // Unselect
#define IDX_TB_INVERTSEL 47         // Invert selection
#define IDX_TB_SELECTALL 48         // Select all
#define IDX_TB_PACK 49              // Pack
#define IDX_TB_UNPACK 50            // UnPack
#define IDX_TB_CONVERT 51           // Convert
#define IDX_TB_UNSELECTALL 52       // Unselect all
#define IDX_TB_VIEW_MODE 53         // View Mode
#define IDX_TB_HOTPATHS 54          // Hot Paths
#define IDX_TB_FOCUS 55             // Focus (green arrow)
#define IDX_TB_STOP 56              // Stop (red circle with cross)
#define IDX_TB_EMAIL 57             // Email Files
#define IDX_TB_EDITNEW 58           // Edit New
#define IDX_TB_PASTESHORTCUT 59     // Paste Shortcut
#define IDX_TB_FOCUSSHORTCUT 60     // Focus Shortcut or Link Target
#define IDX_TB_CALCDIRSIZES 61      // Calculate Directory Sizes
#define IDX_TB_OCCUPIEDSPACE 62     // Calculate Occupied Space
#define IDX_TB_SAVESELECTION 63     // Save Selection
#define IDX_TB_LOADSELECTION 64     // Load Selection
#define IDX_TB_SEL_BY_EXT 65        // Select Files With Same Extension
#define IDX_TB_UNSEL_BY_EXT 66      // Unselect Files With Same Extension
#define IDX_TB_SEL_BY_NAME 67       // Select Files With Same Name
#define IDX_TB_UNSEL_BY_NAME 68     // Unselect Files With Same Name
#define IDX_TB_OPEN_FOLDER 69       // Open Folder
#define IDX_TB_CONFIGURARTION 70    // Configuration
#define IDX_TB_OPEN_IN_OTHER_ACT 71 // Focus Name in Other Panel
#define IDX_TB_OPEN_IN_OTHER 72     // Open Name in Other Panel
#define IDX_TB_AS_OTHER_PANEL 73    // Go To Path From Other Panel
#define IDX_TB_HIDE_UNSELECTED 74   // Hide Unselected Names
#define IDX_TB_HIDE_SELECTED 75     // Hide Selected Names
#define IDX_TB_SHOW_ALL 76          // Show All Names
#define IDX_TB_SMART_COLUMN_MODE 77 // Smart Column Mode

#define IDX_TB_FD 78 // first "dynamic added" index
// following icons will be added to bitmap dynamically
// and some will be the bundled stock icons

#define IDX_TB_CHANGEDRIVEL IDX_TB_FD + 0 // Change Drive Left
#define IDX_TB_CHANGEDRIVER IDX_TB_FD + 1 // Change Drive Right
#define IDX_TB_OPENACTIVE IDX_TB_FD + 2   // Open Active Folder
#define IDX_TB_OPENDESKTOP IDX_TB_FD + 3  // Open Desktop
#define IDX_TB_OPENMYCOMP IDX_TB_FD + 4   // Open Computer
#define IDX_TB_OPENCONTROL IDX_TB_FD + 5  // Open Control Panel
#define IDX_TB_OPENPRINTERS IDX_TB_FD + 6 // Open Printers
#define IDX_TB_OPENNETWORK IDX_TB_FD + 7  // Open Network
#define IDX_TB_OPENRECYCLE IDX_TB_FD + 8  // Open Recycle Bin
#define IDX_TB_OPENFONTS IDX_TB_FD + 9    // Open Fonts
#define IDX_TB_OPENMYDOC IDX_TB_FD + 10   // Open Documents

#define IDX_TB_COUNT IDX_TB_FD + 11 // number of bitmaps including the appended stock icons

//****************************************************************************
//
// TBButtonEnum
//
// Unique indices into the ToolBarButton array - used for addressing this array.
// Items can only be added to the end of this array.
//

#define TBBE_CONNECT_NET 0
#define TBBE_DISCONNECT_NET 1
#define TBBE_CREATE_DIR 2
#define TBBE_FIND_FILE 3
#define TBBE_VIEW_MODE 4 // drive brief
//#define TBBE_DETAILED            5  // removed
#define TBBE_SORT_NAME 6
#define TBBE_SORT_EXT 7
#define TBBE_SORT_SIZE 8
#define TBBE_SORT_DATE 9
//#define TBBE_SORT_ATTR          10  // removed
#define TBBE_PARENT_DIR 11
#define TBBE_ROOT_DIR 12
#define TBBE_FILTER 13
#define TBBE_BACK 14
#define TBBE_FORWARD 15
#define TBBE_REFRESH 16
#define TBBE_SWAP_PANELS 17
#define TBBE_PROPERTIES 18
#define TBBE_USER_MENU_DROP 19
#define TBBE_CMD 20
#define TBBE_COPY 21
#define TBBE_MOVE 22
#define TBBE_DELETE 23
#define TBBE_COMPRESS 24
#define TBBE_UNCOMPRESS 25
#define TBBE_QUICK_RENAME 26
#define TBBE_CHANGE_CASE 27
#define TBBE_VIEW 28
#define TBBE_EDIT 29
#define TBBE_CLIPBOARD_CUT 30
#define TBBE_CLIPBOARD_COPY 31
#define TBBE_CLIPBOARD_PASTE 32
#define TBBE_CHANGE_ATTR 33
#define TBBE_COMPARE_DIR 34
#define TBBE_DRIVE_INFO 35
#define TBBE_CHANGE_DRIVE_L 36
#define TBBE_SELECT 37
#define TBBE_UNSELECT 38
#define TBBE_INVERT_SEL 39
#define TBBE_SELECT_ALL 40
#define TBBE_PACK 41
#define TBBE_UNPACK 42
#define TBBE_OPEN_ACTIVE 43
#define TBBE_OPEN_DESKTOP 44
#define TBBE_OPEN_MYCOMP 45
#define TBBE_OPEN_CONTROL 46
#define TBBE_OPEN_PRINTERS 47
#define TBBE_OPEN_NETWORK 48
#define TBBE_OPEN_RECYCLE 49
#define TBBE_OPEN_FONTS 50
#define TBBE_CHANGE_DRIVE_R 51
#define TBBE_HELP_CONTENTS 52
#define TBBE_HELP_CONTEXT 53
#define TBBE_PERMISSIONS 54
#define TBBE_CONVERT 55
#define TBBE_UNSELECT_ALL 56
#define TBBE_MENU 57 // menu entry
#define TBBE_ALTVIEW 58
#define TBBE_EXIT 59
#define TBBE_OCCUPIEDSPACE 60
#define TBBE_EDITNEW 61
#define TBBE_CHANGEDIR 62
#define TBBE_HOTPATHS 63
#define TBBE_CONTEXTMENU 64
#define TBBE_VIEWWITH 65
#define TBBE_EDITWITH 66
#define TBBE_CALCDIRSIZES 67
#define TBBE_FILEHISTORY 68
#define TBBE_DIRHISTORY 69
#define TBBE_HOTPATHSDROP 70
#define TBBE_USER_MENU 71
#define TBBE_EMAIL 72
#define TBBE_ZOOM_PANEL 73
#define TBBE_SHARES 74
#define TBBE_FULLSCREEN 75
#define TBBE_PREV_SELECTED 76
#define TBBE_NEXT_SELECTED 77
#define TBBE_RESELECT 78
#define TBBE_PASTESHORTCUT 79
#define TBBE_FOCUSSHORTCUT 80
#define TBBE_SAVESELECTION 81
#define TBBE_LOADSELECTION 82
#define TBBE_NEW 83
#define TBBE_SEL_BY_EXT 84
#define TBBE_UNSEL_BY_EXT 85
#define TBBE_SEL_BY_NAME 86
#define TBBE_UNSEL_BY_NAME 87
#define TBBE_OPEN_FOLDER 88
#define TBBE_CONFIGRATION 89
#define TBBE_DIRMENU 90
#define TBBE_OPEN_IN_OTHER_ACT 91
#define TBBE_OPEN_IN_OTHER 92
#define TBBE_AS_OTHER_PANEL 93
#define TBBE_HIDE_SELECTED 94
#define TBBE_HIDE_UNSELECTED 95
#define TBBE_SHOW_ALL 96
#define TBBE_OPEN_MYDOC 97
#define TBBE_SMART_COLUMN_MODE 98

#define TBBE_TERMINATOR 99 // terminator

// A button's image when it is not the strip's: a bundled stock icon appended to the strip
// (MainToolBarStockIcon), or a reserved slot (the drive buttons draw their own).
enum class MainToolBarIcon : unsigned char
{
    Strip = 0, // the strip's image
    FolderOpen,
    Desktop,
    Computer,
    ControlPanel,
    Printers,
    Network,
    RecycleBin,
    Fonts,
    Documents,
    Reserved = 255, // a reserved slot
};

// How a button looks.
struct MainToolBarButtonLook
{
    unsigned short ImageIndex;   // in the image strip (IDX_TB_*); 0xFFFF: none
    MainToolBarIcon Icon;        // Strip: the strip's image; a stock icon (appended); Reserved: a reserved slot
    unsigned short ToolTipResID; // its tooltip (IDS_TBTT_*), which also names it
    bool DropDown;               // a separate drop-down arrow (TLBI_STYLE_SEPARATEDROPDOWN)
    bool WholeDropDown;          // the whole button drops down (TLBI_STYLE_WHOLEDROPDOWN)
    bool Check;                  // a check (radio) button
    const wchar_t* SVGName;      // toolbars\<name>.svg over the strip's image; NULL: none
};

inline const MainToolBarButtonLook MainToolBarButtons[TBBE_TERMINATOR] = {
    //                          ImageIndex        Icon         ToolTipResID            DropDown WD Chk SVGName
        /*TBBE_CONNECT_NET*/ {IDX_TB_CONNECTNET, MainToolBarIcon::Strip, IDS_TBTT_CONNECTNET, false, false, false, L"ConnectNetworkDrive"},
        /*TBBE_DISCONNECT_NET*/ {IDX_TB_DISCONNECTNET, MainToolBarIcon::Strip, IDS_TBTT_DISCONNECTNET, false, false, false, L"Disconnect"},
        /*TBBE_CREATE_DIR*/ {IDX_TB_CREATEDIR, MainToolBarIcon::Strip, IDS_TBTT_CREATEDIR, false, false, false, L"CreateDirectory"},
        /*TBBE_FIND_FILE*/ {IDX_TB_FINDFILE, MainToolBarIcon::Strip, IDS_TBTT_FINDFILE, false, false, false, L"FindFilesAndDirectories"},
        /*TBBE_VIEW_MODE*/ {IDX_TB_VIEW_MODE, MainToolBarIcon::Strip, IDS_TBTT_VIEW_MODE, false, true, false, L"Views"},
        /*TBBE_DETAILED*/ {0xFFFF, MainToolBarIcon::Strip, 0, false, false, false, NULL},
        /*TBBE_SORT_NAME*/ {IDX_TB_SORTBYNAME, MainToolBarIcon::Strip, IDS_TBTT_SORTBYNAME, false, false, true, L"SortByName"},
        /*TBBE_SORT_EXT*/ {IDX_TB_SORTBYEXT, MainToolBarIcon::Strip, IDS_TBTT_SORTBYEXT, false, false, true, L"SortByExtension"},
        /*TBBE_SORT_SIZE*/ {IDX_TB_SORTBYSIZE, MainToolBarIcon::Strip, IDS_TBTT_SORTBYSIZE, false, false, true, L"SortBySize"},
        /*TBBE_SORT_DATE*/ {IDX_TB_SORTBYDATE, MainToolBarIcon::Strip, IDS_TBTT_SORTBYDATE, false, false, true, L"SortByDate"},
        /*TBBE_SORT_ATTR*/ {0xFFFF, MainToolBarIcon::Strip, 0, false, false, false, NULL},
        /*TBBE_PARENT_DIR*/ {IDX_TB_PARENTDIR, MainToolBarIcon::Strip, IDS_TBTT_PARENTDIR, false, false, false, L"ParentDirectory"},
        /*TBBE_ROOT_DIR*/ {IDX_TB_ROOTDIR, MainToolBarIcon::Strip, IDS_TBTT_ROOTDIR, false, false, false, L"RootDirectory"},
        /*TBBE_FILTER*/ {IDX_TB_FILTER, MainToolBarIcon::Strip, IDS_TBTT_FILTER, false, false, false, L"Filter"},
        /*TBBE_BACK*/ {IDX_TB_BACK, MainToolBarIcon::Strip, IDS_TBTT_BACK, true, false, false, L"Back"},
        /*TBBE_FORWARD*/ {IDX_TB_FORWARD, MainToolBarIcon::Strip, IDS_TBTT_FORWARD, true, false, false, L"Forward"},
        /*TBBE_REFRESH*/ {IDX_TB_REFRESH, MainToolBarIcon::Strip, IDS_TBTT_REFRESH, false, false, false, L"Refresh"},
        /*TBBE_SWAP_PANELS*/ {IDX_TB_SWAPPANELS, MainToolBarIcon::Strip, IDS_TBTT_SWAPPANELS, false, false, false, L"SwapPanels"},
        /*TBBE_PROPERTIES*/ {IDX_TB_PROPERTIES, MainToolBarIcon::Strip, IDS_TBTT_PROPERTIES, false, false, false, L"Properties"},
        /*TBBE_USER_MENU_DROP*/ {IDX_TB_USERMENU, MainToolBarIcon::Strip, IDS_TBTT_USERMENU, false, true, false, L"UserMenu"},
        /*TBBE_CMD*/ {IDX_TB_COMMANDSHELL, MainToolBarIcon::Strip, IDS_TBTT_COMMANDSHELL, false, false, false, L"CommandShell"},
        /*TBBE_COPY*/ {IDX_TB_COPY, MainToolBarIcon::Strip, IDS_TBTT_COPY, false, false, false, L"Copy"},
        /*TBBE_MOVE*/ {IDX_TB_MOVE, MainToolBarIcon::Strip, IDS_TBTT_MOVE, false, false, false, L"Move"},
        /*TBBE_DELETE*/ {IDX_TB_DELETE, MainToolBarIcon::Strip, IDS_TBTT_DELETE, false, false, false, L"Delete"},
        /*TBBE_COMPRESS*/ {IDX_TB_COMPRESS, MainToolBarIcon::Strip, IDS_TBTT_COMPRESS, false, false, false, L"NTFSCompress"},
        /*TBBE_UNCOMPRESS*/ {IDX_TB_UNCOMPRESS, MainToolBarIcon::Strip, IDS_TBTT_UNCOMPRESS, false, false, false, L"NTFSUncompress"},
        /*TBBE_QUICK_RENAME*/ {IDX_TB_QUICKRENAME, MainToolBarIcon::Strip, IDS_TBTT_QUICKRENAME, false, false, false, L"QuickRename"},
        /*TBBE_CHANGE_CASE*/ {IDX_TB_CHANGECASE, MainToolBarIcon::Strip, IDS_TBTT_CHANGECASE, false, false, false, L"ChangeCase"},
        /*TBBE_VIEW*/ {IDX_TB_VIEW, MainToolBarIcon::Strip, IDS_TBTT_VIEW, true, false, false, L"View"},
        /*TBBE_EDIT*/ {IDX_TB_EDIT, MainToolBarIcon::Strip, IDS_TBTT_EDIT, true, false, false, L"Edit"},
        /*TBBE_CLIPBOARD_CUT*/ {IDX_TB_CLIPBOARDCUT, MainToolBarIcon::Strip, IDS_TBTT_CLIPBOARDCUT, false, false, false, L"ClipboardCut"},
        /*TBBE_CLIPBOARD_COPY*/ {IDX_TB_CLIPBOARDCOPY, MainToolBarIcon::Strip, IDS_TBTT_CLIPBOARDCOPY, false, false, false, L"ClipboardCopy"},
        /*TBBE_CLIPBOARD_PASTE*/ {IDX_TB_CLIPBOARDPASTE, MainToolBarIcon::Strip, IDS_TBTT_CLIPBOARDPASTE, false, false, false, L"ClipboardPaste"},
        /*TBBE_CHANGE_ATTR*/ {IDX_TB_CHANGEATTR, MainToolBarIcon::Strip, IDS_TBTT_CHANGEATTR, false, false, false, L"ChangeAttributes"},
        /*TBBE_COMPARE_DIR*/ {IDX_TB_COMPAREDIR, MainToolBarIcon::Strip, IDS_TBTT_COMPAREDIR, false, false, false, L"CompareDirectories"},
        /*TBBE_DRIVE_INFO*/ {IDX_TB_DRIVEINFO, MainToolBarIcon::Strip, IDS_TBTT_DRIVEINFO, false, false, false, L"DriveInformation"},
        /*TBBE_CHANGE_DRIVE_L*/ {IDX_TB_CHANGEDRIVEL, MainToolBarIcon::Reserved, IDS_TBTT_CHANGEDRIVE, false, true, false, NULL},
        /*TBBE_SELECT*/ {IDX_TB_SELECT, MainToolBarIcon::Strip, IDS_TBTT_SELECT, false, false, false, L"Select"},
        /*TBBE_UNSELECT*/ {IDX_TB_UNSELECT, MainToolBarIcon::Strip, IDS_TBTT_UNSELECT, false, false, false, L"Unselect"},
        /*TBBE_INVERT_SEL*/ {IDX_TB_INVERTSEL, MainToolBarIcon::Strip, IDS_TBTT_INVERTSEL, false, false, false, L"InvertSelection"},
        /*TBBE_SELECT_ALL*/ {IDX_TB_SELECTALL, MainToolBarIcon::Strip, IDS_TBTT_SELECTALL, false, false, false, L"SelectAll"},
        /*TBBE_PACK*/ {IDX_TB_PACK, MainToolBarIcon::Strip, IDS_TBTT_PACK, false, false, false, L"Pack"},
        /*TBBE_UNPACK*/ {IDX_TB_UNPACK, MainToolBarIcon::Strip, IDS_TBTT_UNPACK, false, false, false, L"Unpack"},
        /*TBBE_OPEN_ACTIVE*/ {IDX_TB_OPENACTIVE, MainToolBarIcon::FolderOpen, IDS_TBTT_OPENACTIVE, false, false, false, NULL},
        /*TBBE_OPEN_DESKTOP*/ {IDX_TB_OPENDESKTOP, MainToolBarIcon::Desktop, IDS_TBTT_OPENDESKTOP, false, false, false, NULL},
        /*TBBE_OPEN_MYCOMP*/ {IDX_TB_OPENMYCOMP, MainToolBarIcon::Computer, IDS_TBTT_OPENMYCOMP, false, false, false, NULL},
        /*TBBE_OPEN_CONTROL*/ {IDX_TB_OPENCONTROL, MainToolBarIcon::ControlPanel, IDS_TBTT_OPENCONTROL, false, false, false, NULL},
        /*TBBE_OPEN_PRINTERS*/ {IDX_TB_OPENPRINTERS, MainToolBarIcon::Printers, IDS_TBTT_OPENPRINTERS, false, false, false, NULL},
        /*TBBE_OPEN_NETWORK*/ {IDX_TB_OPENNETWORK, MainToolBarIcon::Network, IDS_TBTT_OPENNETWORK, false, false, false, NULL},
        /*TBBE_OPEN_RECYCLE*/ {IDX_TB_OPENRECYCLE, MainToolBarIcon::RecycleBin, IDS_TBTT_OPENRECYCLE, false, false, false, NULL},
        /*TBBE_OPEN_FONTS*/ {IDX_TB_OPENFONTS, MainToolBarIcon::Fonts, IDS_TBTT_OPENFONTS, false, false, false, NULL},
        /*TBBE_CHANGE_DRIVE_R*/ {IDX_TB_CHANGEDRIVER, MainToolBarIcon::Reserved, IDS_TBTT_CHANGEDRIVE, false, true, false, NULL},
        /*TBBE_HELP_CONTENTS*/ {IDX_TB_HELP, MainToolBarIcon::Strip, IDS_TBTT_HELP, false, false, false, L"HelpContents"},
        /*TBBE_HELP_CONTEXT*/ {IDX_TB_CONTEXTHELP, MainToolBarIcon::Strip, IDS_TBTT_CONTEXTHELP, false, false, false, L"WhatIsThis"},
        /*TBBE_PERMISSIONS*/ {IDX_TB_PERMISSIONS, MainToolBarIcon::Strip, IDS_TBTT_PERMISSIONS, false, false, false, L"Security"},
        /*TBBE_CONVERT*/ {IDX_TB_CONVERT, MainToolBarIcon::Strip, IDS_TBTT_CONVERT, false, false, false, L"Convert"},
        /*TBBE_UNSELECT_ALL*/ {IDX_TB_UNSELECTALL, MainToolBarIcon::Strip, IDS_TBTT_UNSELECTALL, false, false, false, L"UnselectAll"},
        /*TBBE_MENU*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_MENU, false, false, false, NULL},
        /*TBBE_ALTVIEW*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_ALTVIEW, false, false, false, NULL},
        /*TBBE_EXIT*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_EXIT, false, false, false, NULL},
        /*TBBE_OCCUPIEDSPACE*/ {IDX_TB_OCCUPIEDSPACE, MainToolBarIcon::Strip, IDS_TBTT_OCCUPIEDSPACE, false, false, false, L"CalculateOccupiedSpace"},
        /*TBBE_EDITNEW*/ {IDX_TB_EDITNEW, MainToolBarIcon::Strip, IDS_TBTT_EDITNEW, false, false, false, L"EditNewFile"},
        /*TBBE_CHANGEDIR*/ {IDX_TB_CHANGE_DIR, MainToolBarIcon::Strip, IDS_TBTT_CHANGEDIR, false, false, false, L"ChangeDirectory"},
        /*TBBE_HOTPATHS*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_HOTPATHS, false, false, false, NULL},
        /*TBBE_CONTEXTMENU*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_CONTEXTMENU, false, false, false, NULL},
        /*TBBE_VIEWWITH*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_VIEWWITH, false, false, false, NULL},
        /*TBBE_EDITWITH*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_EDITWITH, false, false, false, NULL},
        /*TBBE_CALCDIRSIZES*/ {IDX_TB_CALCDIRSIZES, MainToolBarIcon::Strip, IDS_TBTT_CALCDIRSIZES, false, false, false, L"CalculateDirectorySizes"},
        /*TBBE_FILEHISTORY*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_FILEHISTORY, false, false, false, NULL},
        /*TBBE_DIRHISTORY*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_DIRHISTORY, false, false, false, NULL},
        /*TBBE_HOTPATHSDROP*/ {IDX_TB_HOTPATHS, MainToolBarIcon::Strip, IDS_TBTT_HOTPATHSDROP, false, true, false, L"GoToHotPath"},
        /*TBBE_USER_MENU*/ {IDX_TB_USERMENU, MainToolBarIcon::Strip, IDS_TBTT_USERMENU, false, false, false, L"UserMenu"},
        /*TBBE_EMAIL*/ {IDX_TB_EMAIL, MainToolBarIcon::Strip, IDS_TBTT_EMAIL, false, false, false, L"Email"},
        /*TBBE_ZOOM_PANEL*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_ZOOMPANEL, false, false, false, L"SharedDirectories"},
        /*TBBE_SHARES*/ {IDX_TB_SHARED_DIRS, MainToolBarIcon::Strip, IDS_TBTT_SHARES, false, false, false, NULL},
        /*TBBE_FULLSCREEN*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_FULLSCREEN, false, false, false, NULL},
        /*TBBE_PREV_SELECTED*/ {IDX_TB_PREV_SELECTED, MainToolBarIcon::Strip, IDS_TBTT_PREV_SEL, false, false, false, L"GoToPreviousSelectedName"},
        /*TBBE_NEXT_SELECTED*/ {IDX_TB_NEXT_SELECTED, MainToolBarIcon::Strip, IDS_TBTT_NEXT_SEL, false, false, false, L"GoToNextSelectedName"},
        /*TBBE_RESELECT*/ {IDX_TB_RESELECT, MainToolBarIcon::Strip, IDS_TBTT_RESELECT, false, false, false, L"RestoreSelection"},
        /*TBBE_PASTESHORTCUT*/ {IDX_TB_PASTESHORTCUT, MainToolBarIcon::Strip, IDS_TBTT_PASTESHORTCUT, false, false, false, L"PasteShortcut"},
        /*TBBE_FOCUSSHORTCUT*/ {IDX_TB_FOCUSSHORTCUT, MainToolBarIcon::Strip, IDS_TBTT_FOCUSSHORTCUT, false, false, false, L"GoToShortcutTarget"},
        /*TBBE_SAVESELECTION*/ {IDX_TB_SAVESELECTION, MainToolBarIcon::Strip, IDS_TBTT_SAVESELECTION, false, false, false, L"SaveSelection"},
        /*TBBE_LOADSELECTION*/ {IDX_TB_LOADSELECTION, MainToolBarIcon::Strip, IDS_TBTT_LOADSELECTION, false, false, false, L"LoadSelection"},
        /*TBBE_NEW*/ {IDX_TB_NEW, MainToolBarIcon::Strip, IDS_TBTT_NEW, false, true, false, L"New"},
        /*TBBE_SEL_BY_EXT*/ {IDX_TB_SEL_BY_EXT, MainToolBarIcon::Strip, IDS_TBTT_SEL_BY_EXT, false, false, false, L"SelectFilesWithSameExtension"},
        /*TBBE_UNSEL_BY_EXT*/ {IDX_TB_UNSEL_BY_EXT, MainToolBarIcon::Strip, IDS_TBTT_UNSEL_BY_EXT, false, false, false, L"UnselectFilesWithSameExtension"},
        /*TBBE_SEL_BY_NAME*/ {IDX_TB_SEL_BY_NAME, MainToolBarIcon::Strip, IDS_TBTT_SEL_BY_NAME, false, false, false, L"SelectFilesWithSameName"},
        /*TBBE_UNSEL_BY_NAME*/ {IDX_TB_UNSEL_BY_NAME, MainToolBarIcon::Strip, IDS_TBTT_UNSEL_BY_NAME, false, false, false, L"UnselectFilesWithSameName"},
        /*TBBE_OPEN_FOLDER*/ {IDX_TB_OPEN_FOLDER, MainToolBarIcon::Strip, IDS_TBTT_OPEN_FOLDER, false, true, false, L"OpenFolder"},
        /*TBBE_CONFIGRATION*/ {IDX_TB_CONFIGURARTION, MainToolBarIcon::Strip, IDS_TBTT_CONFIGURATION, false, false, false, L"Configuration"},
        /*TBBE_DIRMENU*/ {0xFFFF, MainToolBarIcon::Strip, IDS_TBTT_DIRMENU, false, false, false, NULL},
        /*TBBE_OPEN_IN_OTHER_ACT*/ {IDX_TB_OPEN_IN_OTHER_ACT, MainToolBarIcon::Strip, IDS_TBTT_OPENINOTHER_A, false, false, false, L"FocusNameInOtherPanel"},
        /*TBBE_OPEN_IN_OTHER*/ {IDX_TB_OPEN_IN_OTHER, MainToolBarIcon::Strip, IDS_TBTT_OPENINOTHER, false, false, false, L"OpenNameInOtherPanel"},
        /*TBBE_AS_OTHER_PANEL*/ {IDX_TB_AS_OTHER_PANEL, MainToolBarIcon::Strip, IDS_TBTT_ASOTHERPANEL, false, false, false, L"GoToPathFromOtherPanel"},
        /*TBBE_HIDE_SELECTED*/ {IDX_TB_HIDE_SELECTED, MainToolBarIcon::Strip, IDS_TBTT_HIDE_SELECTED, false, false, false, L"HideSelectedNames"},
        /*TBBE_HIDE_UNSELECTED*/ {IDX_TB_HIDE_UNSELECTED, MainToolBarIcon::Strip, IDS_TBTT_HIDE_UNSELECTED, false, false, false, L"HideUnselectedNames"},
        /*TBBE_SHOW_ALL*/ {IDX_TB_SHOW_ALL, MainToolBarIcon::Strip, IDS_TBTT_SHOW_ALL, false, false, false, L"ShowHiddenNames"},
        /*TBBE_OPEN_MYDOC*/ {IDX_TB_OPENMYDOC, MainToolBarIcon::Documents, IDS_TBTT_OPENMYDOC, false, false, false, NULL},
        /*TBBE_SMART_COLUMN_MODE*/ {IDX_TB_SMART_COLUMN_MODE, MainToolBarIcon::Strip, IDS_TBTT_SMARTMODE, false, false, false, L"SmartColumnMode"},
};

// The toolbars' default buttons (CConfiguration: TBBE indices, -1 a separator).
constexpr const wchar_t* MainToolBarDefaultTop =
    L"11,14,15,70,-1,40,56,-1,30,31,32,-1,41,42,18,27,55,33,-1,3,34,35,20,19,-1,43,46,49";
constexpr const wchar_t* MainToolBarDefaultMiddle = L"2,3,17,21,22,23,72,26,24,25,27,55,28,29,30,31,32,33";

// A button's stock icon (CreateToolbarBitmaps): the bundled icon its Icon names.
// False for Strip (the strip's image) and Reserved (a reserved slot).
inline bool MainToolBarStockIcon(MainToolBarIcon icon, StockIcon& stock)
{
    switch (icon)
    {
    case MainToolBarIcon::FolderOpen:
        stock = StockIcon::FolderOpen;
        return true;
    case MainToolBarIcon::Desktop:
        stock = StockIcon::Desktop;
        return true;
    case MainToolBarIcon::Computer:
        stock = StockIcon::Computer;
        return true;
    case MainToolBarIcon::ControlPanel:
        stock = StockIcon::ControlPanel;
        return true;
    case MainToolBarIcon::Printers:
        stock = StockIcon::Printers;
        return true;
    case MainToolBarIcon::Network:
        stock = StockIcon::Network;
        return true;
    case MainToolBarIcon::RecycleBin:
        stock = StockIcon::RecycleBin;
        return true;
    case MainToolBarIcon::Fonts:
        stock = StockIcon::Fonts;
        return true;
    case MainToolBarIcon::Documents:
        stock = StockIcon::Documents;
        return true;
    default:
        return false;
    }
}
