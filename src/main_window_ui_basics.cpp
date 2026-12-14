// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "foldertree.h"
#include "command_actions_native.h"
#include "common/ApplicationAppearance.h"
#include "common/DialogFont.h"
#include "supporter/Win32SupporterUi.h"
#include "ui/UnicodeHistoryUtils.h" // ShouldUseWidePair
#include "common/IRegistry.h" // wide hot-path persistence

#include "tooltip.h"
#include "stswnd.h"
#include "plugins.h"
#include "fileswnd.h"
#include "filesbox.h"
#include "mainwnd.h"
#include "toolbar_font_policy.h"
#include "editwnd.h"
#include "cfgdlg.h"
#include "dialogs.h"
#include "usermenu.h"
#include "toolbar.h"
#include "shellib.h"
#include "menu.h"
#include "pack.h"
#include "gui.h"
#include "execute.h"
#include "jumplist.h"
#include "common/unicode/helpers.h"
#include "common/unicode/PanelPathPolicy.h"
#include "common/TitlePathPolicy.h"
#include "common/fsutil.h"

#include "versinfo.rh2"

// Git version from CMake build (may not exist for Visual Studio builds)
#if __has_include("git_version.h")
#include "git_version.h"
#endif

#if defined(GIT_VERSION_AVAILABLE) && defined(GIT_VERSION)
const char* SALAMANDER_TEXT_VERSION = "Sally " GIT_VERSION " (" SAL_VER_PLATFORM ")";
#else
const char* SALAMANDER_TEXT_VERSION = "Sally " VERSINFO_VERSION;
#endif

const wchar_t* SALAMANDER_TEXT_VERSIONW()
{
#if defined(GIT_VERSION_AVAILABLE) && defined(GIT_VERSION_W)
    return L"Sally " GIT_VERSION_W L" (" SAL_VER_PLATFORM_W L")";
#else
    return L"Sally " VERSINFO_VERSION_W;
#endif
}

//****************************************************************************
//
// ToolTip's calls redirection
//

void SetCurrentToolTip(HWND hNotifyWindow, DWORD id, int showDelay)
{
    if (MainWindow != NULL && MainWindow->ToolTip != NULL)
        MainWindow->ToolTip->SetCurrentToolTip(hNotifyWindow, id, showDelay);
}

void SuppressToolTipOnCurrentMousePos()
{
    if (MainWindow != NULL && MainWindow->ToolTip != NULL)
        MainWindow->ToolTip->SuppressToolTipOnCurrentMousePos();
}

void ClearCurrentToolTip(HWND owner)
{
    if (MainWindow != NULL && MainWindow->ToolTip != NULL)
        MainWindow->ToolTip->ClearCurrentToolTip(owner);
}

void RefreshToolTip()
{
    if (MainWindow != NULL && MainWindow->ToolTip != NULL)
        PostMessage(MainWindow->ToolTip->HWindow, WM_USER_REFRESHTOOLTIP, 0, 0); // ask the window to load new text and redraw
}

//****************************************************************************
//
// CHotPathItems
//

// Wide value names. The hot path store is wide-primary now, and a
// path pointing at a Unicode directory has to survive a save/load round trip -
// through the ANSI values it came back narrowed, so it either failed to open or
// opened a DIFFERENT directory whose name narrowed the same way.
const wchar_t* SALAMANDER_HOTPATHS_NAME_W = L"Name W";
const wchar_t* SALAMANDER_HOTPATHS_PATH_W = L"Path W";
// Registry VALUE NAMES are form-agnostic -- the wide API addresses the same
// values. These three still hold the LOSSY downgrade mirror (see Save); only the API used to
// read and write them is wide now, which is byte-identical because REG_SZ is UTF-16 in the
// registry either way.
const wchar_t* SALAMANDER_HOTPATHS_NAME = L"Name";
const wchar_t* SALAMANDER_HOTPATHS_PATH = L"Path";
const wchar_t* SALAMANDER_HOTPATHS_VISIBLE = L"Visible";

BOOL CHotPathItems::SwapItems(int index1, int index2)
{
    // CHotPathItem uses std::string members, temp copy is fine with default copy/move
    CHotPathItem item = Items[index1];
    Items[index1] = Items[index2];
    Items[index2] = item;
    return TRUE;
}

void CHotPathItems::FillHotPathsMenu(CMenuPopup* menu, int minCommand, BOOL emptyItems, BOOL emptyEcho,
                                     BOOL customize, BOOL topSeparator, BOOL forAssign)
{
    CALL_STACK_MESSAGE1("CHotPathItems::FillMenu()");
    BOOL menuIsEmpty = TRUE;
    int firstIndex = menu->GetItemCount();
    MENU_ITEM_INFO mii;
    mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_STRING | MENU_MASK_ICON;
    mii.Type = MENU_TYPE_STRING;
    mii.State = 0;
    int i;
    for (i = 0; i < HOT_PATHS_COUNT; i++)
    {
        BOOL assigned = GetPathLen(i) > 0 && GetNameLen(i) > 0;
        if (i >= 10)
        {
            if (emptyItems)
                emptyItems = FALSE; // starting with the tenth hot path we display the trimmed array
        }
        if (emptyItems || assigned)
        {
            menuIsEmpty = FALSE;
            std::wstring sanitized;
            const std::wstring& name = GetNameW(i);
            sanitized.reserve(name.size() + 4);
            for (wchar_t ch : name)
            {
                if (ch == L'&')
                    sanitized.push_back(L'&');
                sanitized.push_back(ch);
            }

            std::wstring label;
            if (i < 10)
            {
                int key = (i == 9 ? 0 : i + 1);
                label = emptyItems
                            ? FormatStrW(L"%s\t%s+%s+%d", sanitized.c_str(), LoadStrW(IDS_CTRL), LoadStrW(IDS_SHIFT), key)
                            : FormatStrW(L"%s\t%s+%d", sanitized.c_str(), LoadStrW(IDS_CTRL), key);
            }
            else
                label = sanitized;
            mii.ID = minCommand + i;
            mii.String = label.data();
            mii.HIcon = assigned ? HFavoritIcon : NULL;
            menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
        }
    }
    int unassignedIndex = GetUnassignedHotPathIndex();
    if (forAssign && unassignedIndex != -1)
    {
        mii.ID = minCommand + unassignedIndex;
        mii.String = LoadStrW(IDS_NEWHOTPATH);
        mii.HIcon = NULL;
        menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
    }

    if (!menuIsEmpty && topSeparator)
    {
        mii.Mask = MENU_MASK_TYPE;
        mii.Type = MENU_TYPE_SEPARATOR;
        menu->InsertItem(firstIndex, TRUE, &mii);
    }

    if (emptyEcho && !emptyItems && menuIsEmpty)
    {
        mii.Mask = MENU_MASK_TYPE | MENU_MASK_STATE | MENU_MASK_STRING;
        mii.Type = MENU_TYPE_STRING;
        mii.State = MENU_STATE_GRAYED;
        mii.String = LoadStrW(IDS_EMPTYHOTPATHS);
        menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
    }

    if (customize)
    {
        // add a separator and the configuration option
        mii.Mask = MENU_MASK_TYPE;
        mii.Type = MENU_TYPE_SEPARATOR;
        mii.HIcon = NULL;
        menu->InsertItem(0xFFFFFFFF, TRUE, &mii);

        mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_STRING;
        mii.Type = MENU_TYPE_STRING;
        mii.State = 0;
        mii.ID = CM_CUSTOMIZE_HOTPATHS;
        mii.String = LoadStrW(IDS_CUSTOMIZE_HOTPATHS);
        mii.HIcon = NULL;
        menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
    }
}

int CHotPathItems::GetUnassignedHotPathIndex()
{
    for (int i = 10; i < HOT_PATHS_COUNT; i++)
    {
        BOOL assigned = GetPathLen(i) > 0 && GetNameLen(i) > 0;
        if (!assigned)
            return i;
    }
    return -1;
}

BOOL CHotPathItems::CleanName(std::wstring& name)
{
    const size_t first = name.find_first_not_of(L' ');
    if (first == std::wstring::npos)
    {
        name.clear();
        return FALSE;
    }
    const size_t last = name.find_last_not_of(L' ');
    name = name.substr(first, last - first + 1);
    return TRUE;
}

BOOL CHotPathItems::Save(HKEY hKey)
{
    int i;
    for (i = 0; i < HOT_PATHS_COUNT; i++)
    {
        const std::wstring keyName = std::to_wstring(i + 1);
        HKEY actKey;
        if (CreateKeyW(hKey, keyName.c_str(), actKey))
        {
            const std::wstring& nameW = GetNameW(i);
            const std::wstring& pathW = GetPathW(i);
            DWORD visible = Items[i].Visible;

            // emptiness is decided on the WIDE truth. It used to be decided
            // on the lossy WideToAnsi() copies, so an entry whose name and path both vanish
            // under the active code page would have had its registry key DELETED.
            if (nameW.empty() && pathW.empty() && visible == TRUE)
            {
                // optimization: don't clutter the registry unless needed
                // not ready for configuration merging, but neither is the rest of our configuration
                ClearKey(actKey);
                CloseKey(actKey);
                DeleteKeyW(hKey, keyName.c_str());
            }
            else
            {
                // Wide-single-write: the *_W values carry the truth.
                if (gRegistry != NULL)
                {
                    SetValueW(actKey, SALAMANDER_HOTPATHS_NAME_W, REG_SZ, nameW.c_str(), -1);
                    SetValueW(actKey, SALAMANDER_HOTPATHS_PATH_W, REG_SZ, pathW.c_str(), -1);
                }
                // Legacy values are import-only. Remove stale mirrors after the wide write so
                // an older build cannot silently act on a different best-fit path.
                DeleteValueW(actKey, SALAMANDER_HOTPATHS_NAME);
                DeleteValueW(actKey, SALAMANDER_HOTPATHS_PATH);
                SetValueW(actKey, SALAMANDER_HOTPATHS_VISIBLE, REG_DWORD, &visible, sizeof(DWORD));
                CloseKey(actKey);
            }
        }
    }
    return TRUE;
}

BOOL CHotPathItems::Load(HKEY hKey)
{
    int i;
    for (i = 0; i <= HOT_PATHS_COUNT; i++)
    {
        const std::wstring keyName = std::to_wstring(i);
        HKEY actKey;
        if (OpenKeyW(hKey, keyName.c_str(), actKey))
        {
            // when there were only 10 hot paths, the tenth entry was stored under key '0', so we attempt to load it here
            int index = (i == 0) ? 9 : i - 1;
            std::wstring name;
            std::wstring path;
            DWORD visible;
            visible = TRUE;
            if (gRegistry != NULL)
            {
                gRegistry->GetString(actKey, SALAMANDER_HOTPATHS_NAME, name);
                gRegistry->GetString(actKey, SALAMANDER_HOTPATHS_PATH, path);
            }
            CleanName(name);
            if (!path.empty() && Configuration.ConfigVersion < 47)
                EscapeHotPathDollars(path);
            GetValueW(actKey, SALAMANDER_HOTPATHS_VISIBLE, REG_DWORD, &visible, sizeof(DWORD));

            // DUAL-READ, same contract as the ten histories: the wide
            // values are authoritative, and the ANSI ones above are used only to
            // seed an entry the wide read did not supply. That is what lets an
            // existing profile keep working while a Unicode hot path, once saved,
            // comes back intact.
            std::wstring nameW, pathW;
            BOOL haveWide = FALSE;
            if (gRegistry != NULL)
            {
                const BOOL gotName = gRegistry->GetString(actKey, SALAMANDER_HOTPATHS_NAME_W, nameW).success;
                const BOOL gotPath = gRegistry->GetString(actKey, SALAMANDER_HOTPATHS_PATH_W, pathW).success;
                // the precedence rule lives in a tested helper - this
                // decision can silently corrupt a user's saved hot paths.
                haveWide = ShouldUseWidePair(gotName, gotPath);
            }
            if (haveWide)
            {
                SetW(index, nameW.c_str(), pathW.c_str(), visible);
            }
            else
            {
                // Legacy profile: seed from the downgrade-mirror values. A name that was
                // already lossy stays exactly as stored - it is not "healed" into something
                // it never was. These buffers were widened by an earlier
                // tranche, so reading them through the narrow API and then AnsiToWide-ing
                // them in Set() was narrowing text that was no longer narrow.
                SetW(index, name.c_str(), path.c_str(), visible);
            }
            CloseKey(actKey);
        }
    }
    return TRUE;
}

BOOL CHotPathItems::Load1_52(HKEY hKey)
{
    // convert configuration from version 1.52 to 1.6
    int i;
    for (i = 0; i < HOT_PATHS_COUNT; i++)
    {
        std::wstring name;
        std::wstring path;
        DWORD visible;
        visible = FALSE; // do not display converted paths because they are long

        const std::wstring keyName = std::to_wstring(i);
        if (gRegistry != NULL && gRegistry->GetString(hKey, keyName.c_str(), path).success)
        {
            EscapeHotPathDollars(path);
            name = path;
        }

        SetW(i == 0 ? 9 : i - 1, name.c_str(), path.c_str(), visible);
    }
    return TRUE;
}

//
// ****************************************************************************
// CMainWindow
//

CMainWindow::CMainWindow() : ChangeNotifArray(3, 5)
{
    HANDLES(InitializeCriticalSection(&DispachChangeNotifCS));
    LastDispachChangeNotifTime = 0;
    NeedToResentDispachChangeNotif = FALSE;
    DoNotLoadAnyPlugins = FALSE;

    ActivateSuspMode = 0;
    FirstActivateApp = TRUE;
    UserMenuItems = new CUserMenuItems(10, 5);
    ViewerMasks = new CViewerMasks(10, 5);
    HANDLES(InitializeCriticalSection(&ViewerMasksCS));
    AltViewerMasks = new CViewerMasks(10, 5);
    EditorMasks = new CEditorMasks(10, 5);
    HighlightMasks = new CHighlightMasks(10, 5);
    DetachedFSList = new CDetachedFSList;
    DirHistory = new CPathHistory(TRUE);
    CanAddToDirHistory = FALSE;
    FileHistory = new CFileHistory;
    LeftPanel = RightPanel = NULL;
    SetActivePanel(NULL);
    EditWindow = NULL;
    EditMode = FALSE;
    HelpMode = HELP_INACTIVE;
    EditPermanentVisible = FALSE;
    TopToolBar = NULL;
    PluginsBar = NULL;
    MiddleToolBar = NULL;
    UMToolBar = NULL;
    HPToolBar = NULL;
    DriveBar = NULL;
    DriveBar2 = NULL;
    BottomToolBar = NULL;
    //AnimateBar = NULL;
    //  TipOfTheDayDialog = NULL;
    HTopRebar = NULL;
    MenuBar = NULL;
    WindowWidth = WindowHeight = EditHeight = 0;
    SplitPosition = 0.5; // split is in the middle
    BeforeZoomSplitPosition = 0.5;
    DragMode = FALSE;
    ContextMenuNew = new CMenuNew;
    ContextMenuChngDrv = NULL;
    TaskbarRestartMsg = 0;
    CanClose = FALSE;
    CanCloseButInEndSuspendMode = FALSE;
    SaveCfgInEndSession = FALSE;
    WaitInEndSession = FALSE;
    DisableIdleProcessing = FALSE;
    SelectionMask = L"*.*";
    Created = FALSE;
    //  DrivesControlHWnd = NULL;
    HDisabledKeyboard = NULL;
    CmdShow = SW_SHOWNORMAL;
    IdleStatesChanged = TRUE;
    PluginsStatesChanged = FALSE;
    CaptionIsActive = FALSE;
    SHChangeNotifyRegisterID = 0;
    IgnoreWM_SETTINGCHANGE = FALSE;
    LockedUI = FALSE;
    LockedUIToolWnd = NULL;

    ToolTip = new CToolTip(ooStatic);

    // viewers
    CViewerMasksItem* item;

    item = new CViewerMasksItem();
    if (ViewerMasks != NULL && item != NULL)
    {
        ViewerMasks->Add(item); // no critical section needed, we're in the constructor
        item->Set(L"*.htm;*.html;*.xml;*.mht", L"", L"", L"");
        item->ViewerType = -4; // IE viewer (4th plugin in the default configuration)
    }

    item = new CViewerMasksItem();
    if (ViewerMasks != NULL && item != NULL)
    {
        ViewerMasks->Add(item); // no critical section needed, we're in the constructor
        item->Set(L"*.rpm", L"", L"", L"");
        item->ViewerType = -2; // TAR (2nd plugin in the default configuration)
    }

    item = new CViewerMasksItem();
    if (ViewerMasks != NULL && item != NULL)
    {
        ViewerMasks->Add(item); // no critical section needed, we're in the constructor
        item->Set(L"*.*", L"", L"", L"");
        item->ViewerType = VIEWER_INTERNAL; // internal viewer
    }

    item = new CViewerMasksItem();
    if (AltViewerMasks != NULL && item != NULL)
    {
        AltViewerMasks->Add(item);
        item->Set(L"*.*", L"", L"", L"");
        item->ViewerType = VIEWER_INTERNAL; // internal viewer
    }

    CEditorMasksItem* eItem;
    eItem = new CEditorMasksItem();
    if (EditorMasks != NULL && eItem != NULL)
    {
        EditorMasks->Add(eItem);
        eItem->Set(L"*.*", L"notepad.exe", L"\"$(Name)\"", L"$(FullPath)");
    }

    if (HighlightMasks != NULL)
    {
        CHighlightMasksItem* hItem = new CHighlightMasksItem();
        if (hItem != NULL)
        {
            HighlightMasks->Add(hItem);
            hItem->Set(L"*.*");
            int errPos;
            hItem->Masks->PrepareMasks(errPos);
            hItem->NormalFg = RGBF(0, 0, 255, 0);
            hItem->FocusedFg = RGBF(0, 0, 255, 0);
            hItem->ValidAttr = FILE_ATTRIBUTE_COMPRESSED;
            hItem->Attr = FILE_ATTRIBUTE_COMPRESSED;
        }

        hItem = new CHighlightMasksItem();
        if (hItem != NULL)
        {
            HighlightMasks->Add(hItem);
            hItem->Set(L"*.*");
            int errPos;
            hItem->Masks->PrepareMasks(errPos);
            hItem->NormalFg = RGBF(19, 143, 13, 0); // color taken from Windows XP
            hItem->FocusedFg = RGBF(19, 143, 13, 0);
            hItem->ValidAttr = FILE_ATTRIBUTE_ENCRYPTED;
            hItem->Attr = FILE_ATTRIBUTE_ENCRYPTED;
        }
    }
}

