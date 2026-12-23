// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "mainwnd.h"
#include "usermenu.h"
#include "toolbar.h"
#include "common/ui/AccessibleWin32.h"
#include "common/ui/DriveBarSpec.h"
#include "shellib.h"
#include "cfgdlg.h"
#include "execute.h"
#include "drivelst.h"
#include "plugins.h"
#include "fileswnd.h"
#include "shiconov.h"

//*****************************************************************************
//
// CDriveBar
//

CDriveBar::CDriveBar(HWND hNotifyWindow, CObjectOrigin origin)
    : CToolBar(hNotifyWindow, origin)
{
    CALL_STACK_MESSAGE_NONE
    List = NULL;
    // this initialization is also in WM_DESTROY because the window is only hidden and shown
    CheckedDrive.clear();
    HDrivesIcons = NULL;
    HDrivesIconsGray = NULL;
}

CDriveBar::~CDriveBar()
{
    DestroyImageLists();
}

void CDriveBar::DestroyImageLists()
{
    if (HDrivesIcons != NULL)
    {
        ImageList_Destroy(HDrivesIcons);
        HDrivesIcons = NULL;
    }
    if (HDrivesIconsGray != NULL)
    {
        ImageList_Destroy(HDrivesIconsGray);
        HDrivesIconsGray = NULL;
    }
}

