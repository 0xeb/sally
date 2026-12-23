// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/SalLock.h"
#include "common/UserMenuConditions.h"

#define USRMNUARGS_MAXLEN 32772    // buffer size (+1 versus max string length) (=32776 (Vista/Win7 via .bat) - 5 ("C:\\a ") + 1)
#define USRMNUCMDLINE_MAXLEN 32777 // buffer size (+1 versus max string length)

//****************************************************************************
//
// CUserMenuIconBkgndReader
//

struct CUserMenuIconData
{
    std::wstring FileName; // file name from which we read icon at IconIndex (via ExtractIconEx())
    DWORD IconIndex;       // see comment for FileName
    std::wstring UMCommand; // file name from which we read icon (via GetFileOrPathIconAuxW())

    HICON LoadedIcon; // NULL = icon not loaded, otherwise handle of loaded icon

    CUserMenuIconData(const wchar_t* fileName, DWORD iconIndex, const wchar_t* umCommand);
    ~CUserMenuIconData();

    void Clear();
};

class CUserMenuIconDataArr : public TIndirectArray<CUserMenuIconData>
{
protected:
    DWORD IRThreadID; // unique ID of thread for loading these icons

public:
    CUserMenuIconDataArr() : TIndirectArray<CUserMenuIconData>(50, 50) { IRThreadID = 0; }

    void SetIRThreadID(DWORD id) { IRThreadID = id; }
    DWORD GetIRThreadID() { return IRThreadID; }

    HICON GiveIconForUMI(const wchar_t* fileName, DWORD iconIndex, const wchar_t* umCommand);
};

class CUserMenuIconBkgndReader
{
protected:
    BOOL SysColorsChanged; // helper variable to detect system color changes since config dialog opened

    CSalLock CS;       // critical section for object data access
    DWORD IconReaderThreadUID; // generator of unique thread IDs for icon reading
    BOOL CurIRThreadIDIsValid; // TRUE = thread is running and CurIRThreadID is valid
    DWORD CurIRThreadID;       // unique thread ID (see IconReaderThreadUID) reading icons for current user-menu version
    BOOL AlreadyStopped;       // TRUE = no more icon reading, main window closed/closing

    int UserMenuIconsInUse;                            // > 0: user menu icons are in an open menu, cannot update immediately; max 2 (Salamander config + Find: user menu)
    CUserMenuIconDataArr* UserMenuIIU_BkgndReaderData; // stash of new icons when UserMenuIconsInUse > 0
    DWORD UserMenuIIU_ThreadID;                        // stash of thread ID (data freshness) when UserMenuIconsInUse > 0

public:
    CUserMenuIconBkgndReader();
    ~CUserMenuIconBkgndReader();

    // main window is closing = no longer accept any user menu icon data
    void EndProcessing();

    // WARNING: 'bkgndReaderData' is deallocated inside
    void StartBkgndReadingIcons(CUserMenuIconDataArr* bkgndReaderData);

    BOOL IsCurrentIRThreadID(DWORD threadID);

    BOOL IsReadingIcons();

    // WARNING: after calling this function, this object is responsible for freeing 'bkgndReaderData'
    void ReadingFinished(DWORD threadID, CUserMenuIconDataArr* bkgndReaderData);

    // enter/leave section where user menu icons are used and thus cannot be updated
    // during this section (mainly opening the user menu)
    void BeginUserMenuIconsInUse();
    void EndUserMenuIconsInUse();

    // if icons were loaded for an already outdated user menu, returns FALSE, otherwise:
    // if icons are currently in an open menu (see UserMenuIconsInUse), returns FALSE;
    // if icons are not in an open menu, returns TRUE and WARNING: does not leave CS,
    // so access from other threads is blocked (mainly access to user menu from Find thread);
    // to leave CS after icon update, use LeaveCSAfterUMIconsUpdate()
    BOOL EnterCSIfCanUpdateUMIcons(CUserMenuIconDataArr** bkgndReaderData, DWORD threadID);
    void LeaveCSAfterUMIconsUpdate();

    void ResetSysColorsChanged() { SysColorsChanged = FALSE; }
    void SetSysColorsChanged() { SysColorsChanged = TRUE; }
    BOOL HasSysColorsChanged() { return SysColorsChanged; }
};

extern CUserMenuIconBkgndReader UserMenuIconBkgndReader;

//****************************************************************************
//
// CUserMenuItem
//