BOOL CMainWindow::IsGood()
{
    return LeftPanel != NULL && LeftPanel->IsGood() &&
           RightPanel != NULL && RightPanel->IsGood() &&
           EditWindow != NULL && EditWindow->IsGood() &&
           UserMenuItems != NULL && ViewerMasks != NULL &&
           AltViewerMasks != NULL && EditorMasks != NULL &&
           HighlightMasks != NULL && ContextMenuNew != NULL &&
           ToolTip != NULL && DetachedFSList != NULL &&
           FileHistory != NULL && DirHistory != NULL;
}

CMainWindow::~CMainWindow()
{
    FolderTrees.reset();
    NamedActions.reset();
    HANDLES(DeleteCriticalSection(&DispachChangeNotifCS));
    if (FileHistory != NULL)
        delete FileHistory;
    if (DetachedFSList != NULL)
        delete DetachedFSList;
    if (DirHistory != NULL)
        delete DirHistory;
    if (UserMenuItems != NULL)
        delete UserMenuItems;
    if (ViewerMasks != NULL)
        delete ViewerMasks;
    HANDLES(DeleteCriticalSection(&ViewerMasksCS));
    if (AltViewerMasks != NULL)
        delete AltViewerMasks;
    if (EditorMasks != NULL)
        delete EditorMasks;
    if (HighlightMasks != NULL)
        delete HighlightMasks;
    if (ContextMenuNew != NULL)
        delete ContextMenuNew;
    if (ToolTip != NULL)
        delete ToolTip;
    MainWindow = NULL;
}

void CMainWindow::OnPluginsStateChanged()
{
    PluginsStatesChanged = TRUE;
    if (NamedActions)
        NamedActions->PluginMenusChanged();
}

void CMainWindow::ClearHistory()
{
    if (FileHistory != NULL)
        FileHistory->ClearHistory();

    if (DirHistory != NULL)
        DirHistory->ClearHistory();
    // hide the little arrows in the DirLine
    if (LeftPanel != NULL)
        LeftPanel->DirectoryLine->SetHistory(FALSE);
    if (RightPanel != NULL)
        RightPanel->DirectoryLine->SetHistory(FALSE);
}

void CMainWindow::UpdateDefaultDir(BOOL activePrefered)
{
    CFilesWindow *active, *nonactive;
    if (activePrefered)
    {
        nonactive = GetActivePanel();
        active = GetNonActivePanel();
    }
    else
    {
        active = GetActivePanel();
        nonactive = GetNonActivePanel();
    }
    const wchar_t* pathActive = active->GetPathW();
    if (!active->Is(ptPluginFS) && pathActive[0] != L'\\')
    {
        // LowerCase is a 256-entry narrow table; indexing it with a wide character
        // read out of bounds, and an out-of-range result then indexed DefaultDir.
        wchar_t drive = (wchar_t)towlower(pathActive[0]);
        if (drive >= L'a' && drive <= L'z')
            DefaultDir[drive - L'a'] = pathActive;
    }
    const wchar_t* pathPasive = nonactive->GetPathW();
    if (!nonactive->Is(ptPluginFS) && pathPasive[0] != L'\\')
    {
        // LowerCase is a 256-entry narrow table; indexing it with a wide character
        // read out of bounds, and an out-of-range result then indexed DefaultDir.
        wchar_t drive = (wchar_t)towlower(pathPasive[0]);
        if (drive >= L'a' && drive <= L'z')
            DefaultDir[drive - L'a'] = pathPasive;
    }
}

BOOL CMainWindow::ToggleTopToolBar(BOOL storePos)
{
    CALL_STACK_MESSAGE2("CMainWindow::ToggleTopToolBar(%d)", storePos);
    if (TopToolBar == NULL)
        return FALSE;

    LockWindowUpdate(HWindow);

    if (TopToolBar->HWindow != NULL)
    {
        TopToolBar->Save(Configuration.TopToolBar);
        int index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_TOPTOOLBAR, 0);
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        //    InvalidateRect(HTopRebar, NULL, TRUE);
        //    UpdateWindow(HTopRebar);
        DestroyWindow(TopToolBar->HWindow);
        Configuration.TopToolBarVisible = FALSE;
        if (storePos)
            StoreBandsPos();
    }
    else
    {
        if (!TopToolBar->CreateWnd(HTopRebar))
            return FALSE;
        TopToolBar->Load(Configuration.TopToolBar.c_str());
        IdleForceRefresh = TRUE;  // force an update
        IdleRefreshStates = TRUE; // on next Idle, enforce a check on status variables
        InsertTopToolbarBand();
        ShowWindow(TopToolBar->HWindow, SW_SHOW);
        Configuration.TopToolBarVisible = TRUE;
        if (storePos)
            StoreBandsPos();
    }

    LockWindowUpdate(NULL);

    return TRUE;
}

BOOL CMainWindow::TogglePluginsBar(BOOL storePos)
{
    CALL_STACK_MESSAGE2("CMainWindow::TogglePluginsBar(%d)", storePos);
    if (PluginsBar == NULL)
        return FALSE;

    LockWindowUpdate(HWindow);

    if (PluginsBar->HWindow != NULL)
    {
        int index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_PLUGINSBAR, 0);
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        DestroyWindow(PluginsBar->HWindow);
        Configuration.PluginsBarVisible = FALSE;
        if (storePos)
            StoreBandsPos();
    }
    else
    {
        if (!PluginsBar->CreateWnd(HTopRebar))
            return FALSE;
        //    IdleForceRefresh = TRUE;   // force an update
        //    IdleRefreshStates = TRUE;  // on next Idle, enforce a check on status variables
        PluginsBar->CreatePluginButtons();
        InsertPluginsBarBand();
        ShowWindow(PluginsBar->HWindow, SW_SHOW);
        Configuration.PluginsBarVisible = TRUE;
        if (storePos)
            StoreBandsPos();
    }

    LockWindowUpdate(NULL);

    return TRUE;
}

BOOL CMainWindow::ToggleMiddleToolBar()
{
    CALL_STACK_MESSAGE1("CMainWindow::ToggleMiddleToolBar()");
    if (MiddleToolBar == NULL)
        return FALSE;

    LockWindowUpdate(HWindow);

    if (MiddleToolBar->HWindow != NULL)
    {
        MiddleToolBar->Save(Configuration.MiddleToolBar);
        DestroyWindow(MiddleToolBar->HWindow);
        Configuration.MiddleToolBarVisible = FALSE;
    }
    else
    {
        if (!MiddleToolBar->CreateWnd(HWindow))
            return FALSE;
        MiddleToolBar->Load(Configuration.MiddleToolBar.c_str());
        IdleForceRefresh = TRUE;  // force an update
        IdleRefreshStates = TRUE; // on next Idle, enforce a check on status variables
        ShowWindow(MiddleToolBar->HWindow, SW_SHOW);
        Configuration.MiddleToolBarVisible = TRUE;
    }

    LockWindowUpdate(NULL);

    return TRUE;
}

BOOL CMainWindow::ToggleUserMenuToolBar(BOOL storePos)
{
    CALL_STACK_MESSAGE2("CMainWindow::ToggleUserMenuToolBar(%d)", storePos);
    if (UMToolBar == NULL)
        return FALSE;

    LockWindowUpdate(HWindow);

    if (UMToolBar->HWindow != NULL)
    {
        int index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_UMTOOLBAR, 0);
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        //    InvalidateRect(HTopRebar, NULL, TRUE);
        //    UpdateWindow(HTopRebar);
        DestroyWindow(UMToolBar->HWindow);
        Configuration.UserMenuToolBarVisible = FALSE;
        if (storePos)
            StoreBandsPos();
    }
    else
    {
        if (!UMToolBar->CreateWnd(HTopRebar))
            return FALSE;
        UMToolBar->CreateButtons();
        UMToolBar->SetFont();
        InsertUMToolbarBand();
        ShowWindow(UMToolBar->HWindow, SW_SHOW);
        Configuration.UserMenuToolBarVisible = TRUE;
        if (storePos)
            StoreBandsPos();
    }

    LockWindowUpdate(NULL);

    return TRUE;
}

BOOL CMainWindow::ToggleHotPathsBar(BOOL storePos)
{
    CALL_STACK_MESSAGE2("CMainWindow::ToggleHotPathsBar(%d)", storePos);
    if (HPToolBar == NULL)
        return FALSE;

    LockWindowUpdate(HWindow);

    if (HPToolBar->HWindow != NULL)
    {
        int index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_HPTOOLBAR, 0);
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        DestroyWindow(HPToolBar->HWindow);
        Configuration.HotPathsBarVisible = FALSE;
        if (storePos)
            StoreBandsPos();
    }
    else
    {
        if (!HPToolBar->CreateWnd(HTopRebar))
            return FALSE;
        HPToolBar->CreateButtons();
        HPToolBar->SetFont();
        InsertHPToolbarBand();
        ShowWindow(HPToolBar->HWindow, SW_SHOW);
        Configuration.HotPathsBarVisible = TRUE;
        if (storePos)
            StoreBandsPos();
    }

    LockWindowUpdate(NULL);

    return TRUE;
}

BOOL CMainWindow::ToggleDriveBar(BOOL twoDriveBars, BOOL storePos)
{
    CALL_STACK_MESSAGE3("CMainWindow::ToggleDriveBar(%d, %d)", twoDriveBars, storePos);
    if (DriveBar == NULL || DriveBar2 == NULL)
        return FALSE;

    LockWindowUpdate(HWindow);

    BOOL forceShow = TRUE;
    BOOL twoBarsVisible = (DriveBar2->HWindow != NULL);

    if (DriveBar->HWindow != NULL)
    {
        forceShow = FALSE;
        int index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_DRIVEBAR, 0);
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        DestroyWindow(DriveBar->HWindow);
        Configuration.DriveBarVisible = FALSE;
    }
    if (DriveBar2->HWindow != NULL)
    {
        forceShow = FALSE;
        int index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_DRIVEBAR2, 0);
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        DestroyWindow(DriveBar2->HWindow);
        Configuration.DriveBar2Visible = FALSE;
    }

    if (forceShow || twoBarsVisible != twoDriveBars)
    {
        if (!DriveBar->CreateWnd(HTopRebar))
            return FALSE;
        if (twoDriveBars && !DriveBar2->CreateWnd(HTopRebar))
            return FALSE;

        DriveBar->CreateDriveButtons(NULL);
        DriveBar->SetFont();

        if (twoDriveBars)
        {
            DriveBar2->CreateDriveButtons(DriveBar);
            DriveBar2->SetFont();
        }

        InsertDriveBarBand(twoDriveBars);

        ShowWindow(DriveBar->HWindow, SW_SHOW);
        Configuration.DriveBarVisible = TRUE;

        if (twoDriveBars)
        {
            ShowWindow(DriveBar2->HWindow, SW_SHOW);
            Configuration.DriveBar2Visible = TRUE;
        }
        else
            Configuration.DriveBar2Visible = FALSE;
        if (storePos)
            StoreBandsPos();
    }

    LockWindowUpdate(NULL);
    //  InvalidateRect(HTopRebar, NULL, TRUE);
    //  UpdateWindow(HTopRebar);
    return TRUE;
}

BOOL CMainWindow::ToggleBottomToolBar()
{
    CALL_STACK_MESSAGE1("CMainWindow::ToggleBottomToolBar()");
    if (BottomToolBar == NULL)
        return FALSE;
    if (BottomToolBar->HWindow != NULL)
    {
        DestroyWindow(BottomToolBar->HWindow);
        BottomToolBar->SetState(btbsCount); // on the next display, load some valid state
        Configuration.BottomToolBarVisible = FALSE;
        return TRUE;
    }
    else
    {
        if (!CBottomToolBar::InitDataFromResources())
            return FALSE;
        if (!BottomToolBar->CreateWnd(HWindow))
            return FALSE;
        BottomToolBar->SetFont();
        UpdateBottomToolBar();
        ShowWindow(BottomToolBar->HWindow, SW_SHOW);
        Configuration.BottomToolBarVisible = TRUE;
        return TRUE;
    }
}

void CMainWindow::ToggleToolBarGrips()
{
    CALL_STACK_MESSAGE1("CMainWindow::ToggleToolBarGrips()");

    Configuration.GripsVisible = !Configuration.GripsVisible;

    LockWindowUpdate(HWindow);

    // menu
    int index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_MENU, 0);
    SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
    InsertMenuBand();

    // top toolbar
    index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_TOPTOOLBAR, 0);
    if (index != -1)
    {
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        InsertTopToolbarBand();
    }

    // plugin bar
    index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_PLUGINSBAR, 0);
    if (index != -1)
    {
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        InsertPluginsBarBand();
    }

    // user menu bar
    index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_UMTOOLBAR, 0);
    if (index != -1)
    {
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        InsertUMToolbarBand();
    }

    // hot path bar
    index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_HPTOOLBAR, 0);
    if (index != -1)
    {
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        InsertHPToolbarBand();
    }

    // drive bar
    // only if there is one bar; otherwise there are no grips
    if (DriveBar->HWindow != NULL && DriveBar2->HWindow == NULL)
    {
        index = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_DRIVEBAR, 0);
        SendMessage(HTopRebar, RB_DELETEBAND, index, 0);
        InsertDriveBarBand(FALSE);
    }

    LockWindowUpdate(NULL);
}

void CMainWindow::StoreBandsPos()
{
    CALL_STACK_MESSAGE1("CMainWindow::StoreBandsPos()");
    // save the layout in the rebar
    REBARBANDINFO rbbi;

    rbbi.cbSize = sizeof(rbbi);
    rbbi.fMask = RBBIM_STYLE | RBBIM_SIZE;
    Configuration.MenuIndex = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_MENU, 0);
    SendMessage(HTopRebar, RB_GETBANDINFO,
                Configuration.MenuIndex, (LPARAM)&rbbi);
    Configuration.MenuBreak = (rbbi.fStyle & RBBS_BREAK) != 0;
    Configuration.MenuWidth = rbbi.cx;

    if (TopToolBar->HWindow != NULL)
    {
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask = RBBIM_STYLE | RBBIM_SIZE;
        Configuration.TopToolbarIndex = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_TOPTOOLBAR, 0);
        SendMessage(HTopRebar, RB_GETBANDINFO,
                    Configuration.TopToolbarIndex, (LPARAM)&rbbi);
        Configuration.TopToolbarBreak = (rbbi.fStyle & RBBS_BREAK) != 0;
        Configuration.TopToolbarWidth = rbbi.cx;
    }
    if (PluginsBar->HWindow != NULL)
    {
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask = RBBIM_STYLE | RBBIM_SIZE;
        Configuration.PluginsBarIndex = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_PLUGINSBAR, 0);
        SendMessage(HTopRebar, RB_GETBANDINFO,
                    Configuration.PluginsBarIndex, (LPARAM)&rbbi);
        Configuration.PluginsBarBreak = (rbbi.fStyle & RBBS_BREAK) != 0;
        Configuration.PluginsBarWidth = rbbi.cx;
    }
    if (UMToolBar->HWindow != NULL)
    {
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask = RBBIM_STYLE | RBBIM_SIZE;
        Configuration.UserMenuToolbarIndex = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_UMTOOLBAR, 0);
        SendMessage(HTopRebar, RB_GETBANDINFO,
                    Configuration.UserMenuToolbarIndex, (LPARAM)&rbbi);
        Configuration.UserMenuToolbarBreak = (rbbi.fStyle & RBBS_BREAK) != 0;
        Configuration.UserMenuToolbarWidth = rbbi.cx;
    }
    if (HPToolBar->HWindow != NULL)
    {
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask = RBBIM_STYLE | RBBIM_SIZE;
        Configuration.HotPathsBarIndex = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_HPTOOLBAR, 0);
        SendMessage(HTopRebar, RB_GETBANDINFO,
                    Configuration.HotPathsBarIndex, (LPARAM)&rbbi);
        Configuration.HotPathsBarBreak = (rbbi.fStyle & RBBS_BREAK) != 0;
        Configuration.HotPathsBarWidth = rbbi.cx;
    }
    if (DriveBar->HWindow != NULL && DriveBar2->HWindow == NULL)
    {
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask = RBBIM_STYLE | RBBIM_SIZE;
        Configuration.DriveBarIndex = (int)SendMessage(HTopRebar, RB_IDTOINDEX, BANDID_DRIVEBAR, 0);
        SendMessage(HTopRebar, RB_GETBANDINFO,
                    Configuration.DriveBarIndex, (LPARAM)&rbbi);
        Configuration.DriveBarBreak = (rbbi.fStyle & RBBS_BREAK) != 0;
        Configuration.DriveBarWidth = rbbi.cx;
    }
}