BOOL CDriveBar::CreateDriveButtons(CDriveBar* copyDrivesListFrom)
{
    CALL_STACK_MESSAGE1("CDriveBar::CreateButtons()");
    if (HWindow == NULL)
        return FALSE;

    // suppress drawing to avoid flicker of checked item (open/close plugins manager and it would flicker)
    // it also flickered on Salamander startup
    SendMessage(HWindow, WM_SETREDRAW, FALSE, 0);
    RemoveAllItems();
    SetStyle(TLB_STYLE_IMAGE | TLB_STYLE_TEXT);

    TDirectArray<CDriveData>* copyDrives = NULL;
    BOOL destroyCopyDrives = FALSE;
    DWORD copyCachedDrivesMask = 0;

    DriveType = drvtUnknow;
    DriveTypeParam = 0;
    if (List == NULL)
    {
        List = new CDrivesList(MainWindow->GetActivePanel(), L"", (CDriveTypeEnum*)&DriveType, &DriveTypeParam,
                               &PostCmd, &PostCmdParam, &FromContextMenu);
    }
    else
    {
        if (copyDrivesListFrom == this)
        {
            copyDrives = List->AllocNewDrivesAndGetCurrentDrives();
            destroyCopyDrives = TRUE;
            copyCachedDrivesMask = List->GetCachedDrivesMask();
        }
        List->DestroyData();
    }
    if (copyDrivesListFrom != NULL && copyDrivesListFrom != this &&
        copyDrivesListFrom->List != NULL)
    {
        copyDrives = copyDrivesListFrom->List->GetDrives();
        copyCachedDrivesMask = copyDrivesListFrom->List->GetCachedDrivesMask();
    }
    List->BuildData(FALSE, copyDrives, copyCachedDrivesMask, TRUE, TRUE);
    if (destroyCopyDrives)
    {
        List->DestroyDrives(copyDrives);
        delete copyDrives;
    }
    List->FillDriveBar(this, this == MainWindow->DriveBar2);
    if (MainWindow->DriveBar2->HWindow == NULL)
        SetCheckedDrive(MainWindow->GetActivePanel(), TRUE);
    else
    {
        CFilesWindow* panel = this == MainWindow->DriveBar2 ? MainWindow->RightPanel : MainWindow->LeftPanel;
        SetCheckedDrive(panel, TRUE);
    }
    SendMessage(HWindow, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(HWindow, NULL, FALSE);

    return TRUE;
}

int CDriveBar::GetNeededHeight()
{
    CALL_STACK_MESSAGE_NONE
    // even if we hold no icon, return the correct height
    // common/ui/DriveBarSpec.h, shared with the Qt frontend
    return DriveBarNeededHeight(CToolBar::GetNeededHeight(), GetIconSizeForSystemDPI(ICONSIZE_16));
}

void CDriveBar::Execute(DWORD id)
{
    if (List != NULL)
    {
        BOOL bar2 = this == MainWindow->DriveBar2;
        int index = id - (bar2 ? CM_DRIVEBAR2_MIN : CM_DRIVEBAR_MIN);
        RECT r;
        GetItemRect(index, r);

        BOOL fromDropDown;
        if (List->ExecuteItem(index, MainWindow->HWindow, &r, &fromDropDown))
        {
            CFilesWindow* panel;
            if (MainWindow->DriveBar2->HWindow != NULL)
                panel = bar2 ? MainWindow->RightPanel : MainWindow->LeftPanel;
            else
                panel = MainWindow->GetActivePanel();

            if (DriveType != drvtPluginCmd)
                panel->TopIndexMem.Clear(); // large jump

            switch (DriveType)
            {
            case drvtMyDocuments:
            case drvtGoogleDrive:
            case drvtDropbox:
            case drvtOneDrive:    // either the button itself or selected from drop down menu
            case drvtOneDriveBus: // either the button itself or selected from drop down menu
            {
                panel->ChangePathToDrvType(HWindow, DriveType, DriveType == drvtOneDriveBus ? (const wchar_t*)DriveTypeParam : NULL);
                if (DriveType == drvtOneDriveBus)
                    free((wchar_t*)DriveTypeParam);
                if ((DriveType == drvtOneDrive || DriveType == drvtOneDriveBus) &&
                    !fromDropDown && GetOneDriveStorages() > 1)
                { // OneDrive should again be a drop down, refresh both Drive bars so the button updates
                    if (MainWindow != NULL && MainWindow->HWindow != NULL)
                        PostMessage(MainWindow->HWindow, WM_USER_DRIVES_CHANGE, 0, 0);
                }
                return;
            };

            case drvtOneDriveMenu:
                TRACE_E("CDriveBar::Execute(): unexpected drive type: drvtOneDriveMenu");
                return;

            // is it Network?
            case drvtNeighborhood:
            {
                // GetTargetDirectory's browse dialog (SHBrowseForFolder/
                // SHGetPathFromIDList, unqualified - ANSI since core never defines UNICODE)
                // best-fit-narrows the chosen server/share name before Sally ever sees it.
                // GetTargetDirectoryW already exists and is used elsewhere (sally_path_utils.cpp,
                // find_dialog_results.cpp) - apply the same precedented substitution here.
                std::wstring pathW;
                if (GetTargetDirectoryW(panel->HWindow, panel->HWindow, LoadStrW(IDS_CHANGEDRIVE),
                                        LoadStrW(IDS_CHANGEDRIVETEXT), pathW, TRUE))
                {
                    UpdateWindow(MainWindow->HWindow);
                    panel->ChangePathToDisk(panel->HWindow, pathW.c_str());
                }
                return;
            }

            case drvtRemovable:
            case drvtFixed:
            case drvtRemote:
            case drvtCDROM:
            case drvtRAMDisk:
            {
                wchar_t drive = (wchar_t)DriveTypeParam;
                panel->ChangePathToDisk(HWindow, DefaultDir[LowerCase[drive] - 'a'].c_str(), -1, NULL,
                                        NULL, TRUE, FALSE, FALSE, NULL, FALSE);
                return;
            }

            case drvtPluginCmd:
            {
                // code taken from files_window_directory_read.cpp, CFilesWindow::ChangeDrive()
                const wchar_t* dllName = (const wchar_t*)DriveTypeParam;
                CPluginData* data = Plugins.GetPluginData(dllName);
                if (data != NULL) // plug-in exists, execute the command
                    data->ExecuteChangeDriveMenuItem(panel == MainWindow->LeftPanel ? PANEL_LEFT : PANEL_RIGHT);
                return;
            }
            }
        }
    }
}

void CDriveBar::SetCheckedDrive(CFilesWindow* panel, BOOL force)
{
    BOOL isDiskOrArchive = panel->Is(ptDisk) || panel->Is(ptZIPArchive);
    if (!force && isDiskOrArchive && CheckedDrive.size() == 2 &&
        StrNICmpW(CheckedDrive.c_str(), panel->GetPathW(), 2) == 0) // cache
        return;
    if (isDiskOrArchive)
        CheckedDrive.assign(panel->GetPathW(), wcsnlen(panel->GetPathW(), 2));
    else
        CheckedDrive.clear(); // this cache does not work for FS
    DWORD index;
    if (List == NULL || !List->FindPanelPathIndex(panel, &index))
        index = -1;
    int i;
    for (i = 0; i < GetItemCount(); i++)
    {
        TLBI_ITEM_INFO2 tii;
        tii.Mask = TLBI_MASK_ID | TLBI_MASK_STYLE;
        if (GetItemInfo2(i, TRUE, &tii) && !(tii.Style & TLBI_STYLE_SEPARATOR))
        {
            DWORD indexInList = tii.ID;
            if (indexInList >= CM_DRIVEBAR_MIN && indexInList <= CM_DRIVEBAR_MAX)
                indexInList -= CM_DRIVEBAR_MIN;
            else
            {
                if (indexInList >= CM_DRIVEBAR2_MIN && indexInList <= CM_DRIVEBAR2_MAX)
                    indexInList -= CM_DRIVEBAR2_MIN;
                else
                    indexInList = -2; // should not happen
            }
            CheckItem(i, TRUE, index == indexInList);
        }
    }
}

std::wstring CDriveBar::ToolTipOf(DWORD id) const
{
    wchar_t buffer[TOOLTIP_TEXT_MAX];
    buffer[0] = 0;
    if (List != NULL)
    {
        if (id >= CM_DRIVEBAR_MIN && id <= CM_DRIVEBAR_MAX)
            List->GetDriveBarToolTip(id - CM_DRIVEBAR_MIN, buffer);
        else if (id >= CM_DRIVEBAR2_MIN && id <= CM_DRIVEBAR2_MAX)
            List->GetDriveBarToolTip(id - CM_DRIVEBAR2_MIN, buffer);
    }
    return buffer;
}

int CDriveBar::AccessibleItem(int index) const
{
    int found = -1;
    for (int i = 0; i < Items.Count; i++)
    {
        ItemFacts facts;
        if (GetItemFacts(i, facts) && !facts.separator && ++found == index)
            return i;
    }
    return -1;
}

SalAccessibleNode CDriveBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, LoadStrW(IDS_ACC_DRIVEBAR), SalAccessibleClientRect(HWindow));
}

int CDriveBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

SalAccessibleNode CDriveBar::AccessibleChild(int index) const
{
    ItemFacts facts;
    if (!GetItemFacts(AccessibleItem(index), facts))
        return SalAccessibleNode();
    // common/ui/AccessibleSpec.h: a drive by its letter, its tooltip the description; the other
    // buttons by their tooltips
    return AccessibleDriveBarButton(facts.text, ToolTipOf(facts.id), LoadStrW(IDS_ACC_PRESS), facts.checked,
                                    facts.rect);
}

bool CDriveBar::AccessibleDoDefaultAction(int index)
{
    ItemFacts facts;
    if (!GetItemFacts(AccessibleItem(index), facts) || facts.id == 0)
        return false;
    PostMessage(HNotifyWindow, WM_COMMAND, MAKEWPARAM(facts.id, 0), (LPARAM)HWindow);
    return true;
}

void CDriveBar::OnGetToolTip(LPARAM lParam)
{
    CALL_STACK_MESSAGE2("CDriveBar::OnGetToolTip(0x%IX)", lParam);
    TOOLBAR_TOOLTIP* tt = (TOOLBAR_TOOLTIP*)lParam;
    tt->Buffer[0] = 0;
    if (List != NULL)
    {
        DWORD id = tt->ID;
        if (id >= CM_DRIVEBAR_MIN && id <= CM_DRIVEBAR_MAX)
            List->GetDriveBarToolTip(id - CM_DRIVEBAR_MIN, tt->Buffer);
        else if (id >= CM_DRIVEBAR2_MIN && id <= CM_DRIVEBAR2_MAX)
            List->GetDriveBarToolTip(id - CM_DRIVEBAR2_MIN, tt->Buffer);
    }
}