enum CUserMenuItemType
{
    umitItem,         // regular item
    umitSubmenuBegin, // marks popup start
    umitSubmenuEnd,   // marks popup end
    umitSeparator     // marks popup end
};

struct CUserMenuItem
{
    // Wide, together with the five registry values that persist them:
    // the narrow SetValue turns dataSize -1 into strlen(), which on a wide string
    // measures one character and would have written one-letter user-menu entries.
    std::wstring ItemName,
        UMCommand,
        Arguments,
        InitDir,
        Icon;

    int ThroughShell,
        CloseShell,
        UseWindow,
        ShowInToolbar;

    CUserMenuItemType Type;

    // "Show only when": top-level commands and submenus only. Unticked keeps the masks and
    // always shows the command. Persisted as "Show When Enabled/File/Folder"; absent means off.
    int ShowWhenEnabled = FALSE;
    std::wstring ShowWhenFile;
    std::wstring ShowWhenFolder;
    // The masks above, prepared when first needed; never copied with the item.
    Sally::UserMenuConditions::RuleCache ShowWhenCache;

    HICON UMIcon;

    CUserMenuItem(const wchar_t* name, const wchar_t* umCommand, const wchar_t* arguments, const wchar_t* initDir, const wchar_t* icon,
                  int throughShell, int closeShell, int useWindow, int showInToolbar,
                  CUserMenuItemType type, CUserMenuIconDataArr* bkgndReaderData);

    CUserMenuItem();

    CUserMenuItem(CUserMenuItem& item, CUserMenuIconDataArr* bkgndReaderData);

    ~CUserMenuItem();

    // attempts to obtain icon handle in this order
    // a) Icon variable
    // b) SHGetFileInfo
    // c) take system default
    // background icon loading: if 'bkgndReaderData' is NULL, read immediately, otherwise icons
    // are read in the background - if 'getIconsFromReader' is FALSE, we collect into 'bkgndReaderData'
    // what to read; if TRUE, icons are already loaded and we just take handles of loaded
    // icons from 'bkgndReaderData'
    BOOL GetIconHandle(CUserMenuIconDataArr* bkgndReaderData, BOOL getIconsFromReader);

    // searches ItemName for & and returns HotKey and TRUE when found
    BOOL GetHotKey(wchar_t* key);

    BOOL Set(const wchar_t* name, const wchar_t* umCommand, const wchar_t* arguments, const wchar_t* initDir, const wchar_t* icon);
    void SetType(CUserMenuItemType type);
    BOOL IsGood() { return TRUE; }

    Sally::UserMenuConditions::Rule ShowWhen() const
    {
        Sally::UserMenuConditions::Rule rule;
        rule.Enabled = ShowWhenEnabled != FALSE;
        rule.FileMask = ShowWhenFile;
        rule.FolderMask = ShowWhenFolder;
        return rule;
    }
    void CopyShowWhen(const CUserMenuItem& item)
    {
        ShowWhenEnabled = item.ShowWhenEnabled;
        ShowWhenFile = item.ShowWhenFile;
        ShowWhenFolder = item.ShowWhenFolder;
    }
};

//****************************************************************************
//
// CUserMenuItems
//

class CUserMenuItems : public TIndirectArray<CUserMenuItem>
{
public:
    CUserMenuItems(DWORD base, DWORD delta, CDeleteType dt = dtDelete)
        : TIndirectArray<CUserMenuItem>(base, delta, dt) {}

    // copies list from 'source'
    BOOL LoadUMI(CUserMenuItems& source, BOOL readNewIconsOnBkgnd);

    // finds the last (closing) submenu item addressed by variable 'index'
    // if not found, returns -1
    int GetSubmenuEndIndex(int index);

    // Finds the opening marker for a closing row; -1 means it is orphaned.
    int GetSubmenuBeginIndex(int index);

    // Move an owned item (or complete submenu) one position without relocating its objects.
    int MoveItem(int index, int direction);
};

// The "Show When Enabled/File/Folder" values of one User Menu item key. Saving writes nothing
// for an item without a rule; loading treats absent values as off and empty.
void SaveUserMenuShowWhen(HKEY itemKey, const CUserMenuItem& item);
void LoadUserMenuShowWhen(HKEY itemKey, CUserMenuItem& item);

// The first 'count' entries of 'items' as the "Show only when" rules see them in 'context'.
std::vector<Sally::UserMenuConditions::Entry> UserMenuConditionEntries(CUserMenuItems& items, int count,
                                                                      const Sally::UserMenuConditions::Context& context);