BOOL CMainWindow::InsertMenuBand()
{
    CALL_STACK_MESSAGE1("CMainWindow::InsertMenuBand()");

    REBARBANDINFO rbbi;
    ZeroMemory(&rbbi, sizeof(rbbi));

    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_SIZE | RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE |
                 RBBIM_ID;
    rbbi.cxMinChild = 10;
    rbbi.cyMinChild = MenuBar->GetNeededHeight();
    rbbi.cx = Configuration.MenuWidth;
    if (Configuration.MenuBreak)
        rbbi.fStyle |= RBBS_BREAK;
    if (Configuration.GripsVisible)
        rbbi.fStyle |= RBBS_GRIPPERALWAYS;
    else
    {
        rbbi.fStyle |= RBBS_NOGRIPPER;
        // so we are not close to the edge
        rbbi.fMask |= RBBIM_HEADERSIZE;
        rbbi.cxHeader = 2;
    }
    rbbi.hwndChild = MenuBar->HWindow;
    rbbi.wID = BANDID_MENU;

    int count = (int)SendMessage(HTopRebar, RB_GETBANDCOUNT, 0, 0);
    if (count >= 2 && DriveBar2 != NULL && DriveBar2->HWindow != NULL)
        count -= 2;
    if (Configuration.MenuIndex > count)
        Configuration.MenuIndex = count;

    SendMessage(HTopRebar, RB_INSERTBAND,
                (WPARAM)Configuration.MenuIndex, (LPARAM)&rbbi);

    return TRUE;
}

BOOL CMainWindow::CreateAndInsertWorkerBand()
{
    /*
  CALL_STACK_MESSAGE1("CMainWindow::CreateAndInsertWorkerBand()");

  REBARBANDINFO  rbbi;
  ZeroMemory(&rbbi, sizeof(rbbi));

  rbbi.cbSize       = sizeof(REBARBANDINFO);
  rbbi.fMask        = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_ID;
  SIZE sz;
  AnimateBar->GetFrameSize(&sz);
  rbbi.cxMinChild   = sz.cx + 10;
  rbbi.cyMinChild   = sz.cy;
  rbbi.fStyle = RBBS_FIXEDSIZE | RBBS_NOGRIPPER | RBBS_VARIABLEHEIGHT;

  AnimateBar->Create(CWINDOW_CLASSNAME2, "",
                     WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                     0, 0, 0, 0,
                     HTopRebar,
                     NULL,
                     HInstance,
                     AnimateBar);

  rbbi.hwndChild    = AnimateBar->HWindow;
  rbbi.wID          = BANDID_WORKER;

//  SendMessage(HTopRebar, RB_INSERTBAND, (WPARAM)1, (LPARAM)&rbbi);
*/
    return TRUE;
}

BOOL CMainWindow::InsertTopToolbarBand()
{
    CALL_STACK_MESSAGE1("CMainWindow::InsertTopToolbarBand()");
    REBARBANDINFO rbbi;
    ZeroMemory(&rbbi, sizeof(rbbi));

    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_SIZE | RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE |
                 RBBIM_ID;
    rbbi.cxMinChild = 10;
    rbbi.cyMinChild = TopToolBar->GetNeededHeight();
    rbbi.cx = Configuration.TopToolbarWidth;
    if (Configuration.TopToolbarBreak)
        rbbi.fStyle |= RBBS_BREAK;
    if (Configuration.GripsVisible)
        rbbi.fStyle |= RBBS_GRIPPERALWAYS;
    else
    {
        rbbi.fStyle |= RBBS_NOGRIPPER;
        // so we are not close to the edge
        rbbi.fMask |= RBBIM_HEADERSIZE;
        rbbi.cxHeader = 2;
    }
    rbbi.hwndChild = TopToolBar->HWindow;
    rbbi.wID = BANDID_TOPTOOLBAR;

    int count = (int)SendMessage(HTopRebar, RB_GETBANDCOUNT, 0, 0);
    if (count >= 2 && DriveBar2 != NULL && DriveBar2->HWindow != NULL)
        count -= 2;
    if (Configuration.TopToolbarIndex > count)
        Configuration.TopToolbarIndex = count;
    SendMessage(HTopRebar, RB_INSERTBAND,
                (WPARAM)Configuration.TopToolbarIndex, (LPARAM)&rbbi);
    return TRUE;
}

BOOL CMainWindow::InsertPluginsBarBand()
{
    CALL_STACK_MESSAGE1("CMainWindow::InsertPluginsBarBand()");
    REBARBANDINFO rbbi;
    ZeroMemory(&rbbi, sizeof(rbbi));

    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_SIZE | RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE |
                 RBBIM_ID;
    rbbi.cxMinChild = 10;
    rbbi.cyMinChild = PluginsBar->GetNeededHeight();
    rbbi.cx = Configuration.PluginsBarWidth;
    if (Configuration.PluginsBarBreak)
        rbbi.fStyle |= RBBS_BREAK;
    if (Configuration.GripsVisible)
        rbbi.fStyle |= RBBS_GRIPPERALWAYS;
    else
    {
        rbbi.fStyle |= RBBS_NOGRIPPER;
        // so we are not close to the edge
        rbbi.fMask |= RBBIM_HEADERSIZE;
        rbbi.cxHeader = 2;
    }
    rbbi.hwndChild = PluginsBar->HWindow;
    rbbi.wID = BANDID_PLUGINSBAR;

    int count = (int)SendMessage(HTopRebar, RB_GETBANDCOUNT, 0, 0);
    if (count >= 2 && DriveBar2 != NULL && DriveBar2->HWindow != NULL)
        count -= 2;
    if (Configuration.PluginsBarIndex > count)
        Configuration.PluginsBarIndex = count;
    SendMessage(HTopRebar, RB_INSERTBAND,
                (WPARAM)Configuration.PluginsBarIndex, (LPARAM)&rbbi);
    return TRUE;
}

BOOL CMainWindow::InsertUMToolbarBand()
{
    CALL_STACK_MESSAGE1("CMainWindow::InsertUMToolbarBand()");
    REBARBANDINFO rbbi;
    ZeroMemory(&rbbi, sizeof(rbbi));

    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_SIZE | RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE |
                 RBBIM_ID;
    rbbi.cxMinChild = 10;
    rbbi.cyMinChild = UMToolBar->GetNeededHeight();
    rbbi.cx = Configuration.UserMenuToolbarWidth;
    if (Configuration.UserMenuToolbarBreak)
        rbbi.fStyle |= RBBS_BREAK;
    if (Configuration.GripsVisible)
        rbbi.fStyle |= RBBS_GRIPPERALWAYS;
    else
    {
        rbbi.fStyle |= RBBS_NOGRIPPER;
        // so we are not close to the edge
        rbbi.fMask |= RBBIM_HEADERSIZE;
        rbbi.cxHeader = 2;
    }
    rbbi.hwndChild = UMToolBar->HWindow;
    rbbi.wID = BANDID_UMTOOLBAR;

    int count = (int)SendMessage(HTopRebar, RB_GETBANDCOUNT, 0, 0);
    if (count >= 2 && DriveBar2 != NULL && DriveBar2->HWindow != NULL)
        count -= 2;
    if (Configuration.UserMenuToolbarIndex > count)
        Configuration.UserMenuToolbarIndex = count;

    SendMessage(HTopRebar, RB_INSERTBAND,
                (WPARAM)Configuration.UserMenuToolbarIndex, (LPARAM)&rbbi);
    return TRUE;
}

BOOL CMainWindow::InsertHPToolbarBand()
{
    CALL_STACK_MESSAGE1("CMainWindow::InsertHPToolbarBand()");
    REBARBANDINFO rbbi;
    ZeroMemory(&rbbi, sizeof(rbbi));

    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_SIZE | RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE |
                 RBBIM_ID;
    rbbi.cxMinChild = 10;
    rbbi.cyMinChild = HPToolBar->GetNeededHeight();
    rbbi.cx = Configuration.HotPathsBarWidth;
    if (Configuration.HotPathsBarBreak)
        rbbi.fStyle |= RBBS_BREAK;
    if (Configuration.GripsVisible)
        rbbi.fStyle |= RBBS_GRIPPERALWAYS;
    else
    {
        rbbi.fStyle |= RBBS_NOGRIPPER;
        // so we are not close to the edge
        rbbi.fMask |= RBBIM_HEADERSIZE;
        rbbi.cxHeader = 2;
    }
    rbbi.hwndChild = HPToolBar->HWindow;
    rbbi.wID = BANDID_HPTOOLBAR;

    int count = (int)SendMessage(HTopRebar, RB_GETBANDCOUNT, 0, 0);
    if (count >= 2 && DriveBar2 != NULL && DriveBar2->HWindow != NULL)
        count -= 2;
    if (Configuration.HotPathsBarIndex > count)
        Configuration.HotPathsBarIndex = count;

    SendMessage(HTopRebar, RB_INSERTBAND,
                (WPARAM)Configuration.HotPathsBarIndex, (LPARAM)&rbbi);
    return TRUE;
}

BOOL CMainWindow::InsertDriveBarBand(BOOL twoDriveBars)
{
    CALL_STACK_MESSAGE2("CMainWindow::InsertDriveBarBand(%d)", twoDriveBars);
    REBARBANDINFO rbbi;
    ZeroMemory(&rbbi, sizeof(rbbi));

    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_SIZE | RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE |
                 RBBIM_ID;
    rbbi.cyMinChild = DriveBar->GetNeededHeight();
    rbbi.cx = Configuration.DriveBarWidth;
    if (twoDriveBars)
    {
        rbbi.fMask |= RBBIM_HEADERSIZE;
        rbbi.fStyle = RBBS_NOGRIPPER | RBBS_BREAK;
        rbbi.cxHeader = 0; // note: this value is also set elsewhere
        rbbi.cxMinChild = 0;
    }
    else
    {
        if (Configuration.DriveBarBreak)
            rbbi.fStyle |= RBBS_BREAK;
        if (Configuration.GripsVisible)
            rbbi.fStyle |= RBBS_GRIPPERALWAYS;
        else
            rbbi.fStyle |= RBBS_NOGRIPPER;
        rbbi.cxMinChild = 10;
    }
    rbbi.hwndChild = DriveBar->HWindow;
    rbbi.wID = BANDID_DRIVEBAR;

    int count = (int)SendMessage(HTopRebar, RB_GETBANDCOUNT, 0, 0);

    if (twoDriveBars)
    {
        SendMessage(HTopRebar, RB_INSERTBAND, (WPARAM)count, (LPARAM)&rbbi);
        rbbi.wID = BANDID_DRIVEBAR2;
        rbbi.fStyle = RBBS_NOGRIPPER;
        rbbi.hwndChild = DriveBar2->HWindow;
        SendMessage(HTopRebar, RB_INSERTBAND, (WPARAM)count + 1, (LPARAM)&rbbi);
    }
    else
    {
        if (Configuration.DriveBarIndex > count)
            Configuration.DriveBarIndex = count;
        SendMessage(HTopRebar, RB_INSERTBAND,
                    (WPARAM)Configuration.DriveBarIndex, (LPARAM)&rbbi);
    }
    return TRUE;
}

void CMainWindow::FocusLeftPanel()
{
    FocusPanel(LeftPanel);
    LeftPanel->SetCaretIndex(0, FALSE);
}

BOOL CMainWindow::EditWindowKnowHWND(HWND hwnd)
{
    return EditWindow->KnowHWND(hwnd);
}

void CMainWindow::EditWindowSetDirectory()
{
    SetWindowTitle(); // current directory into the title bar
    CFilesWindow* panel = GetActivePanel();
    if (panel != NULL &&
        (panel->Is(ptDisk) ||
         panel->Is(ptPluginFS) && panel->GetPluginFS()->NotEmpty() &&
             panel->GetPluginFS()->IsServiceSupported(FS_SERVICE_COMMANDLINE)))
    {
        std::wstring dirW;
        EditWindow->Enable(TRUE); // cached in EditWindow
        panel->GetGeneralPath(dirW);
        EditWindow->SetDirectoryW(dirW.c_str());
    }
    else // disable/hide edit-line
    {
        if (EditMode && panel != NULL) // release focus from command line before disabling it
            FocusPanel(panel, TRUE);
        EditWindow->Enable(FALSE); // cached in EditWindow
        EditWindow->SetDirectoryW(L"");
    }
}

HWND CMainWindow::GetEditLineHWND(BOOL disableSkip)
{
    if (EditWindow == NULL || EditWindow->EditLine == NULL)
        return NULL;
    if (disableSkip)
        EditWindow->EditLine->SkipCharacter = FALSE;
    return EditWindow->EditLine->HWindow;
}

HWND CMainWindow::GetActivePanelHWND()
{
    return GetActivePanel()->HWindow;
}

int CMainWindow::GetDirectoryLineHeight()
{
    if (GetActivePanel()->DirectoryLine != NULL &&
        GetActivePanel()->DirectoryLine->HWindow != NULL)
    {
        RECT r;
        GetClientRect(GetActivePanel()->DirectoryLine->HWindow, &r);
        return r.bottom - r.top;
    }
    return 0;
}

void CMainWindow::RefreshDiskFreeSpace()
{
    LeftPanel->RefreshDiskFreeSpace(TRUE, TRUE);
    RightPanel->RefreshDiskFreeSpace(TRUE, TRUE);
}

void CMainWindow::RefreshDirs()
{
    if (sally::unicode::HasWidePathW(LeftPanel->GetPathW()))
        LeftPanel->ChangePathToDisk(LeftPanel->HWindow, LeftPanel->GetPathW());
    else
        LeftPanel->ChangePathToDisk(LeftPanel->HWindow, LeftPanel->GetPathW());
    if (sally::unicode::HasWidePathW(RightPanel->GetPathW()))
        RightPanel->ChangePathToDisk(RightPanel->HWindow, RightPanel->GetPathW());
    else
        RightPanel->ChangePathToDisk(RightPanel->HWindow, RightPanel->GetPathW());
}

// for passing the path to the configuration dialog
std::wstring HotPathSetBufferName;
std::wstring HotPathSetBufferPath;

void CMainWindow::SetUnescapedHotPath(int index, const wchar_t* path)
{
    if (Configuration.HotPathAutoConfig)
    {
        // switch to the buffer so that Cancel works
        HotPathSetBufferName = path;
        HotPathSetBufferPath = path;
        EscapeHotPathDollars(HotPathSetBufferPath);
        // open the HotPaths page and edit item index
        PostMessage(HWindow, WM_USER_CONFIGURATION, 1, index);
    }
    else
    {
        // push the value directly
        std::wstring escapedPath = path;
        EscapeHotPathDollars(escapedPath);
        HotPaths.SetW(index, path, escapedPath.c_str());
        // a change occurred, rebuild the Hot Path Bar
        if (HPToolBar != NULL && HPToolBar->HWindow != NULL)
            HPToolBar->CreateButtons();
        if (Windows7AndLater)
            CreateJumpList();
    }
}

BOOL CMainWindow::GetExpandedHotPath(HWND hParent, int index, std::wstring& expanded)
{
    // if the path is not defined, we can exit immediately
    int pathLen = HotPaths.GetPathLen(index);
    if (pathLen == 0)
        return FALSE;

    // extract the path for us
    // this used to malloc(pathLen + 1) BYTES for a wchar_t buffer -- half the
    // space needed -- and fill it through the lossy narrow GetPath(). The wide getter owns
    // the storage, so both problems go away with the buffer.
    const std::wstring& path = HotPaths.GetPathW(index);

    // perform validation
    int errorPos1, errorPos2;
    if (!ValidateHotPath(hParent, path.c_str(), errorPos1, errorPos2))
        return FALSE;

    // finally perform the expansion
    return ExpandHotPath(hParent, path.c_str(), expanded, FALSE);
}