void CDriveBar::RebuildDrives(CDriveBar* copyDrivesListFrom)
{
    CreateDriveButtons(copyDrivesListFrom);
}

BOOL CDriveBar::OnContextMenu()
{
    DWORD pos = GetMessagePos();
    POINT p;
    p.x = GET_X_LPARAM(pos);
    p.y = GET_Y_LPARAM(pos);
    ScreenToClient(HWindow, &p);
    int index = HitTest(p.x, p.y);
    if (List != NULL && index >= 0)
    {
        TLBI_ITEM_INFO2 tii;
        tii.Mask = TLBI_MASK_ID;
        if (GetItemInfo2(index, TRUE, &tii))
        {
            DWORD indexInList = tii.ID;
            if (indexInList >= CM_DRIVEBAR_MIN && indexInList <= CM_DRIVEBAR_MAX)
                indexInList -= CM_DRIVEBAR_MIN;
            else
            {
                if (indexInList >= CM_DRIVEBAR2_MIN && indexInList <= CM_DRIVEBAR2_MAX)
                    indexInList -= CM_DRIVEBAR2_MIN;
                else
                    return FALSE; // should not happen
            }
            CFilesWindow* panel;
            BOOL bar2 = this == MainWindow->DriveBar2;
            if (MainWindow->DriveBar2->HWindow != NULL)
                panel = bar2 ? MainWindow->RightPanel : MainWindow->LeftPanel;
            else
                panel = MainWindow->GetActivePanel();

            PostCmd = 0;
            PostCmdParam = NULL;
            FromContextMenu = FALSE;
            const wchar_t* dllName = NULL;
            List->OnContextMenu(TRUE, indexInList, panel == MainWindow->LeftPanel ? PANEL_LEFT : PANEL_RIGHT, &dllName);
            if (PostCmd != 0) // set only for drvtPluginFS and drvtPluginCmd; drvtPluginFS cannot be on Drive bar
            {
                UpdateWindow(MainWindow->HWindow);

                CPluginData* data = Plugins.GetPluginData(dllName);
                if (data != NULL) // plug-in exists, execute the command
                {                 // post-cmd from context menu of FS item
                    data->GetPluginInterfaceForFS()->ExecuteChangeDrivePostCommand(panel == MainWindow->LeftPanel ? PANEL_LEFT : PANEL_RIGHT,
                                                                                   PostCmd, PostCmdParam);
                }
            }
            return TRUE;
        }
    }
    return FALSE;
}

LRESULT
CDriveBar::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CDriveBar::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_GETOBJECT:
    {
        LRESULT accessible = 0;
        if (SalAccessibleGetObject(HWindow, wParam, lParam, this, accessible))
            return accessible;
        break;
    }

    case WM_NCDESTROY:
        SalAccessibleWindowGone(HWindow);
        break;

    case WM_DESTROY:
    {
        if (List != NULL)
        {
            List->DestroyData();
            delete List;
            List = NULL;
        }
        CheckedDrive.clear();
        break;
    }
    }
    return CToolBar::WindowProc(uMsg, wParam, lParam);
}

DWORD
CDriveBar::GetCachedDrivesMask()
{
    if (List == NULL)
        return 0;
    return List->GetCachedDrivesMask();
}

DWORD
CDriveBar::GetCachedCloudStoragesMask()
{
    if (List == NULL)
        return 0;
    return List->GetCachedCloudStoragesMask();
}