int CMainWindow::GetUnassignedHotPathIndex()
{
    return HotPaths.GetUnassignedHotPathIndex();
}

// font for our GUI (the panel font can be defined in the configuration)
BOOL GetSystemGUIFont(LOGFONT* lf)
{
    if (!SystemParametersInfo(SPI_GETICONTITLELOGFONT, sizeof(LOGFONT), lf, 0))
    {
        *lf = Sally::Appearance::SystemDialogFont(0);
        lf->lfWeight = FW_NORMAL;
    }
    *lf = Sally::Appearance::LocalizedDialogFont(*lf, LanguageID);
    return TRUE;
}

// tooltip font
BOOL GetSystemTooltipFont(LOGFONT* lf)
{
    NONCLIENTMETRICS ncm{};
    ncm.cbSize = sizeof(ncm);
    *lf = SystemParametersInfo(SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, 0) ?
        ncm.lfStatusFont : Sally::Appearance::SystemDialogFont(0);
    *lf = Sally::Appearance::LocalizedDialogFont(*lf, LanguageID);
    return TRUE;
}

BOOL CreatePanelFont()
{
    CALL_STACK_MESSAGE1("CreatePanelFont()");

    if (Font != NULL)
        HANDLES(DeleteObject(Font));

    LOGFONT lf;
    if (UseCustomPanelFont)
        lf = LogFont; // the user set a custom font
    else
        GetSystemGUIFont(&lf); // get the font from the system

    Font = HANDLES(CreateFontIndirect(&lf));
    if (Font == NULL)
    {
        TRACE_E("Unable to create panel font.");
        return FALSE;
    }

    // create an underlined variant
    BYTE oldUnderline = lf.lfUnderline;
    lf.lfUnderline = TRUE;
    if (FontUL != NULL)
        HANDLES(DeleteObject(FontUL));
    FontUL = HANDLES(CreateFontIndirect(&lf));
    lf.lfUnderline = oldUnderline;
    if (FontUL == NULL)
    {
        TRACE_E("Unable to create underlined panel font.");
        return FALSE;
    }

    HDC dc = HANDLES(GetDC(NULL));
    HFONT oldFont = (HFONT)SelectObject(dc, Font);
    TEXTMETRIC tm;
    GetTextMetrics(dc, &tm);
    FontCharHeight = tm.tmHeight;
    SIZE sz;
    GetTextExtentPoint32W(dc, L"...", 3, &sz);
    TextEllipsisWidth = sz.cx;
    SelectObject(dc, oldFont);
    HANDLES(ReleaseDC(NULL, dc));
    return TRUE;
}

BOOL CreateEnvFonts()
{
    LOGFONT lf;
    GetSystemGUIFont(&lf);

    if (EnvFont != NULL)
        HANDLES(DeleteObject(EnvFont));
    EnvFont = HANDLES(CreateFontIndirect(&lf));
    if (EnvFont == NULL)
    {
        TRACE_E("Unable to create font.");
        return FALSE;
    }

#if SALLY_BOTTOMBAR_BOLD_LABELS
    // Bold variant for the bottom toolbar's labels (kept behind the switch)
    if (EnvFontBold != NULL)
        HANDLES(DeleteObject(EnvFontBold));
    LOGFONT lfBold = MakeBoldToolbarLogFont(lf);
    EnvFontBold = HANDLES(CreateFontIndirect(&lfBold));
    if (EnvFontBold == NULL)
    {
        TRACE_E("Unable to create font.");
        return FALSE;
    }
#endif

    // create an underlined variant
    lf.lfUnderline = TRUE;
    if (EnvFontUL != NULL)
        HANDLES(DeleteObject(EnvFontUL));
    EnvFontUL = HANDLES(CreateFontIndirect(&lf));
    if (EnvFontUL == NULL)
    {
        TRACE_E("Unable to create font.");
        return FALSE;
    }

    HDC dc = HANDLES(GetDC(NULL));
    HFONT oldFont = (HFONT)SelectObject(dc, EnvFont);
    TEXTMETRIC tm;
    GetTextMetrics(dc, &tm);
    EnvFontCharHeight = tm.tmHeight;
    SIZE sz;
    GetTextExtentPoint32W(dc, L"...", 3, &sz);
    TextEllipsisWidthEnv = sz.cx;
    SelectObject(dc, oldFont);
    HANDLES(ReleaseDC(NULL, dc));

    LOGFONT toolLF;
    GetSystemTooltipFont(&toolLF);
    if (TooltipFont != NULL)
        HANDLES(DeleteObject(TooltipFont));
    TooltipFont = HANDLES(CreateFontIndirect(&toolLF));
    if (TooltipFont == NULL)
    {
        TRACE_E("Unable to create font.");
        return FALSE;
    }

    return TRUE;
}

void CMainWindow::SetFont()
{
    CALL_STACK_MESSAGE1("CMainWindow::SetFont()");

    CreatePanelFont();

    if (IsWindowVisible(HWindow))
    {
        RECT r;
        GetClientRect(HWindow, &r);
        PostMessage(HWindow, WM_SIZE, SIZE_RESTORED,
                    MAKELONG(r.right - r.left, r.bottom - r.top));
        HANDLES(EnterCriticalSection(&TimeCounterSection));
        int t1 = MyTimeCounter++;
        int t2 = MyTimeCounter++;
        HANDLES(LeaveCriticalSection(&TimeCounterSection));
        if (LeftPanel != NULL)
            PostMessage(LeftPanel->HWindow, WM_USER_REFRESH_DIR, 0, t1);
        if (RightPanel != NULL)
            PostMessage(RightPanel->HWindow, WM_USER_REFRESH_DIR, 0, t2);
        InvalidateRect(HWindow, NULL, FALSE);
    }
}

void CMainWindow::SetEnvFont()
{
    CALL_STACK_MESSAGE1("CMainWindow::SetEnvFont()");

    CreateEnvFonts();

    if (MenuBar != NULL)
        MenuBar->SetFont();
    if (EditWindow != NULL)
        EditWindow->SetFont();
    if (UMToolBar != NULL)
        UMToolBar->SetFont();
    if (HPToolBar != NULL)
        HPToolBar->SetFont();
    if (DriveBar != NULL)
        DriveBar->SetFont();
    if (DriveBar2 != NULL)
        DriveBar2->SetFont();
    if (BottomToolBar != NULL)
        BottomToolBar->SetFont();

    if (HTopRebar != NULL)
    {
        REBARBANDINFO rbbi;
        rbbi.cbSize = sizeof(REBARBANDINFO);
        rbbi.fMask = RBBIM_CHILDSIZE;
        rbbi.cxMinChild = 10;
        rbbi.cxMinChild = 10;
        if (MenuBar != NULL)
        {
            rbbi.cyMinChild = MenuBar->GetNeededHeight();
            SendMessage(HTopRebar, RB_SETBANDINFO, (WPARAM)Configuration.MenuIndex, (LPARAM)&rbbi);
        }
        if (DriveBar != NULL && DriveBar->HWindow != NULL)
        {
            rbbi.cyMinChild = DriveBar->GetNeededHeight();
            int index;
            if (DriveBar2 != NULL && DriveBar2->HWindow != NULL)
                index = (int)SendMessage(HTopRebar, RB_GETBANDCOUNT, 0, 0) - 2;
            else
                index = Configuration.DriveBarIndex;
            SendMessage(HTopRebar, RB_SETBANDINFO, (WPARAM)index, (LPARAM)&rbbi);
        }
        if (DriveBar2 != NULL && DriveBar2->HWindow != NULL)
        {
            rbbi.cyMinChild = DriveBar2->GetNeededHeight();
            int index = (int)SendMessage(HTopRebar, RB_GETBANDCOUNT, 0, 0) - 1;
            SendMessage(HTopRebar, RB_SETBANDINFO, (WPARAM)index, (LPARAM)&rbbi);
        }
        if (UMToolBar != NULL && UMToolBar->HWindow != NULL)
        {
            rbbi.cyMinChild = UMToolBar->GetNeededHeight();
            SendMessage(HTopRebar, RB_SETBANDINFO, (WPARAM)Configuration.UserMenuToolbarIndex, (LPARAM)&rbbi);
        }
        if (HPToolBar != NULL && HPToolBar->HWindow != NULL)
        {
            rbbi.cyMinChild = HPToolBar->GetNeededHeight();
            SendMessage(HTopRebar, RB_SETBANDINFO, (WPARAM)Configuration.HotPathsBarIndex, (LPARAM)&rbbi);
        }
    }

    if (LeftPanel != NULL)
        LeftPanel->SetFont();
    if (RightPanel != NULL)
        RightPanel->SetFont();

    if (IsWindowVisible(HWindow))
    {
        RECT r;
        GetClientRect(HWindow, &r);
        PostMessage(HWindow, WM_SIZE, SIZE_RESTORED,
                    MAKELONG(r.right - r.left, r.bottom - r.top));
        HANDLES(EnterCriticalSection(&TimeCounterSection));
        int t1 = MyTimeCounter++;
        int t2 = MyTimeCounter++;
        HANDLES(LeaveCriticalSection(&TimeCounterSection));
        if (LeftPanel != NULL)
        {
            LeftPanel->SleepIconCacheThread();
            LeftPanel->IconCache->Release();
            LeftPanel->EndOfIconReadingTime = GetTickCount() - 10000;
            LeftPanel->UseThumbnails = FALSE;
            PostMessage(LeftPanel->HWindow, WM_USER_REFRESH_DIR, 0, t1);
        }
        if (RightPanel != NULL)
        {
            RightPanel->SleepIconCacheThread();
            RightPanel->IconCache->Release();
            RightPanel->EndOfIconReadingTime = GetTickCount() - 10000;
            RightPanel->UseThumbnails = FALSE;
            PostMessage(RightPanel->HWindow, WM_USER_REFRESH_DIR, 0, t2);
        }
        InvalidateRect(HWindow, NULL, FALSE);
    }
}

void CMainWindow::FillUserMenu2(CMenuPopup* menu, int* iterator, int max, BOOL submenu,
                                const std::vector<bool>* shown)
{
    MENU_ITEM_INFO mii;
    int added = 0;
    for (; *iterator < max; (*iterator)++)
    {
        // A hidden submenu's whole block, closing marker included, is left out
        if (shown != NULL && *iterator < (int)shown->size() && !(*shown)[*iterator])
            continue;
        switch (UserMenuItems->At(*iterator)->Type)
        {
        case umitSeparator:
        {
            mii.Mask = MENU_MASK_TYPE;
            mii.Type = MENU_TYPE_SEPARATOR;
            menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
            break;
        }

        case umitItem:
        {
            mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_STRING | MENU_MASK_ICON;
            mii.State = 0;
            mii.Type = MENU_TYPE_STRING;
            mii.ID = CM_USERMENU_MIN + *iterator;
            mii.String = const_cast<wchar_t*>(UserMenuItems->At(*iterator)->ItemName.c_str());
            mii.HIcon = UserMenuItems->At(*iterator)->UMIcon;
            menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
            added++;
            break;
        }

        case umitSubmenuBegin:
        {
            CMenuPopup* popup = new CMenuPopup();
            if (popup == NULL)
            {
                TRACE_E(LOW_MEMORY);
                return;
            }
            mii.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_ICON | MENU_MASK_SUBMENU;
            mii.Type = MENU_TYPE_STRING;
            mii.SubMenu = popup;
            mii.String = const_cast<wchar_t*>(UserMenuItems->At(*iterator)->ItemName.c_str());
            mii.HIcon = UserMenuItems->At(*iterator)->UMIcon;
            menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
            // recursion
            (*iterator)++;
            FillUserMenu2(popup, iterator, max, TRUE, shown);
            added++;
            break;
        }

        case umitSubmenuEnd:
        {
            // Retain orphan markers in the model, but do not let a saved
            // malformed root marker hide all following commands.
            if (submenu)
                goto ESCAPE;
            break;
        }
        }
    }
ESCAPE:
    if (added == 0)
    {
        mii.Mask = MENU_MASK_TYPE | MENU_MASK_STATE | MENU_MASK_STRING;
        mii.Type = MENU_TYPE_STRING;
        mii.State = MENU_STATE_GRAYED;
        mii.String = LoadStrW(IDS_EMPTYUSERMENU);
        menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
    }
}

void CMainWindow::FillUserMenu(CMenuPopup* menu, BOOL customize)
{
    FillUserMenu(menu, customize, GetUserMenuContext());
}

Sally::UserMenuConditions::Context CMainWindow::GetUserMenuContext()
{
    using namespace Sally::UserMenuConditions;
    Context context;
    CFilesWindow* panel = GetActivePanel();
    if (panel == NULL)
        return context; // Unknown: nothing to describe, nothing is filtered
    if (panel->Is(ptDisk))
    {
        context.Panel = PanelKind::Disk;
        context.Path = panel->GetPathW();
    }
    else
        context.Panel = panel->Is(ptZIPArchive) ? PanelKind::Archive : PanelKind::PluginFS;
    if (panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree && FolderTrees)
    {
        const auto path = FolderTrees->ActionFolderPath(panel);
        context.Focus = FocusKind::Folder;
        context.FocusName = path == sally::tree::Root(path) ? path : path.substr(path.find_last_of(L'\\') + 1);
        context.Path = path;
        return context;
    }
    const int caret = panel->GetCaretIndex();
    if (caret >= 0 && caret < panel->Dirs->Count + panel->Files->Count)
    {
        if (caret < panel->Dirs->Count)
        {
            context.FocusName = panel->Dirs->At(caret).Name;
            context.Focus = caret == 0 && context.FocusName == L".." ? FocusKind::Parent : FocusKind::Folder;
        }
        else
        {
            context.FocusName = panel->Files->At(caret - panel->Dirs->Count).Name;
            context.Focus = FocusKind::File;
        }
    }
    return context;
}

void CMainWindow::FillUserMenu(CMenuPopup* menu, BOOL customize, const Sally::UserMenuConditions::Context& context)
{
    int max = min(CM_USERMENU_MAX - CM_USERMENU_MIN, UserMenuItems->Count);

    const std::vector<bool> shown =
        Sally::UserMenuConditions::MenuEntriesShown(UserMenuConditionEntries(*UserMenuItems, max, context));
    int iterator = 0;
    FillUserMenu2(menu, &iterator, max, FALSE, &shown);

    if (customize)
    {
        // add a separator and the configuration option
        MENU_ITEM_INFO mii;
        mii.Mask = MENU_MASK_TYPE;
        mii.Type = MENU_TYPE_SEPARATOR;
        menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
        mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_STRING | MENU_MASK_ICON;
        mii.Type = MENU_TYPE_STRING;
        mii.State = 0;
        mii.ID = CM_CUSTOMIZE_USERMENU;
        mii.String = LoadStrW(IDS_CUSTOMIZE_HOTPATHS);
        mii.HIcon = NULL;
        menu->InsertItem(0xFFFFFFFF, TRUE, &mii);
    }
}

/*
void
CMainWindow::ReleaseMenuNew()
{
  CALL_STACK_MESSAGE1("CMainWindow::ReleaseMenuNew()");
  if (ContextMenuNew != NULL) ContextMenuNew->Release();

  MENUITEMINFO mi;
  mi.cbSize = sizeof(mi);
  mi.fMask = MIIM_STATE | MIIM_SUBMENU;
  mi.fState = MFS_GRAYED;
  mi.hSubMenu = NULL;
  SetMenuItemInfo(GetSubMenu(Menu->HMenu, FILES_MENU_INDEX), CM_NEWMENU, FALSE, &mi);
}
*/

void CMainWindow::LayoutWindows()
{
    RECT r;
    GetClientRect(HWindow, &r);
    SendMessage(HWindow, WM_SIZE, SIZE_RESTORED,
                MAKELONG(r.right - r.left, r.bottom - r.top));
}

void CMainWindow::AddTrayIcon(BOOL updateIcon)
{
    CALL_STACK_MESSAGE1("CMainWindow::AddTrayIcon()");

    NOTIFYICONDATAW tnid;
    memset(&tnid, 0, sizeof(tnid));
    tnid.cbSize = sizeof(tnid);
    tnid.hWnd = HWindow;
    tnid.uID = TASKBAR_ICON_ID;
    tnid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tnid.uCallbackMessage = WM_USER_ICON_NOTIFY;
    int resID = MainWindowIcons[Configuration.GetMainWindowIconIndex()].IconResID;
    tnid.hIcon = SalLoadIcon(HInstance, resID, GetIconSizePx(ICONSIZE_16));
    std::wstring tipW = MAINWINDOW_NAME;
    lstrcpynW(tnid.szTip, tipW.c_str(), sizeof(tnid.szTip) / sizeof(tnid.szTip[0]));
    Shell_NotifyIconW(updateIcon ? NIM_MODIFY : NIM_ADD, &tnid);
    HANDLES(DestroyIcon(tnid.hIcon));
}

void CMainWindow::RemoveTrayIcon()
{
    CALL_STACK_MESSAGE1("CMainWindow::RemoveTrayIcon()");
    NOTIFYICONDATAW tnid;
    memset(&tnid, 0, sizeof(tnid));
    tnid.cbSize = sizeof(tnid);
    tnid.hWnd = HWindow;
    tnid.uID = TASKBAR_ICON_ID;
    tnid.uFlags = 0;
    Shell_NotifyIconW(NIM_DELETE, &tnid);
}

void CMainWindow::SetTrayIconTextW(const wchar_t* text)
{
    CALL_STACK_MESSAGE1("CMainWindow::SetTrayIconText()");
    if (!Configuration.StatusArea)
    {
        TRACE_E("CMainWindow::SetTrayIconText(): !Configuration.StatusArea");
        return;
    }
    NOTIFYICONDATAW tnid;
    memset(&tnid, 0, sizeof(tnid));
    tnid.cbSize = sizeof(tnid);
    tnid.hWnd = HWindow;
    tnid.uID = TASKBAR_ICON_ID;
    tnid.uFlags = NIF_TIP;
    lstrcpynW(tnid.szTip, text != NULL ? text : L"", sizeof(tnid.szTip) / sizeof(tnid.szTip[0]));
    Shell_NotifyIconW(NIM_MODIFY, &tnid);
}

std::wstring CMainWindow::GetFormatedPathForTitle()
{
    int titleBarMode = Configuration.TitleBarMode;
    // a plugin FS without support for retrieving the path for the window title can only display the Full Path
    CFilesWindow* panel = GetActivePanel();
    if (panel == NULL)
        return L"";
    if (FolderTrees)
    {
        const auto failed = FolderTrees->ErrorTitle(panel);
        if (!failed.empty()) return failed;
    }
    if (panel->Is(ptPluginFS) &&
        !panel->GetPluginFS()->IsServiceSupported(FS_SERVICE_GETPATHFORMAINWNDTITLE))
    {
        titleBarMode = TITLE_BAR_MODE_FULLPATH;
    }
    std::wstring path;
    switch (titleBarMode)
    {
    case TITLE_BAR_MODE_COMPOSITE:
    {
        if (!panel->Is(ptPluginFS) ||
            !panel->GetPluginFS()->GetPathForMainWindowTitleW(panel->GetPluginFS()->GetPluginFSName(), 2, path))
        {
            // we should display "root\...\current directory"
            panel->GetGeneralPath(path);
            if (!path.empty())
            {
                size_t trimStart = std::wstring::npos;
                size_t trimEnd = std::wstring::npos;
                if (panel->Is(ptDisk) || panel->Is(ptZIPArchive))
                {
                    path = sally::unicode::MakeCompositePathTitle(
                        path, GetRootPath(path.c_str()).length());
                }
                else
                {
                    if (panel->Is(ptPluginFS))
                    {
                        int chars = 0;
                        int pathLen = static_cast<int>(path.size());
                        // if FS does not support FS_SERVICE_GETNEXTDIRLINEHOTPATH, we get FALSE and show the full path
                        if (panel->GetPluginFS()->GetNextDirectoryLineHotPath(path.c_str(), pathLen, chars) &&
                            chars < pathLen) // end of path isn't a point of division; bug in GetNextDirectoryLineHotPath implementation
                        {
                            // we isolated the root
                            trimStart = static_cast<size_t>(chars);
                            int lastChars = chars;
                            while (panel->GetPluginFS()->GetNextDirectoryLineHotPath(path.c_str(), pathLen, chars))
                            {
                                // we are looking for the last component we want to keep
                                if (chars < pathLen)
                                    lastChars = chars;
                                else
                                    break; // end of path isn't a point of division;bug in GetNextDirectoryLineHotPath implementation
                            }
                            trimEnd = static_cast<size_t>(lastChars);
                        }
                    }
                }
                // trim the path
                if (!panel->Is(ptDisk) && !panel->Is(ptZIPArchive) &&
                    trimStart != std::wstring::npos && trimEnd != std::wstring::npos && trimEnd > trimStart)
                    path.replace(trimStart, trimEnd - trimStart, L"...");
            }
        }
        break;
    }

    case TITLE_BAR_MODE_DIRECTORY:
    {
        if (!panel->Is(ptPluginFS) ||
            !panel->GetPluginFS()->GetPathForMainWindowTitleW(panel->GetPluginFS()->GetPluginFSName(), 1, path))
        {
            // we should display only the current directory
            panel->GetGeneralPath(path);
            if (!path.empty())
            {
                if (panel->Is(ptDisk) || panel->Is(ptZIPArchive))
                {
                    path = sally::unicode::MakeDirectoryPathTitle(
                        path, GetRootPath(path.c_str()).length());
                }
                else
                {
                    if (panel->Is(ptPluginFS))
                    {
                        int chars = 0;
                        int pathLen = static_cast<int>(path.size());
                        int lastChars = 0;
                        // if FS does not support FS_SERVICE_GETNEXTDIRLINEHOTPATH, we get FALSE and show the full path
                        while (panel->GetPluginFS()->GetNextDirectoryLineHotPath(path.c_str(), pathLen, chars))
                        {
                            if (chars < pathLen)
                                lastChars = chars;
                            else
                                break; // end of path isn't a point of division; bug in GetNextDirectoryLineHotPath implementation
                        }
                        if (lastChars > 0)
                        {
                            size_t start = static_cast<size_t>(lastChars);
                            if (path[start] == L'/' || path[start] == L'\\')
                                ++start;
                            path.erase(0, start);
                        }
                    }
                }
            }
        }
        break;
    }

    case TITLE_BAR_MODE_FULLPATH:
    {
        // return the full path
        panel->GetGeneralPath(path);
        break;
    }

    default:
    {
        TRACE_E("Configuration.TitleBarMode = " << Configuration.TitleBarMode);
    }
    }
    return path;
}

static std::wstring GetFormatedPathForTitleW(CMainWindow* mainWindow)
{
    return mainWindow->GetFormatedPathForTitle();
}

void CMainWindow::SetWindowTitle(const wchar_t* text)
{
    CALL_STACK_MESSAGE2("CMainWindow::SetWindowTitle(%ls)", text);
    const BOOL useDefaultTitle = (text == NULL);
    const std::wstring currentTitle = GetWindowTextStringW(HWindow);

    // The narrow 'stdWndName' title builder that used to live here was a
    // laundered mirror of the wide builder below: it wrote into a fixed buffer with
    // strcpy/strcat/sprintf, then assigned the result to 'text' -- which the tail of this
    // function never reads when useDefaultTitle is TRUE. Only its USE_BETA_EXPIRATION_DATE
    // suffix had no wide counterpart, so that one is carried over below.

    std::wstring textW;
    if (useDefaultTitle)
    {
        std::wstring pathW = GetFormatedPathForTitleW(this);

        if (Configuration.UseTitleBarPrefixForced && !Configuration.TitleBarPrefixForced.empty())
        {
            textW += Configuration.TitleBarPrefixForced;
            textW += L" - ";
        }
        else if (Configuration.UseTitleBarPrefix && !Configuration.TitleBarPrefix.empty())
        {
            textW += Configuration.TitleBarPrefix;
            textW += L" - ";
        }

        if (Configuration.TitleBarShowPath && !pathW.empty())
        {
            textW += pathW;
            textW += L" - ";
        }

        textW += MAINWINDOW_NAME;
#if defined(GIT_VERSION_AVAILABLE) && defined(GIT_VERSION)
        textW += L" ";
        textW += GIT_VERSION_W;
        textW += L" (";
        textW += SAL_VER_PLATFORM_W;
        textW += L")";
#else
        textW += L" ";
        textW += VERSINFO_VERSION_W;
#endif
        if (RunningAsAdmin)
        {
            textW += L" (";
            textW += LoadStrW(IDS_AS_ADMIN_TITLE);
            textW += L")";
        }
#ifdef X64_STRESS_TEST
        textW += L" ST";
#endif

#ifdef USE_BETA_EXPIRATION_DATE
        // beta version Expires on
        textW += L" - Expires on ";
        std::wstring expire;
        const int required = GetDateFormatW(LOCALE_USER_DEFAULT, DATE_LONGDATE,
                                            &BETA_EXPIRATION_DATE, NULL, NULL, 0);
        if (required > 0)
        {
            expire.resize(required, L'\0');
            if (GetDateFormatW(LOCALE_USER_DEFAULT, DATE_LONGDATE, &BETA_EXPIRATION_DATE,
                               NULL, expire.data(), required) != 0)
                expire.resize(required - 1);
            else
                expire.clear();
        }
        if (expire.empty())
            expire = FormatStrW(L"%u.%u.%u", BETA_EXPIRATION_DATE.wDay,
                                BETA_EXPIRATION_DATE.wMonth, BETA_EXPIRATION_DATE.wYear);
        textW += expire;
#endif // USE_BETA_EXPIRATION_DATE
    }

    if (useDefaultTitle)
    {
        // WM_ACTIVATE can arrive while the first-run window is being created,
        // before a configuration root has been selected. Never construct a
        // std::wstring from that not-yet-initialized profile pointer.
        if (SALAMANDER_ROOT_REG != NULL && gRegistry != NULL)
            textW += Sally::Supporter::SupporterTitleSuffix(SALAMANDER_ROOT_REG, *gRegistry, LanguageID);
        ::SetWindowTextW(HWindow, textW.c_str());
        if (Configuration.StatusArea)
            SetTrayIconTextW(textW.c_str());
    }
    else if (currentTitle != text)
    {
        ::SetWindowTextW(HWindow, text);
        if (Configuration.StatusArea)
            SetTrayIconTextW(text);
    }
}

void CMainWindow::SetWindowIcon()
{
    Sally::Appearance::SetWindowIcon(HWindow, HInstance, Configuration.GetMainWindowIconIndex());

    if (Configuration.StatusArea)
        AddTrayIcon(TRUE);
}

// Ctrl+Alt rows show effective user assignments; btbsCount is an empty toolbar
CBottomTBStateEnum VirtKeyStateTable[2][2][2] =
    {
        {
            {btbsNormal, btbsCtrl},
            {btbsAlt, btbsCtrlAlt},
        },
        {
            {btbsShift, btbsCtrlShift},
            {btbsAltShift, btbsCtrlAltShift},
        }};

void CMainWindow::UpdateBottomToolBar()
{
    if (BottomToolBar == NULL || BottomToolBar->HWindow == NULL)
        return;

    DWORD shiftPressed = (GetKeyState(VK_SHIFT) & 0x8000) != 0 ? 1 : 0;
    DWORD altPressed = (GetKeyState(VK_MENU) & 0x8000) != 0 ? 1 : 0;
    DWORD ctrlPressed = (GetKeyState(VK_CONTROL) & 0x8000) != 0 ? 1 : 0;

    CBottomTBStateEnum newState = btbsCount;
    if (CaptionIsActive)
    {
        if (MenuBar != NULL && MenuBar->IsInMenuLoop())
            newState = btbsMenu;
        else
            newState = ctrlPressed && (GetKeyState(VK_RMENU) & 0x8000) ? btbsCount :
                VirtKeyStateTable[shiftPressed][altPressed][ctrlPressed];
    }
    else
        newState = btbsNormal;

    BottomToolBar->SetState(newState);
    BottomToolBar->UpdateItemsState();
}

CMainWindowsHitTestEnum
CMainWindow::HitTest(int xPos, int yPos) // screen coordinates
{
    POINT p;
    p.x = xPos;
    p.y = yPos;
    RECT clientRect;
    RECT r;
    GetClientRect(HWindow, &clientRect);
    r = clientRect;
    MapWindowPoints(HWindow, NULL, (POINT*)&r, 2);

    // if the point is outside the client area, we don't care
    if (!PtInRect(&r, p))
        return mwhteNone;

    CMainWindowsHitTestEnum hit = mwhteNone;

    // find which window owns the point
    ScreenToClient(HWindow, &p);

    // rebar?
    if (PtInChild(HTopRebar, p))
    {
        RBHITTESTINFO hti;
        hti.pt = p;
        if (SendMessage(HTopRebar, RB_HITTEST, 0, (LPARAM)&hti) == -1 ||
            hti.flags == RBHT_NOWHERE || hti.iBand == -1) // perhaps too many tests, but we want to be sure...
        {
            hit = mwhteTopRebar;
        }
        else
        {
            REBARBANDINFO rbi;
            rbi.cbSize = sizeof(rbi);
            rbi.fMask = RBBIM_ID;
            SendMessage(HTopRebar, RB_GETBANDINFO, hti.iBand, (LPARAM)&rbi);
            switch (rbi.wID)
            {
            case BANDID_MENU:
                hit = mwhteMenu;
                break;
            case BANDID_TOPTOOLBAR:
                hit = mwhteTopToolbar;
                break;
            case BANDID_PLUGINSBAR:
                hit = mwhtePluginsBar;
                break;
            case BANDID_UMTOOLBAR:
                hit = mwhteUMToolbar;
                break;
            case BANDID_HPTOOLBAR:
                hit = mwhteHPToolbar;
                break;
            case BANDID_DRIVEBAR:
                hit = mwhteDriveBar;
                break;
            case BANDID_DRIVEBAR2:
                hit = mwhteDriveBar;
                break;
            case BANDID_WORKER:
                hit = mwhteWorker;
                break;
            default:
            {
                TRACE_E("Unknown band in rebar id = " << rbi.wID);
                hit = mwhteTopRebar;
            }
            }
        }
    }

    // middle toolbar?
    if (hit == mwhteNone)
    {
        if (PtInChild(MiddleToolBar->HWindow, p))
            hit = mwhteMiddleToolbar;
    }

    // command line?
    if (hit == mwhteNone)
    {
        if (PtInChild(EditWindow->HWindow, p))
            hit = mwhteCmdLine;
    }

    // bottom toolbar?
    if (hit == mwhteNone)
    {
        if (PtInChild(((CWindow*)BottomToolBar)->HWindow, p))
            hit = mwhteBottomToolbar;
    }

    // split line?
    if (hit == mwhteNone)
    {
        GetSplitRect(r);
        if (PtInRect(&r, p))
            hit = mwhteSplitLine;
    }

    // left panel?
    if (hit == mwhteNone)
    {
        if (PtInChild(LeftPanel->HWindow, p))
        {
            if (PtInChild(LeftPanel->DirectoryLine->HWindow, p))
                hit = mwhteLeftDirLine;
            else if (PtInChild(LeftPanel->GetHeaderLineHWND(), p))
                hit = mwhteLeftHeaderLine;
            else if (PtInChild(LeftPanel->StatusLine->HWindow, p))
                hit = mwhteLeftStatusLine;
            else
                hit = mwhteLeftWorkingArea;
        }
    }

    // right panel?
    if (hit == mwhteNone)
    {
        if (PtInChild(RightPanel->HWindow, p))
        {
            if (PtInChild(RightPanel->DirectoryLine->HWindow, p))
                hit = mwhteRightDirLine;
            else if (PtInChild(RightPanel->GetHeaderLineHWND(), p))
                hit = mwhteRightHeaderLine;
            else if (PtInChild(RightPanel->StatusLine->HWindow, p))
                hit = mwhteRightStatusLine;
            else
                hit = mwhteRightWorkingArea;
        }
    }

    return hit;
}

void CMainWindow::OnWmContextMenu(HWND hWnd, int xPos, int yPos)
{
    CALL_STACK_MESSAGE3("CMainWindow::OnWmContextMenu(, %d, %d)", xPos, yPos);

    CMainWindowsHitTestEnum hit = HitTest(xPos, yPos);

    if (hit == mwhteNone)
        return;

    BOOL mainClass = (hit == mwhteTopRebar || hit == mwhteMenu || hit == mwhteTopToolbar ||
                      hit == mwhteUMToolbar || hit == mwhteDriveBar || hit == mwhteCmdLine ||
                      hit == mwhteBottomToolbar || hit == mwhteMiddleToolbar ||
                      hit == mwhteHPToolbar || hit == mwhtePluginsBar);
    BOOL leftPanel = (hit == mwhteLeftDirLine || hit == mwhteLeftHeaderLine ||
                      hit == mwhteLeftStatusLine);
    BOOL panelClass = (leftPanel || hit == mwhteRightDirLine || hit == mwhteRightHeaderLine ||
                       hit == mwhteRightStatusLine);

    // create the menu
    CMenuPopup menu;

    menu.SetImageList(HGrayToolBarImageList, TRUE);
    menu.SetHotImageList(HHotToolBarImageList, TRUE);

    // prepare a separator item
    MENU_ITEM_INFO miiSep;
    miiSep.Mask = MENU_MASK_TYPE;
    miiSep.Type = MENU_TYPE_SEPARATOR;

    MENU_ITEM_INFO mii;
    mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_STRING | MENU_MASK_SUBMENU | MENU_MASK_IMAGEINDEX;
    mii.Type = MENU_TYPE_STRING;
    mii.State = 0;
    mii.ImageIndex = -1;
    mii.SubMenu = NULL;

    // fill it
    if (hit == mwhteSplitLine)
    {
        int i;
        for (i = 2; i < 9; i++)
        {
            std::wstring text = FormatStrW(L"&%d0 / %d0", i, 10 - i);
            mii.ID = i;
            mii.State = i == 5 ? MENU_STATE_DEFAULT : 0;
            mii.String = text.data();
            menu.InsertItem(0xffffffff, TRUE, &mii);
        }
    }

    if (mainClass)
    {
        /* used by the export_mnu.py script that generates salmenu.mnu for Translator;
           keep synchronized with the InsertItem() call below...
MENU_TEMPLATE_ITEM ToolbarsCtxMenu[] = 
{
  {MNTT_PB, 0
  {MNTT_IT, IDS_TOPTOOLBAR
  {MNTT_IT, IDS_PLUGINSBAR
  {MNTT_IT, IDS_UMTOOLBAR
  {MNTT_IT, IDS_HPTOOLBAR
  {MNTT_IT, IDS_DRIVEBAR
  {MNTT_IT, IDS_DRIVEBAR2
  {MNTT_IT, IDS_MIDDLETOOLBAR
  {MNTT_IT, IDS_COMMANDLINE
  {MNTT_IT, IDS_BOTTOMTOOLBAR
  {MNTT_IT, IDS_GRIPSINTOOLBAR
  {MNTT_IT, IDS_SHOWLABELS
  {MNTT_IT, IDS_CUSTOMIZE
  {MNTT_PE, 0
};
*/

        mii.String = LoadStrW(IDS_TOPTOOLBAR);
        mii.ID = 1;
        mii.State = TopToolBar->HWindow != NULL ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_PLUGINSBAR);
        mii.ID = 12;
        mii.State = PluginsBar->HWindow != NULL ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_UMTOOLBAR);
        mii.ID = 2;
        mii.State = UMToolBar->HWindow != NULL ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_HPTOOLBAR);
        mii.ID = 11;
        mii.State = HPToolBar->HWindow != NULL ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_DRIVEBAR);
        mii.ID = 3;
        mii.State = (DriveBar->HWindow != NULL && DriveBar2->HWindow == NULL) ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_DRIVEBAR2);
        mii.ID = 4;
        mii.State = (DriveBar->HWindow != NULL && DriveBar2->HWindow != NULL) ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_MIDDLETOOLBAR);
        mii.ID = 10;
        mii.State = (MiddleToolBar->HWindow != NULL) ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_COMMANDLINE);
        mii.ID = 5;
        mii.State = EditPermanentVisible ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_BOTTOMTOOLBAR);
        mii.ID = 6;
        mii.State = ((CWindow*)BottomToolBar)->HWindow != NULL ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        menu.InsertItem(0xffffffff, TRUE, &miiSep);

        mii.String = LoadStrW(IDS_GRIPSINTOOLBAR);
        mii.ID = 9;
        mii.State = Configuration.GripsVisible ? 0 : MENU_STATE_CHECKED;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_SHOWLABELS);
        mii.ID = 8;
        mii.State = Configuration.UserMenuToolbarLabels ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        if (hit == mwhteTopToolbar || hit == mwhteUMToolbar || hit == mwhteHPToolbar ||
            hit == mwhteMiddleToolbar || hit == mwhtePluginsBar)
        {
            menu.InsertItem(0xffffffff, TRUE, &miiSep);

            mii.String = LoadStrW(IDS_CUSTOMIZE);
            mii.ID = 7;
            mii.State = 0;
            menu.InsertItem(0xffffffff, TRUE, &mii);
        }
    }

    std::wstring HotText;
    int HeaderLineItem = -1; // will be filled with the item index if the user clicked on one

    if (panelClass)
    {
        CFilesWindow* panel = leftPanel ? LeftPanel : RightPanel;

        /* used by the export_mnu.py script that generates salmenu.mnu for Translator;
           keep synchronized with the InsertItem() call below...
MENU_TEMPLATE_ITEM DirLineHeaderLineMenu[] = 
{
  {MNTT_PB, 0
  {MNTT_IT, IDS_HDR_ELASTIC
  {MNTT_IT, IDS_HDR_SMARTMODE
  {MNTT_IT, IDS_MENU_LEFT_VIEW
  {MNTT_IT, IDS_DIRECTORYLINE
  {MNTT_IT, IDS_HEADERLINE
  {MNTT_IT, IDS_INFORMATIONLINE
  {MNTT_IT, IDS_CUSTOMIZEPANEL
  {MNTT_PE, 0
};
MENU_TEMPLATE_ITEM DirLinePathMenu[] = 
{
  {MNTT_PB, 0
  {MNTT_IT, IDS_CHANGEDIRECTORY
  {MNTT_IT, IDS_SETHOTPATH
  {MNTT_IT, IDS_COPYTOCLIPBOARD
  {MNTT_IT, IDS_DIRECTORYLINE
  {MNTT_IT, IDS_HEADERLINE
  {MNTT_IT, IDS_INFORMATIONLINE
  {MNTT_IT, IDS_CUSTOMIZEPANEL
  {MNTT_PE, 0
};
MENU_TEMPLATE_ITEM InfoLineMenu[] = 
{
  {MNTT_PB, 0
  {MNTT_IT, IDS_COPYTOCLIPBOARD
  {MNTT_IT, IDS_DIRECTORYLINE
  {MNTT_IT, IDS_HEADERLINE
  {MNTT_IT, IDS_INFORMATIONLINE
  {MNTT_IT, IDS_CUSTOMIZEPANEL
  {MNTT_PE, 0
};
*/

        if (hit == mwhteLeftHeaderLine || hit == mwhteRightHeaderLine)
        {
            CHeaderLine* hdrLine = panel->GetHeaderLine();
            if (hdrLine != NULL)
            {
                // find out over which item of the header line the point is located
                POINT hdrP;
                hdrP.x = xPos;
                hdrP.y = yPos;
                ScreenToClient(hdrLine->HWindow, &hdrP);
                int index = -1;
                BOOL extInName;
                CHeaderHitTestEnum ht = hdrLine->HitTest(hdrP.x, hdrP.y, index, extInName);
                if ((ht == hhtItem || ht == hhtDivider) && index >= 0)
                {
                    HeaderLineItem = index;
                    CColumn* column = &panel->Columns[index];

                    mii.String = LoadStrW(IDS_HDR_ELASTIC);
                    mii.ID = 1;
                    mii.State = column->FixedWidth ? 0 : MENU_STATE_CHECKED;
                    menu.InsertItem(0xffffffff, TRUE, &mii);

                    if (index == 0 /* Name column */)
                    {
                        mii.String = LoadStrW(IDS_HDR_SMARTMODE);
                        mii.ID = 17;
                        mii.State = GetSmartColumnMode(panel) ? MENU_STATE_CHECKED : 0;
                        menu.InsertItem(0xffffffff, TRUE, &mii);
                    }
                }
            }

            mii.String = LoadStrW(IDS_MENU_LEFT_VIEW);
            mii.ID = 2;
            mii.State = 0;
            menu.InsertItem(0xffffffff, TRUE, &mii);

            menu.InsertItem(0xffffffff, TRUE, &miiSep);

            /*
      wchar_t modiBuff[200];
      strcpy(modiBuff, LoadStr(IDS_HDR_ELASTIC));
      mii.String = modiBuff;
      mii.ID = 1;
      mii.State = Configuration.ElasticMode ? MENU_STATE_CHECKED : 0;
      menu.InsertItem(0xffffffff, TRUE, &mii);
      menu.InsertItem(0xffffffff, TRUE, &miiSep);
      strcpy(modiBuff, LoadStr(IDS_HDR_EXTENSION));
      InsertMenu(hMenu, 0xffffffff, MF_BYPOSITION | MF_STRING | 
                 (Configuration.ShowExtension ? MF_CHECKED : 0),
                 2, modiBuff);
      InsertMenuW(hMenu, 0xffffffff, MF_BYPOSITION | MF_STRING | 
                 (Configuration.ShowDosName ? MF_CHECKED : 0),
                 3, LoadStrW(IDS_HDR_DOS));
      InsertMenuW(hMenu, 0xffffffff, MF_BYPOSITION | MF_STRING | 
                 (Configuration.ShowSize ? MF_CHECKED : 0),
                 4, LoadStrW(IDS_HDR_SIZE));
      InsertMenuW(hMenu, 0xffffffff, MF_BYPOSITION | MF_STRING | 
                 (Configuration.ShowDate ? MF_CHECKED : 0),
                 5, LoadStrW(IDS_HDR_DATE));
      InsertMenuW(hMenu, 0xffffffff, MF_BYPOSITION | MF_STRING | 
                 (Configuration.ShowTime ? MF_CHECKED : 0),
                 6, LoadStrW(IDS_HDR_TIME));
      InsertMenuW(hMenu, 0xffffffff, MF_BYPOSITION | MF_STRING | 
                 (Configuration.ShowAttr ? MF_CHECKED : 0),
                 7, LoadStrW(IDS_HDR_ATTR));
      InsertMenu(hMenu, 0xffffffff, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
*/
        }

        // handle the hot path
        if (hit == mwhteLeftDirLine || hit == mwhteRightDirLine)
        {
            mii.String = LoadStrW(IDS_CHANGEDIRECTORY);
            mii.ID = 16;
            mii.State = 0;
            mii.ImageIndex = IDX_TB_CHANGE_DIR;
            menu.InsertItem(0xffffffff, TRUE, &mii);
            mii.ImageIndex = -1;

            menu.InsertItem(0xffffffff, TRUE, &miiSep);

            panel->DirectoryLine->GetHotTextW(HotText);
            if (!HotText.empty())
            {
                CMenuPopup* popup = new CMenuPopup();
                if (popup != NULL)
                {
                    HotPaths.FillHotPathsMenu(popup, 20, TRUE, FALSE, FALSE, FALSE, TRUE);
                    mii.SubMenu = popup;
                    mii.String = LoadStrW(IDS_SETHOTPATH);
                    mii.ID = 0;
                    mii.State = 0;
                    menu.InsertItem(0xffffffff, TRUE, &mii);
                    mii.SubMenu = NULL;

                    mii.String = LoadStrW(IDS_COPYTOCLIPBOARD);
                    mii.ID = 8;
                    mii.State = 0;
                    menu.InsertItem(0xffffffff, TRUE, &mii);

                    menu.InsertItem(0xffffffff, TRUE, &miiSep);
                }
            }
        }

        // handle hot text in the info line
        if (hit == mwhteLeftStatusLine || hit == mwhteRightStatusLine)
        {
            panel->StatusLine->GetHotTextW(HotText);
            if (!HotText.empty())
            {
                mii.String = LoadStrW(IDS_COPYTOCLIPBOARD);
                mii.ID = 9;
                mii.State = 0;
                menu.InsertItem(0xffffffff, TRUE, &mii);

                menu.InsertItem(0xffffffff, TRUE, &miiSep);
            }
        }

        mii.String = LoadStrW(IDS_DIRECTORYLINE);
        mii.ID = 11;
        mii.State = panel->DirectoryLine->HWindow != NULL ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_HEADERLINE);
        mii.ID = 12;
        mii.State = (panel->GetViewMode() == vmDetailed ? 0 : (MENU_STATE_GRAYED)) |
                    (panel->GetViewMode() == vmDetailed && panel->HeaderLineVisible ? MENU_STATE_CHECKED : 0);
        menu.InsertItem(0xffffffff, TRUE, &mii);

        mii.String = LoadStrW(IDS_INFORMATIONLINE);
        mii.ID = 13;
        mii.State = panel->StatusLine->HWindow != NULL ? MENU_STATE_CHECKED : 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);

        menu.InsertItem(0xffffffff, TRUE, &miiSep);

        mii.String = LoadStrW(IDS_CUSTOMIZEPANEL);
        mii.ID = 15;
        mii.State = 0;
        menu.InsertItem(0xffffffff, TRUE, &mii);
    }

    // open the menu
    int cmd = menu.Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON,
                         xPos, yPos, HWindow, NULL);
    if (cmd == 0)
        return;

    // evaluate the result
    if (hit == mwhteSplitLine)
    {
        SplitPosition = (double)cmd / 10;
        LayoutWindows();
        return;
    }

    if (mainClass)
    {
        int cm = 0;
        switch (cmd)
        {
        case 1:
            cm = CM_TOGGLETOPTOOLBAR;
            break;
        case 2:
            cm = CM_TOGGLEUSERMENUTOOLBAR;
            break;
        case 3:
            cm = CM_TOGGLEDRIVEBAR;
            break;
        case 4:
            cm = CM_TOGGLEDRIVEBAR2;
            break;
        case 5:
            cm = CM_TOGGLEEDITLINE;
            break;
        case 6:
            cm = CM_TOGGLEBOTTOMTOOLBAR;
            break;
        case 8:
            cm = CM_TOGGLE_UMLABELS;
            break;
        case 9:
            cm = CM_TOGGLE_GRIPS;
            break;
        case 10:
            cm = CM_TOGGLEMIDDLETOOLBAR;
            break;
        case 11:
            cm = CM_TOGGLEHOTPATHSBAR;
            break;
        case 12:
            cm = CM_TOGGLEPLUGINSBAR;
            break;
        }
        if (cm != 0)
        {
            if (!sally::commands::PostMainActionCommand(HWindow, cm))
                PostMessage(HWindow, WM_COMMAND, MAKEWPARAM(cm, 0), 0);
            return;
        }
        if (cmd == 7)
        {
            switch (hit)
            {
            case mwhteTopToolbar:
            {
                PostMessage(MainWindow->HWindow, WM_COMMAND, CM_CUSTOMIZETOP, 0);
                break;
            }

            case mwhtePluginsBar:
            {
                PostMessage(MainWindow->HWindow, WM_COMMAND, CM_CUSTOMIZEPLUGINS, 0);
                break;
            }

            case mwhteMiddleToolbar:
            {
                PostMessage(MainWindow->HWindow, WM_COMMAND, CM_CUSTOMIZEMIDDLE, 0);
                break;
            }

            case mwhteUMToolbar:
            {
                // open the UserMenu page and edit the given index
                PostMessage(HWindow, WM_USER_CONFIGURATION, 2, 0);
                break;
            }

            case mwhteHPToolbar:
            {
                // open the HotPaths page
                PostMessage(HWindow, WM_USER_CONFIGURATION, 1, -1);
                break;
            }
            }
            return;
        }
    }

    if (panelClass)
    {
        CFilesWindow* panel = leftPanel ? LeftPanel : RightPanel;
        int cm = 0;
        switch (cmd)
        {
        case 1:
        {
            CColumn* column = &panel->Columns[HeaderLineItem];
            if (column->ID != COLUMN_ID_CUSTOM)
            {
                CColumnConfig* colCfg = &panel->ViewTemplate->Columns[column->ID - 1];
                if (leftPanel)
                    colCfg->LeftFixedWidth = column->FixedWidth ? 0 : 1;
                else
                    colCfg->RightFixedWidth = column->FixedWidth ? 0 : 1;
                if (column->ID == COLUMN_ID_NAME)
                {
                    if (leftPanel)
                    {
                        if (colCfg->LeftFixedWidth)
                            colCfg->LeftWidth = panel->GetResidualColumnWidth();
                        else
                            panel->ViewTemplate->LeftSmartMode = FALSE;
                    }
                    else
                    {
                        if (colCfg->RightFixedWidth)
                            colCfg->RightWidth = panel->GetResidualColumnWidth();
                        else
                            panel->ViewTemplate->RightSmartMode = FALSE;
                    }
                }
                else
                {
                    if (leftPanel)
                        colCfg->LeftWidth = column->Width;
                    else
                        colCfg->RightWidth = column->Width;
                }
            }
            else
            {
                if (panel->PluginData.NotEmpty()) // "always true"
                    panel->PluginData.ColumnFixedWidthShouldChange(leftPanel, column, column->FixedWidth ? 0 : 1);
            }
            // user changed something in the view configuration - let�s rebuild the columns
            if (leftPanel)
                LeftPanel->SelectViewTemplate(LeftPanel->GetViewTemplateIndex(), TRUE, FALSE);
            else
                RightPanel->SelectViewTemplate(RightPanel->GetViewTemplateIndex(), TRUE, FALSE);
            break;
        }

        case 2:
        {
            PostMessage(HWindow, WM_USER_CONFIGURATION, 4,
                        (leftPanel ? LeftPanel : RightPanel)->GetViewTemplateIndex());
            break;
        }

            /*
      case 2: Configuration.ShowExtension = !Configuration.ShowExtension; break;
      case 3: Configuration.ShowDosName = !Configuration.ShowDosName; break;
      case 4: Configuration.ShowSize = !Configuration.ShowSize; break;
      case 5: Configuration.ShowDate = !Configuration.ShowDate; break;
      case 6: Configuration.ShowTime = !Configuration.ShowTime; break;
      case 7: Configuration.ShowAttr = !Configuration.ShowAttr; break;
*/
        case 8:
        {
            CopyTextToClipboardW(HotText.c_str());
            panel->DirectoryLine->FlashText(TRUE);
        }
        break;
        case 9:
        {
            CopyTextToClipboardW(HotText.c_str());
            panel->StatusLine->FlashText(TRUE);
        }
        break;
        case 11:
            cm = leftPanel ? CM_LEFTDIRLINE : CM_RIGHTDIRLINE;
            break;
        case 12:
            cm = leftPanel ? CM_LEFTHEADER : CM_RIGHTHEADER;
            break;
        case 13:
            cm = leftPanel ? CM_LEFTSTATUS : CM_RIGHTSTATUS;
            break;
        case 15:
            cm = leftPanel ? CM_CUSTOMIZELEFT : CM_CUSTOMIZERIGHT;
            break;
        case 16:
            cm = leftPanel ? CM_LEFT_CHANGEDIR : CM_RIGHT_CHANGEDIR;
            break;
        case 17:
            cm = leftPanel ? CM_LEFT_SMARTMODE : CM_RIGHT_SMARTMODE;
            break;
        }

        // catch hot paths
        if (cmd >= 20 && cmd < 50)
        {
            SetUnescapedHotPath(cmd - 20, HotText.c_str());
            if (!Configuration.HotPathAutoConfig)
                panel->DirectoryLine->FlashText(TRUE);
        }

        if (cm != 0)
        {
            if (!sally::commands::PostMainActionCommand(HWindow, cm))
                PostMessage(HWindow, WM_COMMAND, MAKEWPARAM(cm, 0), 0);
            return;
        }
    }
}

static DWORD CheckerViewMode = 0xFFFFFFFF;
static DWORD CheckerLeftViewMode = 0xFFFFFFFF;
static DWORD CheckerRightViewMode = 0xFFFFFFFF;
static DWORD CheckerSortType = 0xFFFFFFFF;
static DWORD CheckerLeftSortType = 0xFFFFFFFF;
static DWORD CheckerRightSortType = 0xFFFFFFFF;
static BOOL CheckerHelpMode = 0xFFFFFFFF;
static BOOL CheckerSmartMode = 0xFFFFFFFF;
static BOOL CheckerLeftSmartMode = 0xFFFFFFFF;
static BOOL CheckerRightSmartMode = 0xFFFFFFFF;

void CMainWindow_RefreshCommandStates(CMainWindow* obj)
{
    IdleRefreshStates = FALSE; // clear the control variable

    //---  obtain state values for enabling
    BOOL file = FALSE;                               // cursor on a file
    BOOL subDir = FALSE;                             // cursor on a subdirectory
    BOOL files = FALSE;                              // cursor on a file or directory or a selection
    BOOL linkOnDisk = FALSE;                         // disks only: cursor on a link (file or directory with FILE_ATTRIBUTE_REPARSE_POINT attribute)
    BOOL containsFile = FALSE;                       // cursor (or selection) contains files
    BOOL containsDir = FALSE;                        // cursor (or selection) only on directories
    BOOL compress = FALSE;                           // supports file-based compression?
    BOOL encrypt = FALSE;                            // supports file-based encryption?
    BOOL acls = FALSE;                               // supports ACLs? (NTFS disks)
    BOOL archive = FALSE;                            // is the panel an archive?
    BOOL targetArchive = FALSE;                      // is the other panel an archive?
    BOOL archiveEdit = FALSE;                        // is the panel an editable archive?
    BOOL upDir = FALSE;                              // presence of ".."
    BOOL leftUpDir = FALSE;                          // parent navigation available
    BOOL rightUpDir = FALSE;                         // parent navigation available
    BOOL rootDir = FALSE;                            // TRUE = we are not yet at root
    BOOL leftRootDir = FALSE;                        // TRUE = we are not yet at root
    BOOL rightRootDir = FALSE;                       // TRUE = we are not yet at root
    BOOL hasForward = FALSE;                         // forward possible (path history)
    BOOL hasBackward = FALSE;                        // backward possible (path history)
    BOOL leftHasForward = FALSE;                     // forward possible in left panel (path history)
    BOOL leftHasBackward = FALSE;                    // backward possible in left panel (path history)
    BOOL rightHasForward = FALSE;                    // forward possible in right panel (path history)
    BOOL rightHasBackward = FALSE;                   // backward possible in right panel (path history)
    BOOL pasteFiles = EnablerPasteFiles;             // is Edit/Paste allowed? (cut or copied files)
    BOOL pastePath = EnablerPastePath;               // is Edit/Paste allowed? (path text)
    BOOL pasteLinks = EnablerPasteLinks;             // is Edit/Paste Shortcuts allowed? (copied files)
    BOOL pasteSimpleFiles = EnablerPasteSimpleFiles; // are clipboard files/directories from a single path? (allows Paste into archive or FS)
    DWORD pasteDefEffect = EnablerPasteDefEffect;    // what is the default paste effect, can be a combination of DROPEFFECT_COPY+DROPEFFECT_MOVE (Copy or Cut?)
    BOOL pasteFilesToArcOrFS = FALSE;                // can we paste files into archive/FS in the active panel?
    BOOL onDisk = FALSE;                             // is the panel on a disk?
    BOOL customizeLeftView = FALSE;                  // can columns be configured for the left panel?
    BOOL customizeRightView = FALSE;                 // can columns be configured for the right panel?
    BOOL validPluginFS = FALSE;                      // is the panel a FS with an initialized PluginFS interface?
    DWORD viewMode = 0;                              // panel display mode (tree/brief/detailed/...)
    DWORD leftViewMode = 0;
    DWORD rightViewMode = 0;
    DWORD sortType = 0;
    DWORD leftSortType = 0;
    DWORD rightSortType = 0;
    BOOL existPrevSel = FALSE;
    BOOL existNextSel = FALSE;

    BOOL dirHistory = FALSE; // is there a directory available in directory history?
    BOOL smartMode = FALSE;
    BOOL leftSmartMode = FALSE;
    BOOL rightSmartMode = FALSE;

    int selCount = 0;
    int unselCount = 0;

    CFilesWindow* activePanel = obj->GetActivePanel();
    CFilesWindow* nonActivePanel = obj->GetNonActivePanel();
    if (activePanel != NULL && nonActivePanel != NULL && obj->LeftPanel != NULL && obj->RightPanel != NULL)
    {
        hasForward = activePanel->PathHistory->HasForward();
        hasBackward = activePanel->PathHistory->HasBackward();
        leftHasForward = obj->LeftPanel->PathHistory->HasForward();
        leftHasBackward = obj->LeftPanel->PathHistory->HasBackward();
        rightHasForward = obj->RightPanel->PathHistory->HasForward();
        rightHasBackward = obj->RightPanel->PathHistory->HasBackward();
        compress = activePanel->FileBasedCompression;
        acls = activePanel->SupportACLS;
        encrypt = activePanel->FileBasedEncryption;
        archive = activePanel->Is(ptZIPArchive);
        targetArchive = nonActivePanel->Is(ptZIPArchive);
        selCount = activePanel->GetSelCount();
        onDisk = activePanel->Is(ptDisk);
        dirHistory = obj->DirHistory->HasPaths();
        sortType = activePanel->SortType;
        leftSortType = obj->LeftPanel->SortType;
        rightSortType = obj->RightPanel->SortType;
        validPluginFS = activePanel->Is(ptPluginFS) && activePanel->GetPluginFS()->NotEmpty();
        smartMode = obj->GetSmartColumnMode(activePanel);
        leftSmartMode = obj->GetSmartColumnMode(obj->LeftPanel);
        rightSmartMode = obj->GetSmartColumnMode(obj->RightPanel);

        if (archive)
        {
            int format = PackerFormatConfig.PackIsArchive(activePanel->GetZIPArchive());
            if (format != 0) // we found a supported archive
            {
                archiveEdit = PackerFormatConfig.GetUsePacker(format - 1); // does it have an edit?
            }
        }

        upDir = (activePanel->Dirs->Count != 0 &&
                 wcscmp(activePanel->Dirs->At(0).Name, L"..") == 0);
        // Navigation capability is independent of the visible ".." row in
        // Files companions. Keep upDir above as row presence for item counts.
        leftUpDir = obj->LeftPanel->CanNavigateToParent();
        rightUpDir = obj->RightPanel->CanNavigateToParent();
        if (!leftUpDir)
            leftRootDir = FALSE; // we are already at root (no up-dir exists)
        else
            leftRootDir = TRUE; //!obj->LeftPanel->Is(ptDisk) || !IsUNCRootPath(obj->LeftPanel->GetPathW());
        if (!rightUpDir)
            rightRootDir = FALSE; // we are already at root (no up-dir exists)
        else
            rightRootDir = TRUE; //!obj->RightPanel->Is(ptDisk) || !IsUNCRootPath(obj->RightPanel->GetPathW());
        rootDir = activePanel == obj->LeftPanel ? leftRootDir : rightRootDir;

        unselCount = activePanel->Dirs->Count + activePanel->Files->Count - selCount;
        if (upDir)
            unselCount--; // do not count up-dir as an unselected directory

        viewMode = activePanel->GetViewTemplateIndex();
        leftViewMode = obj->LeftPanel->GetViewTemplateIndex();
        rightViewMode = obj->RightPanel->GetViewTemplateIndex();

        customizeLeftView = obj->LeftPanel->GetViewMode() == vmDetailed;
        customizeRightView = obj->RightPanel->GetViewMode() == vmDetailed;

        int caret = activePanel->GetCaretIndex();
        if (caret >= 0)
        {
            if (caret == 0)
            {
                if (!upDir)
                    files = (activePanel->Dirs->Count + activePanel->Files->Count > 0);
                else
                {
                    int count = activePanel->GetSelCount();
                    if (count == 1)
                    {
                        files = (activePanel->GetSel(0) == FALSE);
                    }
                    else
                        files = (count > 0);
                }
            }
            else
                files = TRUE;
            file = files && caret >= activePanel->Dirs->Count;
            subDir = files && caret < activePanel->Dirs->Count && (caret != 0 || !upDir);

            containsFile = activePanel->SelectionContainsFile();
            containsDir = activePanel->SelectionContainsDirectory();

            int dummyIndex;
            existPrevSel = activePanel->SelectFindNext(caret, FALSE, TRUE, dummyIndex);
            existNextSel = activePanel->SelectFindNext(caret, TRUE, TRUE, dummyIndex);

            if (onDisk && (file || subDir))
            {
                if (caret < activePanel->Dirs->Count)
                    linkOnDisk = (activePanel->Dirs->At(caret).Attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
                else
                    linkOnDisk = (activePanel->Files->At(caret - activePanel->Dirs->Count).Attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            }
        }

        if (IdleCheckClipboard)
        {
            IdleCheckClipboard = FALSE; // clear the control variable
            pasteFiles = activePanel->ClipboardPaste(FALSE, TRUE);
            pastePath = activePanel->IsTextOnClipboard();
            pasteLinks = activePanel->ClipboardPasteLinks(TRUE);
            pasteSimpleFiles = activePanel->ClipboardPasteToArcOrFS(TRUE, &pasteDefEffect);
        }

        // compute the value of pasteFilesToArcOrFS
        if (pasteSimpleFiles)
        {
            if (archiveEdit)
                pasteFilesToArcOrFS = (pasteDefEffect & (DROPEFFECT_COPY | DROPEFFECT_MOVE)) != 0;
            else
            {
                if (validPluginFS)
                {
                    if ((pasteDefEffect & DROPEFFECT_COPY) &&
                            activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_COPYFROMDISKTOFS) ||
                        (pasteDefEffect & DROPEFFECT_MOVE) &&
                            activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_MOVEFROMDISKTOFS))
                    {
                        pasteFilesToArcOrFS = TRUE;
                    }
                }
            }
        }
    }

    if (activePanel && activePanel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree)
    {
        files = file = subDir = containsFile = containsDir = existPrevSel = existNextSel = FALSE;
        selCount = unselCount = 0;
    }

    const bool treePresentation = activePanel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree;
    if (treePresentation && obj->FolderTrees)
    {
        const auto path = obj->FolderTrees->ActionFolderPath(activePanel);
        files = subDir = containsDir = !path.empty();
        file = containsFile = FALSE;
        linkOnDisk = !path.empty() && (SalLPGetFileAttributes(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        selCount = unselCount = 0;
        existPrevSel = existNextSel = FALSE;
    }

    if (obj->FolderTrees && obj->FolderTrees->HasErrorView(activePanel))
    {
        files = file = subDir = containsFile = containsDir = existPrevSel = existNextSel = linkOnDisk = FALSE;
        onDisk = archive = archiveEdit = validPluginFS = FALSE;
        pasteFiles = pasteLinks = pasteSimpleFiles = pasteFilesToArcOrFS = FALSE;
        selCount = unselCount = 0;
    }

    const bool treeRoot = treePresentation && obj->FolderTrees &&
        obj->FolderTrees->ActionFolderPath(activePanel) == sally::tree::Root(obj->FolderTrees->ActionFolderPath(activePanel));
    // transfer results to global variables
    // if any of them changes, obj->IdleStatesChanged variable will be set
    obj->CheckAndSet(&EnablerUpDir, rootDir);
    obj->CheckAndSet(&EnablerRootDir, rootDir);
    obj->CheckAndSet(&EnablerForward, hasForward);
    obj->CheckAndSet(&EnablerBackward, hasBackward);
    obj->CheckAndSet(&EnablerFiles, files);
    obj->CheckAndSet(&EnablerFileOnDisk, file && onDisk);
    obj->CheckAndSet(&EnablerFileOrDirLinkOnDisk, (file || linkOnDisk) && onDisk);
    obj->CheckAndSet(&EnablerFileOnDiskOrArchive, file && (onDisk || archive));
    obj->CheckAndSet(&EnablerFilesOnDisk, !treeRoot && onDisk && files);
    obj->CheckAndSet(&EnablerFilesOnDiskOrArchive, !treeRoot && (onDisk || archive) && files);
    obj->CheckAndSet(&EnablerOccupiedSpace, (onDisk || archive && (activePanel->ValidFileData & VALID_DATA_SIZE)) && files);
    obj->CheckAndSet(&EnablerFilesOnDiskCompress, !treeRoot && onDisk && compress && files);
    obj->CheckAndSet(&EnablerFilesOnDiskEncrypt, !treeRoot && onDisk && encrypt && files);
    obj->CheckAndSet(&EnablerFileDir, (file || subDir));
    obj->CheckAndSet(&EnablerFileDirANDSelected, (file || subDir) && selCount > 0);
    obj->CheckAndSet(&EnablerOnDisk, onDisk);
    obj->CheckAndSet(&EnablerCompareDirectories,
        obj->LeftPanel->Tabs.ActiveTab().Role != sally::tabs::TabRole::Tree &&
        obj->RightPanel->Tabs.ActiveTab().Role != sally::tabs::TabRole::Tree &&
        !(obj->FolderTrees && (obj->FolderTrees->HasErrorView(obj->LeftPanel) || obj->FolderTrees->HasErrorView(obj->RightPanel))));
    obj->CheckAndSet(&EnablerCalcDirSizes, !treePresentation && (onDisk || archive && (activePanel->ValidFileData & VALID_DATA_SIZE)));
    obj->CheckAndSet(&EnablerPasteFiles, pasteFiles);                   // store clipboard state for the next call to RefreshCommandStates()
    obj->CheckAndSet(&EnablerPastePath, pastePath);                     // store clipboard state for the next call to RefreshCommandStates()
    obj->CheckAndSet(&EnablerPasteLinks, pasteLinks);                   // store clipboard state for the next call to RefreshCommandStates()
    obj->CheckAndSet(&EnablerPasteSimpleFiles, pasteSimpleFiles);       // store clipboard state for the next call to RefreshCommandStates()
    obj->CheckAndSet(&EnablerPasteDefEffect, pasteDefEffect);           // store clipboard state for the next call to RefreshCommandStates()
    obj->CheckAndSet(&EnablerPasteFilesToArcOrFS, pasteFilesToArcOrFS); // store state distinguishing "Paste" and "Paste (Change Directory)"
    obj->CheckAndSet(&EnablerPaste, (onDisk && pasteFiles || pasteFilesToArcOrFS || pastePath));
    obj->CheckAndSet(&EnablerPasteLinksOnDisk, onDisk && pasteLinks);
    obj->CheckAndSet(&EnablerSelected, selCount > 0);
    obj->CheckAndSet(&EnablerUnselected, unselCount > 0);
    obj->CheckAndSet(&EnablerHiddenNames, activePanel->HiddenNames.GetCount() > 0);
    obj->CheckAndSet(&EnablerSelectionStored, activePanel->OldSelection.GetCount() > 0);
    obj->CheckAndSet(&EnablerGlobalSelStored, (GlobalSelection.GetCount() > 0 || pastePath));
    obj->CheckAndSet(&EnablerSelGotoPrev, existPrevSel);
    obj->CheckAndSet(&EnablerSelGotoNext, existNextSel);
    obj->CheckAndSet(&EnablerLeftUpDir, leftUpDir);
    obj->CheckAndSet(&EnablerRightUpDir, rightUpDir);
    obj->CheckAndSet(&EnablerLeftRootDir, leftRootDir);
    obj->CheckAndSet(&EnablerRightRootDir, rightRootDir);
    obj->CheckAndSet(&EnablerLeftForward, leftHasForward);
    obj->CheckAndSet(&EnablerRightForward, rightHasForward);
    obj->CheckAndSet(&EnablerLeftBackward, leftHasBackward);
    obj->CheckAndSet(&EnablerRightBackward, rightHasBackward);
    obj->CheckAndSet(&EnablerFileHistory, obj->FileHistory->HasItem());
    obj->CheckAndSet(&EnablerDirHistory, dirHistory);
    obj->CheckAndSet(&EnablerCustomizeLeftView, customizeLeftView);
    obj->CheckAndSet(&EnablerCustomizeRightView, customizeRightView);
    obj->CheckAndSet(&EnablerDriveInfo, (onDisk || archive ||
                                         validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_SHOWINFO)));
    obj->CheckAndSet(&EnablerQuickRename, !treeRoot && (file || subDir) &&
                                              (onDisk ||
                                               validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_QUICKRENAME)));
    obj->CheckAndSet(&EnablerCreateDir, (onDisk ||
                                         validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_CREATEDIR)));
    obj->CheckAndSet(&EnablerViewFile, file &&
                                           (onDisk || archive ||
                                            validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_VIEWFILE)));
    obj->CheckAndSet(&EnablerFilesDelete, !treeRoot && files &&
                                              (onDisk || archiveEdit ||
                                               validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_DELETE)));
    obj->CheckAndSet(&EnablerFilesCopy, !treeRoot && files &&
                                            (onDisk || archive ||
                                             validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_COPYFROMFS)));
    obj->CheckAndSet(&EnablerFilesMove, !treeRoot && files &&
                                            (onDisk ||
                                             validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_MOVEFROMFS)));
    obj->CheckAndSet(&EnablerChangeAttrs, !treeRoot && files &&
                                              (onDisk ||
                                               validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_CHANGEATTRS)));
    obj->CheckAndSet(&EnablerShowProperties, files &&
                                                 (onDisk ||
                                                  validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_SHOWPROPERTIES)));
    obj->CheckAndSet(&EnablerItemsContextMenu, files &&
                                                   (onDisk ||
                                                    validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_CONTEXTMENU)));
    obj->CheckAndSet(&EnablerOpenActiveFolder, (onDisk ||
                                                validPluginFS && activePanel->GetPluginFS()->IsServiceSupported(FS_SERVICE_OPENACTIVEFOLDER)));
    obj->CheckAndSet(&EnablerPermissions, onDisk && files && acls &&
                                              ((containsFile && !containsDir) || (!containsFile && containsDir)));

    if (obj->IdleStatesChanged || IdleForceRefresh)
    {
        // if any variables changed or the cache was cleared
        // via IdleForceRefresh, let visible toolbars fetch new data
        if (obj->TopToolBar != NULL && obj->TopToolBar->HWindow != NULL)
            obj->TopToolBar->UpdateItemsState();
        if (obj->MiddleToolBar != NULL && obj->MiddleToolBar->HWindow != NULL)
            obj->MiddleToolBar->UpdateItemsState();
        if (obj->LeftPanel->DirectoryLine->ToolBar != NULL &&
            obj->LeftPanel->DirectoryLine->ToolBar->HWindow != NULL)
            obj->LeftPanel->DirectoryLine->ToolBar->UpdateItemsState();
        if (obj->RightPanel->DirectoryLine->ToolBar != NULL &&
            obj->RightPanel->DirectoryLine->ToolBar->HWindow != NULL)
            obj->RightPanel->DirectoryLine->ToolBar->UpdateItemsState();
        if (obj->BottomToolBar != NULL && obj->BottomToolBar->HWindow != NULL)
            obj->BottomToolBar->UpdateItemsState();
        if (obj->UMToolBar != NULL && obj->UMToolBar->HWindow != NULL)
            obj->UMToolBar->UpdateItemsState();
    }

    CToolBar* topToolbar = obj->TopToolBar;
    CToolBar* midToolbar = obj->MiddleToolBar;
    if (obj->HelpMode != CheckerHelpMode || IdleForceRefresh)
    {
        CheckerHelpMode = obj->HelpMode;
        if (topToolbar != NULL && topToolbar->HWindow != NULL)
            topToolbar->CheckItem(CM_HELP_CONTEXT, FALSE, obj->HelpMode == HELP_ACTIVE);
        if (midToolbar != NULL && midToolbar->HWindow != NULL)
            midToolbar->CheckItem(CM_HELP_CONTEXT, FALSE, obj->HelpMode == HELP_ACTIVE);
    }
    if (viewMode != CheckerViewMode || IdleForceRefresh)
    {
        CheckerViewMode = viewMode;
        if (topToolbar != NULL && topToolbar->HWindow != NULL)
        {
            topToolbar->CheckItem(CM_ACTIVEMODE_2, FALSE, CheckerViewMode == 1);
            topToolbar->CheckItem(CM_ACTIVEMODE_3, FALSE, CheckerViewMode == 2);
        }
        if (midToolbar != NULL && midToolbar->HWindow != NULL)
        {
            midToolbar->CheckItem(CM_ACTIVEMODE_2, FALSE, CheckerViewMode == 1);
            midToolbar->CheckItem(CM_ACTIVEMODE_3, FALSE, CheckerViewMode == 2);
        }
    }
    if (sortType != CheckerSortType || IdleForceRefresh)
    {
        CheckerSortType = sortType;
        if (topToolbar != NULL && topToolbar->HWindow != NULL)
        {
            topToolbar->CheckItem(CM_ACTIVENAME, FALSE, CheckerSortType == stName);
            topToolbar->CheckItem(CM_ACTIVEEXT, FALSE, CheckerSortType == stExtension);
            topToolbar->CheckItem(CM_ACTIVETIME, FALSE, CheckerSortType == stTime);
            topToolbar->CheckItem(CM_ACTIVESIZE, FALSE, CheckerSortType == stSize);
        }
        if (midToolbar != NULL && midToolbar->HWindow != NULL)
        {
            midToolbar->CheckItem(CM_ACTIVENAME, FALSE, CheckerSortType == stName);
            midToolbar->CheckItem(CM_ACTIVEEXT, FALSE, CheckerSortType == stExtension);
            midToolbar->CheckItem(CM_ACTIVETIME, FALSE, CheckerSortType == stTime);
            midToolbar->CheckItem(CM_ACTIVESIZE, FALSE, CheckerSortType == stSize);
        }
    }
    if (smartMode != CheckerSmartMode || IdleForceRefresh)
    {
        CheckerSmartMode = smartMode;
        if (topToolbar != NULL && topToolbar->HWindow != NULL)
        {
            topToolbar->CheckItem(CM_ACTIVE_SMARTMODE, FALSE, CheckerSmartMode == TRUE);
        }
        if (midToolbar != NULL && midToolbar->HWindow != NULL)
        {
            midToolbar->CheckItem(CM_ACTIVE_SMARTMODE, FALSE, CheckerSmartMode == TRUE);
        }
    }

    CToolBar* toolbar = obj->LeftPanel->DirectoryLine->ToolBar;
    if (toolbar != NULL && toolbar->HWindow != NULL)
    {
        if (leftViewMode != CheckerLeftViewMode || IdleForceRefresh)
        {
            CheckerLeftViewMode = leftViewMode;
            toolbar->CheckItem(CM_LEFTMODE_2, FALSE, CheckerLeftViewMode == 1);
            toolbar->CheckItem(CM_LEFTMODE_3, FALSE, CheckerLeftViewMode == 2);
        }

        if (leftSortType != CheckerLeftSortType || IdleForceRefresh)
        {
            CheckerLeftSortType = leftSortType;
            toolbar->CheckItem(CM_LEFTNAME, FALSE, CheckerLeftSortType == stName);
            toolbar->CheckItem(CM_LEFTEXT, FALSE, CheckerLeftSortType == stExtension);
            toolbar->CheckItem(CM_LEFTTIME, FALSE, CheckerLeftSortType == stTime);
            toolbar->CheckItem(CM_LEFTSIZE, FALSE, CheckerLeftSortType == stSize);
        }

        if (leftSmartMode != CheckerLeftSmartMode || IdleForceRefresh)
        {
            CheckerLeftSmartMode = leftSmartMode;
            toolbar->CheckItem(CM_LEFT_SMARTMODE, FALSE, CheckerLeftSmartMode == TRUE);
        }
    }

    toolbar = obj->RightPanel->DirectoryLine->ToolBar;
    if (toolbar != NULL && toolbar->HWindow != NULL)
    {
        if (rightViewMode != CheckerRightViewMode || IdleForceRefresh)
        {
            CheckerRightViewMode = rightViewMode;
            toolbar->CheckItem(CM_RIGHTMODE_2, FALSE, CheckerRightViewMode == 1);
            toolbar->CheckItem(CM_RIGHTMODE_3, FALSE, CheckerRightViewMode == 2);
        }

        if (rightSortType != CheckerRightSortType || IdleForceRefresh)
        {
            CheckerRightSortType = rightSortType;
            toolbar->CheckItem(CM_RIGHTNAME, FALSE, CheckerRightSortType == stName);
            toolbar->CheckItem(CM_RIGHTEXT, FALSE, CheckerRightSortType == stExtension);
            toolbar->CheckItem(CM_RIGHTTIME, FALSE, CheckerRightSortType == stTime);
            toolbar->CheckItem(CM_RIGHTSIZE, FALSE, CheckerRightSortType == stSize);
        }

        if (rightSmartMode != CheckerRightSmartMode || IdleForceRefresh)
        {
            CheckerRightSmartMode = rightSmartMode;
            toolbar->CheckItem(CM_RIGHT_SMARTMODE, FALSE, CheckerRightSmartMode == TRUE);
        }
    }
    obj->IdleStatesChanged = FALSE;
    IdleForceRefresh = FALSE;
}

void CMainWindow::RefreshCommandStates()
{
    CMainWindow_RefreshCommandStates(this); // this hack exists because we can't obtain the object's method address (as a plain function we can)
}

void CMainWindow::OnEnterIdle()
{
    CALL_STACK_MESSAGE3("CMainWindow::OnEnterIdle(R:%d, C:%d)", IdleRefreshStates, IdleCheckClipboard);

    if (DisableIdleProcessing)
        return;

    // the main window is surely fully started now, otherwise idle wouldn't occur
    FirstActivateApp = FALSE;

    // check if someone requested a state update
    if (IdleRefreshStates)
    {
        RefreshCommandStates();
        // The focus or the path changed, which may change the commands the bar shows
        if (UMToolBar != NULL)
            UMToolBar->RefreshForContext(GetUserMenuContext());
    }

    // update plugin bar and drives bar if needed
    if (!SalamanderBusy && PluginsStatesChanged)
    {
        if (PluginsBar != NULL && PluginsBar->HWindow != NULL)
            PluginsBar->CreatePluginButtons();

        CDriveBar* copyDrivesListFrom = NULL;
        if (DriveBar != NULL && DriveBar->HWindow != NULL)
        {
            DriveBar->RebuildDrives(DriveBar); // no need for slow drive enumeration
            copyDrivesListFrom = DriveBar;
        }
        if (DriveBar2 != NULL && DriveBar2->HWindow != NULL)
            DriveBar2->RebuildDrives(copyDrivesListFrom);

        PluginsStatesChanged = FALSE;
    }

    // make sure the bottom toolbar reflects the current state (if it doesn't already)
    UpdateBottomToolBar();

    // if panels scrolled or resized, store the new array of visible items
    if (LeftPanel != NULL)
        LeftPanel->RefreshVisibleItemsArray();
    if (RightPanel != NULL)
        RightPanel->RefreshVisibleItemsArray();
}

void CMainWindow::OnColorsChanged(BOOL reloadUMIcons)
{
    // screen colors or color depth changed; new imagelists have been created
    // for the toolbars and must be attached to the controls that use them

    // top toolbar
    if (TopToolBar != NULL)
    {
        TopToolBar->SetImageList(HGrayToolBarImageList);
        TopToolBar->SetHotImageList(HHotToolBarImageList);
        TopToolBar->OnColorsChanged();
    }

    // middle toolbar
    if (MiddleToolBar != NULL)
    {
        MiddleToolBar->SetImageList(HGrayToolBarImageList);
        MiddleToolBar->SetHotImageList(HHotToolBarImageList);
        MiddleToolBar->OnColorsChanged();
    }

    // plugin bar
    if (PluginsBar != NULL)
    {
        PluginsBar->OnColorsChanged();
    }

    // user menu toolbar
    if (UMToolBar != NULL)
    {
        UMToolBar->OnColorsChanged(); // new CacheBitmap
        if (reloadUMIcons)
        {
            CUserMenuIconDataArr* bkgndReaderData = new CUserMenuIconDataArr();
            // Theoretically, the user menu might be open in Find and WM_COLORCHANGE could arrive,
            // which would trash the icons under its feet. In practice, this should not happen, so we'll ignore it.
            // If solved later: also handle the case where the configuration dialog is open and colors change;
            // after closing the dialog with OK (new user menu version) the icons must be reloaded
            for (int i = 0; i < UserMenuItems->Count; i++)
                UserMenuItems->At(i)->GetIconHandle(bkgndReaderData, FALSE);
            UserMenuIconBkgndReader.StartBkgndReadingIcons(bkgndReaderData); // NOTE: releases 'bkgndReaderData'
        }
        UMToolBar->CreateButtons(); // group icon handle changed
    }
    // Find owns independent icon copies. Revoke old snapshots immediately,
    // including group-only updates and a failed background reader startup.
    MarkUserMenuChanged();

    // hot path bar
    if (HPToolBar != NULL)
    {
        HPToolBar->OnColorsChanged(); // new CacheBitmap
        HPToolBar->CreateButtons();   // HFavoritIcon handle has changed
    }

    // drive bars
    CDriveBar* copyDrivesListFrom = NULL;
    if (DriveBar != NULL)
    {
        DriveBar->OnColorsChanged(); // new CacheBitmap
        DriveBar->RebuildDrives();   // load new icons
        copyDrivesListFrom = DriveBar;
    }
    if (DriveBar2 != NULL)
    {
        DriveBar2->OnColorsChanged();                 // new CacheBitmap
        DriveBar2->RebuildDrives(copyDrivesListFrom); // load new icons
    }

    // bottom toolbar
    if (BottomToolBar != NULL)
    {
        BottomToolBar->SetImageList(HBottomTBImageList);
        BottomToolBar->SetHotImageList(HHotBottomTBImageList);
        BottomToolBar->OnColorsChanged();
    }

    // main menu
    MainMenu.SetImageList(HGrayToolBarImageList, TRUE);
    MainMenu.SetHotImageList(HHotToolBarImageList, TRUE);
    if (MenuBar != NULL && MenuBar->HWindow != NULL)
    {
        InvalidateRect(MenuBar->HWindow, NULL, TRUE);
        UpdateWindow(MenuBar->HWindow);
    }

    // archive menu
    ArchiveMenu.SetImageList(HGrayToolBarImageList, TRUE);
    ArchiveMenu.SetHotImageList(HHotToolBarImageList, TRUE);
    ArchivePanelMenu.SetImageList(HGrayToolBarImageList, TRUE);
    ArchivePanelMenu.SetHotImageList(HHotToolBarImageList, TRUE);

    // left/right panel
    if (LeftPanel != NULL)
    {
        LeftPanel->OnColorsChanged();
    }

    if (RightPanel != NULL)
    {
        RightPanel->OnColorsChanged();
    }

    if (EditWindow != NULL && EditWindow->HWindow != NULL)
    {
        EditWindowSetDirectory();
        RedrawWindow(EditWindow->HWindow, NULL, NULL,
                     RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
    }
}

void CMainWindow::StartAnimate()
{
    //AnimateBar->Start();
}

void CMainWindow::StopAnimate()
{
    //AnimateBar->Stop();
}
