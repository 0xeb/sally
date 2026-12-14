// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include <algorithm>
#include <cerrno>
#include <climits>

#include "ui/IPrompter.h"
#include "common/unicode/helpers.h"
#include "common/IPathService.h"
#include "common/OpenFileSelection.h"
#include "common/PanelDestination.h"
#include "common/fsutil.h" // IsTheSamePath
#include "tasklist.h"
#include "mainwnd.h"
#include "edtlbwnd.h"
#include "cfgdlg.h"
#include "dialogs.h"
#include "usermenu.h"
#include "execute.h"
#include "plugins.h"
#include "wide_commctrl.h"
#include "fileswnd.h"
#include "gui.h"
#include "menu.h"
#include "shellib.h"
#include "darkmode.h"
#include "common/PluginsVerPolicy.h"
#include "common/DialogFont.h"
#include "windows_terminal_ui.h"
#include "command_actions_keyboard.h"
#include "command_actions_native.h"
#include "command_actions_native.h"

static std::wstring LastSelectedPluginDLLName; // after reopening Plugins Manager, select the last chosen plugin

static void FillRectWithColor(HDC hDC, const RECT* rect, COLORREF color)
{
    HBRUSH hBrush = CreateSolidBrush(color);
    if (hBrush != NULL)
    {
        FillRect(hDC, rect, hBrush);
        DeleteObject(hBrush);
    }
}

//
// ****************************************************************************
// CPluginsDlg
//

// The manager renders plugin-owned UTF-16 metadata. An ANSI
// dialog would cause USER32 to project those names through CP_ACP before the
// controls receive them.
CPluginsDlg::CPluginsDlg(HWND hParent)
    : CCommonDialog(HLanguage, IDD_PLUGINS, IDD_PLUGINS, hParent, ooStandard, NULL)
{
    HListView = NULL;
    Header = NULL;
    HImageList = NULL;
    RefreshPanels = FALSE;
    DrivesBarChange = FALSE;
    FocusPlugin.clear();
    Url = NULL;
}

void CPluginsDlg::InitColumns()
{
    CALL_STACK_MESSAGE1("CPluginsDlg::InitColumns()");
    LVCOLUMNW lvc;
    int header[4] = {IDS_PLUGINS_NAME, IDS_PLUGINS_LOADED, IDS_PLUGINS_VERSION, IDS_PLUGINS_LOCATION};

    lvc.mask = LVCF_FMT | LVCF_TEXT | LVCF_SUBITEM;
    lvc.fmt = LVCFMT_LEFT;
    int i;
    for (i = 0; i < 4; i++) // create columns
    {
        lvc.pszText = LoadStrW(header[i]);
        lvc.iSubItem = i;
        ListView_InsertColumnW(HListView, i, &lvc);
        //    ListView_SetColumnWidth(HListView, i, LVSCW_AUTOSIZE_USEHEADER);   // widths will be set later in SetColumnWidths()
    }
}

void CPluginsDlg::SetColumnWidths()
{
    // set optimal widths for all columns
    int i;
    for (i = 0; i <= 3; i++)
        ListView_SetColumnWidth(HListView, i, i < 3 ? LVSCW_AUTOSIZE_USEHEADER : LVSCW_AUTOSIZE); // the last column shouldn�t stretch to fill the view; its content is wider than the header.

    // sum the widths of columns we want to show completely (everything after name, which we may shorten)
    int nameWidth = ListView_GetColumnWidth(HListView, 0);
    int otherWidths = 0 + GetSystemMetrics(SM_CXHSCROLL);
    for (i = 1; i < 4; i++)
        otherWidths += ListView_GetColumnWidth(HListView, i);

    //  SCROLLBARINFO si; // would need to be loaded dynamically, we won't bother
    //  si.cbSize = sizeof(si);
    //  GetScrollBarInfo(HListView, OBJID_VSCROLL, &si);

    RECT r;
    GetClientRect(HListView, &r);
    int lvWidth = r.right - r.left;
    if (nameWidth + otherWidths < lvWidth + 10 + 10)
    {
        // if space allows, enlarge the Loaded and Version columns by 10px (looks better)
        for (i = 1; i <= 2; i++)
            ListView_SetColumnWidth(HListView, i, ListView_GetColumnWidth(HListView, i) + 10);
        otherWidths += 10 + 10;
    }

    // the supplementary column will be the first one -- Name but only if the total width is not too large
    if (nameWidth + otherWidths < lvWidth)
        ListView_SetColumnWidth(HListView, 0, lvWidth - otherWidths);
}

void CPluginsDlg::RefreshListView(BOOL setOnly, int selIndex, const CPluginData* selectPlugin, BOOL setColumnWidths)
{
    SendMessage(HListView, WM_SETREDRAW, FALSE, 0);

    HIMAGELIST hIcons = Plugins.CreateIconsList(FALSE); // destruction is handled by the listview
    HIMAGELIST hOldIcons = ListView_SetImageList(HListView, hIcons, LVSIL_SMALL);
    if (hOldIcons != NULL)
        ImageList_Destroy(hOldIcons);

    int numOfLoaded = 0;
    Plugins.AddNamesToListView(HListView, setOnly, &numOfLoaded);

    if (Header != NULL)
    {
        const std::wstring text = FormatStrW(InstalledPluginsText.c_str(), Plugins.GetCount(), numOfLoaded);
        SendMessage(Header->HWindow, WM_SETREDRAW, FALSE, 0);
        SetWindowTextW(Header->HWindow, text.c_str());
        SendMessage(Header->HWindow, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(Header->HWindow, NULL, TRUE);
    }

    if (setColumnWidths)
        SetColumnWidths(); // set column widths

    // Petr: when this line was at the end of the function (which would be more logical)
    // the focused item remained hidden under the bottom scrollbar and was not fully visible,
    // apparently Windows needs a redraw first so the scrollbar is displayed and accounted for
    SendMessage(HListView, WM_SETREDRAW, TRUE, 0);

    if (!setOnly)
    {
        int count = ListView_GetItemCount(HListView);
        if (count > 0)
        {
            if (selectPlugin != NULL)
                selIndex = Plugins.GetPluginOrderIndex(selectPlugin);
            if (selIndex >= count)
                selIndex = count - 1;
            if (selIndex < 0)
                selIndex = 0;
            DWORD state = LVIS_SELECTED | LVIS_FOCUSED;
            ListView_SetItemState(HListView, selIndex, state, state);
            ListView_EnsureVisible(HListView, selIndex, FALSE);
        }
        else
            OnSelChanged(); // force empty items
    }
    else
    {
        int count = ListView_GetItemCount(HListView);
        if (count > 0 && selIndex != -1)
        {
            DWORD state = LVIS_SELECTED | LVIS_FOCUSED;
            ListView_SetItemState(HListView, selIndex, state, state);
            ListView_EnsureVisible(HListView, selIndex, FALSE);
        }
        OnSelChanged(); // force enable state update
    }
}

void CPluginsDlg::EnableButtons(CPluginData* plugin)
{
    HWND focus = GetFocus();
    BOOL changeFocus = FALSE;
    if (GetDlgItem(HWindow, IDB_PLUGINREMOVE) == focus && plugin == NULL)
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_PLUGINREMOVE), plugin != NULL);
    if (GetDlgItem(HWindow, IDB_PLUGINTEST) == focus && plugin == NULL)
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_PLUGINTEST), plugin != NULL);
    const BOOL canTestAll = Plugins.GetCount() > 0;
    if (GetDlgItem(HWindow, IDB_PLUGINTESTALL) == focus && !canTestAll)
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_PLUGINTESTALL), canTestAll);
    if (GetDlgItem(HWindow, IDB_PLUGINABOUT) == focus && plugin == NULL)
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_PLUGINFOCUS), plugin != NULL);
    if (GetDlgItem(HWindow, IDB_PLUGINFOCUS) == focus && plugin == NULL)
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_PLUGINABOUT), plugin != NULL);
    if (GetDlgItem(HWindow, IDB_PLUGINUNLOAD) == focus &&
        (plugin == NULL || !plugin->GetLoaded()))
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_PLUGINUNLOAD), plugin != NULL && plugin->GetLoaded());
    if (GetDlgItem(HWindow, IDB_PLUGINCONFIG) == focus &&
        (plugin == NULL || !plugin->SupportConfiguration))
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_PLUGINCONFIG), plugin != NULL && plugin->SupportConfiguration);
    if (GetDlgItem(HWindow, IDB_PLUGINKEYS) == focus &&
        (plugin == NULL || plugin->MenuItems.Count == 0 && !plugin->SupportDynMenuExt))
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_PLUGINKEYS), plugin != NULL && (plugin->MenuItems.Count > 0 || plugin->SupportDynMenuExt));

    if (changeFocus)
    {
        PostMessage(focus, BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
        focus = GetDlgItem(HWindow, IDOK);
        PostMessage(focus, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
        SetFocus(focus);
    }
}

void CPluginsDlg::EnableHeader()
{
    DWORD mask = TLBHDRMASK_SORT;
    int index = ListView_GetNextItem(HListView, -1, LVNI_FOCUSED);
    int count = ListView_GetItemCount(HListView);
    if (index > 0)
        mask |= TLBHDRMASK_UP;
    if (index < count - 1)
        mask |= TLBHDRMASK_DOWN;
    Header->EnableToolbar(mask);
}

void CPluginsDlg::OnSelChanged()
{
    CPluginData* p = GetSelectedPlugin();
    HWND showInBar = GetDlgItem(HWindow, IDC_PLUGINSHOWINBAR);
    HWND showInChDrv = GetDlgItem(HWindow, IDC_PLUGINSHOWINCHDRV);
    if (p != NULL)
    {
        LastSelectedPluginDLLName = p->DLLName;

        if (!IsWindowVisible(showInBar))
            ShowWindow(showInBar, SW_SHOW);
        if (!IsWindowVisible(showInChDrv))
            ShowWindow(showInChDrv, SW_SHOW);

        // description
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINDESCRIPTION), p->Description.c_str());
        // copyright
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINCOPYRIGHT), p->Copyright.c_str());
        // www
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINWWW),
                       !p->PluginHomePageURL.empty() ? p->PluginHomePageURL.c_str()
                                                     : LoadStrW(IDS_PLUGINURLNONE));
        Url->SetActionOpen(!p->PluginHomePageURL.empty() ? p->PluginHomePageURL.c_str() : L"");
        // extension
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINEXTENSIONS),
                       p->Extensions.c_str()[0] == 0 ? LoadStrW(IDS_PLUGINEXTNONE)
                                                     : p->Extensions.c_str());
        // FS Name
        std::wstring fsNames;
        for (size_t i = 0; i < p->FSNames.size(); ++i)
        {
            if (i != 0)
                fsNames += L';';
            fsNames += p->FSNames[i];
        }
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINFSNAME),
                       fsNames.empty() ? LoadStrW(IDS_PLUGINFSNONE) : fsNames.c_str());
        // Functions
        std::wstring functions;
        const auto appendFunction = [&functions](const wchar_t* text, bool sameLine)
        {
            if (!functions.empty())
                functions += sameLine ? L", " : L",\n";
            functions += text;
        };
        if (p->SupportPanelView)
            appendFunction(LoadStrW(IDS_PLUGINFUNCVIEW), false);
        if (p->SupportPanelEdit)
            appendFunction(LoadStrW(IDS_PLUGINFUNCEDIT), false);
        if (p->SupportCustomPack)
            appendFunction(LoadStrW(IDS_PLUGINFUNCCUSTPACK), false);
        if (p->SupportCustomUnpack)
            appendFunction(LoadStrW(IDS_PLUGINFUNCCUSTUNPACK), p->SupportCustomPack != FALSE);
        if (p->SupportViewer)
            appendFunction(LoadStrW(IDS_PLUGINFUNCFILEVIEWER), false);
        if (p->MenuItems.Count > 0 || p->SupportDynMenuExt)
            appendFunction(LoadStrW(IDS_PLUGINFUNCMENUEXTENSION), p->SupportViewer != FALSE);

        if (p->SupportFS)
            appendFunction(LoadStrW(IDS_PLUGINFUNCFILESYSTEM),
                           p->SupportViewer || p->MenuItems.Count > 0 || p->SupportDynMenuExt);

        // Thumbnails
        if (p->ThumbnailMasks.GetMasksString()[0] != 0)
        {
            appendFunction(LoadStrW(IDS_PLUGINFUNCTHUMBLOADER),
                           p->SupportViewer || p->MenuItems.Count > 0 || p->SupportDynMenuExt || p->SupportFS);
            SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINTHUMBNAILS), p->ThumbnailMasks.GetMasksString());
        }
        else
            SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINTHUMBNAILS), LoadStrW(IDS_PLUGINTHUMBNONE));

        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINFUNCTIONS), functions.c_str());

        std::wstring pluginName = p->Name;
        for (size_t pos = 0; (pos = pluginName.find(L'&', pos)) != std::wstring::npos; pos += 2)
            pluginName.insert(pos, 1, L'&');
        const std::wstring showInBarText = FormatStrW(ShowInBarText.c_str(), pluginName.c_str());
        SetWindowTextW(showInBar, showInBarText.c_str());

        std::wstring itemText;
        if (!p->ChDrvMenuFSItemName.empty())
        {
            const size_t firstTab = p->ChDrvMenuFSItemName.find(L'\t');
            const size_t start = firstTab == std::wstring::npos ? 0 : firstTab + 1;
            const size_t secondTab = p->ChDrvMenuFSItemName.find(L'\t', start);
            itemText = p->ChDrvMenuFSItemName.substr(start, secondTab - start);
        }
        else
            itemText = L"FS";

        const std::wstring showInDriveText = FormatStrW(ShowInChDrvText.c_str(), itemText.c_str());
        SetWindowTextW(showInChDrv, showInDriveText.c_str());

        int orderIndex = ListView_GetNextItem(HListView, -1, LVIS_FOCUSED);
        if (orderIndex != -1)
        {
            BOOL hasMenu = p->MenuItems.Count > 0 || p->SupportDynMenuExt;
            BOOL showInBar2 = Plugins.GetShowInBar(Plugins.GetIndexByOrder(orderIndex));
            if (!hasMenu)
                showInBar2 = FALSE;
            CheckDlgButton(HWindow, IDC_PLUGINSHOWINBAR, showInBar2 ? BST_CHECKED : BST_UNCHECKED);
            EnableWindow(GetDlgItem(HWindow, IDC_PLUGINSHOWINBAR), hasMenu);

            BOOL hasItem = !p->ChDrvMenuFSItemName.empty();
            BOOL showInChDrv2 = Plugins.GetShowInChDrv(Plugins.GetIndexByOrder(orderIndex));
            if (!hasItem)
                showInChDrv2 = FALSE;
            CheckDlgButton(HWindow, IDC_PLUGINSHOWINCHDRV, showInChDrv2 ? BST_CHECKED : BST_UNCHECKED);
            EnableWindow(GetDlgItem(HWindow, IDC_PLUGINSHOWINCHDRV), hasItem);
        }

        EnableHeader();

        EnableButtons(p);
    }
    else
    {
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINDESCRIPTION), L"");
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINCOPYRIGHT), L"");
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINWWW), L"");
        Url->SetActionOpen(L"");
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINEXTENSIONS), L"");
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINFSNAME), L"");
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINTHUMBNAILS), L"");
        SetWindowTextW(GetDlgItem(HWindow, IDC_PLUGINFUNCTIONS), L"");
        /*if (IsWindowVisible(showInBar))*/ ShowWindow(showInBar, SW_HIDE);     // condition commented out because it misbehaves during WM_INITDIALOG (the dialog is not visible as a whole -> the check fails)
        /*if (IsWindowVisible(showInChDrv))*/ ShowWindow(showInChDrv, SW_HIDE); // condition commented out because it misbehaves during WM_INITDIALOG (the dialog is not visible as a whole -> the check fails)
        EnableButtons(NULL);
    }
}

CPluginData*
CPluginsDlg::GetSelectedPlugin(int* index, int* lvIndex)
{
    int i = ListView_GetNextItem(HListView, -1, LVIS_FOCUSED);
    if (i == -1)
        return NULL;

    int orderIndex = Plugins.GetIndexByOrder(i);
    CPluginData* plugin = Plugins.Get(orderIndex);
    if (plugin != NULL && index != NULL)
    {
        *index = orderIndex;
        if (lvIndex != NULL)
            *lvIndex = i;
    }
    return plugin;
}

void CPluginsDlg::OnContextMenu(int x, int y)
{
    HWND hListView = HListView;
    DWORD selCount = ListView_GetSelectedCount(hListView);
    if (selCount < 1)
        return;

    // fetch button texts and fill the context menu
    int ids[] = {-2, IDB_PLUGINCONFIG, // -2 -> next item will be default
                 IDB_PLUGINKEYS,
                 IDB_PLUGINABOUT,
                 IDB_PLUGINTEST,
                 IDB_PLUGINUNLOAD,
                 IDB_PLUGINFOCUS,
                 IDB_PLUGINREMOVE,
                 //               -1,                      // -1 -> separator
                 0}; // 0 -> terminator
    CMenuPopup popup;
    FillContextMenuFromButtons(&popup, HWindow, ids);

    DWORD cmd = popup.Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON,
                            x, y, HWindow, NULL);
    if (cmd != 0)
        PostMessage(HWindow, WM_COMMAND, cmd, 0);
}

void CPluginsDlg::OnMove(BOOL up)
{
    int index = ListView_GetNextItem(HListView, -1, LVIS_FOCUSED);
    int newIndex = up ? index - 1 : index + 1;
    if (Plugins.ChangePluginsOrder(index, newIndex))
    {
        if (Configuration.KeepPluginsSorted)
            OnSort();
        Plugins.UpdatePluginsOrder(FALSE);
        RefreshListView(TRUE, newIndex);
    }
}

void CPluginsDlg::OnSort()
{
    Configuration.KeepPluginsSorted = !Configuration.KeepPluginsSorted;
    Header->CheckToolbar(Configuration.KeepPluginsSorted ? TLBHDRMASK_SORT : 0);
    if (Configuration.KeepPluginsSorted)
    {
        CPluginData* selectedPlugin = GetSelectedPlugin();
        Plugins.UpdatePluginsOrder(TRUE);
        RefreshListView(FALSE, -1, selectedPlugin);
    }
}

/*
void
CPluginsDlg::OnDrag()
{
  LVHITTESTINFO ht;
  DWORD pos = GetMessagePos();
  ht.pt.x = GET_X_LPARAM(pos);
  ht.pt.y = GET_Y_LPARAM(pos);
  ScreenToClient(HListView, &ht.pt);
  ListView_HitTest(HListView, &ht);
  int index = ListView_GetNextItem(HListView, -1, LVNI_SELECTED);
  if (ht.iItem != -1 && ht.iItem != index)
  {

  }
}
*/

INT_PTR
CPluginsDlg::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    SLOW_CALL_STACK_MESSAGE4("CPluginsDlg::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // copy the Show In Bar checkbox text into our buffer
        ShowInBarText = GetWindowTextStringW(GetDlgItem(HWindow, IDC_PLUGINSHOWINBAR));

        // copy the Show In Change Drive Menu checkbox text into our buffer
        ShowInChDrvText = GetWindowTextStringW(GetDlgItem(HWindow, IDC_PLUGINSHOWINCHDRV));

        // copy the "Installed Plugins:" text into our buffer
        InstalledPluginsText = GetWindowTextStringW(GetDlgItem(HWindow, IDC_PLUGINHEADER));

        // Add will have a drop-down
        // new CButton(HWindow, IDB_PLUGINADD, BTF_DROPDOWN);

        // www will be a hyperlink
        Url = new CHyperLink(HWindow, IDC_PLUGINWWW);
        if (Url == NULL)
            TRACE_E(LOW_MEMORY);

        // listview setup
        HListView = GetDlgItem(HWindow, IDL_PLUGINS);
        ListView_SetUnicodeFormat(HListView, TRUE);
        ListView_SetExtendedListViewStyleEx(HListView, LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);

        // header line
        Header = new CToolbarHeader(HWindow, IDC_PLUGINHEADER, HListView,
                                    TLBHDRMASK_SORT | TLBHDRMASK_UP | TLBHDRMASK_DOWN);
        if (Header == NULL)
            TRACE_E(LOW_MEMORY);

        Header->CheckToolbar(Configuration.KeepPluginsSorted ? TLBHDRMASK_SORT : 0);

        // insert columns
        InitColumns();

        // for convenience select the last chosen item (if it exists)
        CPluginData* lastSelectPluginData = NULL;
        int lastSelectedPluginIndex = 0;
        if (Plugins.FindDLL(LastSelectedPluginDLLName.c_str(), lastSelectedPluginIndex))
            lastSelectPluginData = Plugins.Get(lastSelectedPluginIndex);

        // insert items
        RefreshListView(FALSE, 0, lastSelectPluginData, TRUE);

        break;
    }

    case WM_DESTROY:
    {
        MainWindow->OnPluginsStateChanged(); // maybe this should have a Dirty flag
        break;
    }

    case WM_NOTIFY:
    {
        if (wParam == IDL_PLUGINS)
        {
            LPNMHDR nmh = (LPNMHDR)lParam;
            switch (nmh->code)
            {
            case NM_DBLCLK:
            {
                PostMessage(HWindow, WM_COMMAND, IDB_PLUGINCONFIG, 0);
                break;
            }

            case NM_RCLICK:
            {
                DWORD pos = GetMessagePos();
                OnContextMenu(GET_X_LPARAM(pos), GET_Y_LPARAM(pos));
                return 0;
            }

            case LVN_KEYDOWN:
            {
                LPNMLVKEYDOWN nmhk = (LPNMLVKEYDOWN)nmh;
                BOOL shiftPressed = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                if (shiftPressed && nmhk->wVKey == VK_F10 || nmhk->wVKey == VK_APPS)
                {
                    POINT p;
                    GetListViewContextMenuPos(HListView, &p);
                    OnContextMenu(p.x, p.y);
                }
                if (nmhk->wVKey == VK_INSERT)
                    PostMessage(HWindow, WM_COMMAND, IDB_PLUGINADD, 0);
                if (nmhk->wVKey == VK_DELETE)
                    PostMessage(HWindow, WM_COMMAND, IDB_PLUGINREMOVE, 0);
                if ((GetKeyState(VK_MENU) & 0x8000) &&
                    (nmhk->wVKey == VK_UP || nmhk->wVKey == VK_DOWN))
                {
                    OnMove(nmhk->wVKey == VK_UP);
                }
                return 0;
            }

            case LVN_ITEMCHANGED:
            {
                LPNMLISTVIEW nmhi = (LPNMLISTVIEW)nmh;
                if (!(nmhi->uOldState & LVIS_SELECTED) && nmhi->uNewState & LVIS_SELECTED)
                {
                    OnSelChanged();
                }
                return 0;
            }

                //case LVN_BEGINDRAG:
                //{
                //  OnDrag();
                //  return 0;
                //}
            }
        }
        break;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDC_PLUGINHEADER:
        {
            if (GetFocus() != HListView)
                SetFocus(HListView);
            switch (HIWORD(wParam))
            {
            case TLBHDR_UP:
                OnMove(TRUE);
                break;
            case TLBHDR_DOWN:
                OnMove(FALSE);
                break;
            case TLBHDR_SORT:
                if (!Configuration.KeepPluginsSorted)
                    OnSort();
                break;
            }
            break;
        }

        case IDC_PLUGINSHOWINBAR:
        {
            int index = Plugins.GetIndexByOrder(ListView_GetNextItem(HListView, -1, LVIS_FOCUSED));
            if (index != -1)
            {
                BOOL showInBar = IsDlgButtonChecked(HWindow, IDC_PLUGINSHOWINBAR) == BST_CHECKED;
                Plugins.SetShowInBar(index, showInBar);
            }
            break;
        }

        case IDC_PLUGINSHOWINCHDRV:
        {
            int index = Plugins.GetIndexByOrder(ListView_GetNextItem(HListView, -1, LVIS_FOCUSED));
            if (index != -1)
            {
                DrivesBarChange = TRUE;
                BOOL showInChDrv = IsDlgButtonChecked(HWindow, IDC_PLUGINSHOWINCHDRV) == BST_CHECKED;
                Plugins.SetShowInChDrv(index, showInChDrv);
            }
            break;
        }

        case IDB_PLUGINABOUT:
        {
            RefreshPanels = TRUE;
            CPluginData* p = GetSelectedPlugin();
            if (p != NULL)
            {
                p->About(HWindow);
                RefreshListView(); // a DLL was loaded, we have fresher data ...
            }
            return 0;
        }

        case IDB_PLUGINCONFIG:
        {
            RefreshPanels = TRUE;
            CPluginData* p = GetSelectedPlugin();
            if (p != NULL && p->SupportConfiguration)
            {
                p->Configuration(HWindow);
                RefreshListView(); // a DLL was loaded, we have fresher data ...
            }
            return 0;
        }

        case IDB_PLUGINKEYS:
        {
            RefreshPanels = TRUE;
        AGAIN:
            CPluginData* p = GetSelectedPlugin();
            if (p != NULL && (p->MenuItems.Count > 0 || p->SupportDynMenuExt))
            {
                // if the plugin is already loaded, rebuild its menu - if not,
                // the menu will be rebuilt when the plugin loads
                if (p->GetLoaded() && p->SupportDynMenuExt)
                {
                    p->BuildMenu(HWindow, TRUE);
                    p->ReleasePluginDynMenuIcons(); // nobody needs this object (the menu is reloaded when displayed again)
                }
                // load the plugin if needed to get the latest version of the menu
                if (p->InitDLL(HWindow) &&
                    (p->MenuItems.Count > 0 ||
                     p->SupportDynMenuExt && p->GetPluginInterfaceForMenuExt()->NotEmpty()))
                {
                    if (p->MenuItems.Count > 0) // do not open the dialog for an empty dynamic menu (an empty static one fails earlier without a message)
                    {
                        CPluginKeys keys(HWindow, p);
                        if (keys.IsGood())
                        {
                            keys.Execute();
                            if (keys.Reset)
                            {
                                UpdateWindow(HWindow); // let Plugins Manager update so the Shortcut Keys window doesn't remain visible
                                keys.CompleteReset(p->Unload(HWindow, FALSE));
                                goto AGAIN;
                            }
                        }
                    }
                    else
                        TRACE_I("Plugin has dynamic menu which is empty (unexpected situation). We will not open Keyboard Shortcuts dialog.");
                }
                RefreshListView(); // a DLL was loaded, we have fresher data ...
            }
            return 0;
        }

        case IDB_PLUGINADD:
        {
            RefreshPanels = TRUE;
            OPENFILENAMEW ofn;
            memset(&ofn, 0, sizeof(OPENFILENAMEW));
            ofn.lStructSize = sizeof(OPENFILENAMEW);
            ofn.hwndOwner = HWindow;
            std::wstring filter = LoadStrW(IDS_PLUGINFILTER);
            std::replace(filter.begin(), filter.end(), L'|', L'\0');
            filter.push_back(L'\0'); // OPENFILENAME requires a double-NUL terminator
            ofn.lpstrFilter = filter.c_str();
            ofn.lpstrDefExt = L"SPL";

            std::wstring pluginsDir;
            if (gPathService != NULL &&
                gPathService->GetModuleFileName(HInstance, pluginsDir).success)
            {
                const size_t separator = pluginsDir.find_last_of(L"\\/");
                if (separator != std::wstring::npos)
                {
                    pluginsDir.erase(separator + 1);
                    pluginsDir += L"plugins";
                    ofn.lpstrInitialDir = pluginsDir.c_str();
                }
            }

            ofn.nFilterIndex = 1;
            ofn.lpstrTitle = LoadStrW(IDS_PLUGINADDTITLE);
            ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST |
                        OFN_HIDEREADONLY | OFN_LONGNAMES | OFN_NOCHANGEDIR;

            std::vector<std::wstring> fileNames;

            if (SafeGetOpenFileNamesOwnedW(&ofn, fileNames))
            {
                BOOL pluginAdded = FALSE;
                CPluginData* addedPlugin = NULL;
                for (const std::wstring& oneName : fileNames)
                {
                    std::wstring pluginName = oneName;
                    if (!pluginsDir.empty() && oneName.size() > pluginsDir.size() &&
                        StrNICmpW(oneName.c_str(), pluginsDir.c_str(), static_cast<int>(pluginsDir.size())) == 0 &&
                        (oneName[pluginsDir.size()] == L'\\' || oneName[pluginsDir.size()] == L'/'))
                        pluginName.erase(0, pluginsDir.size() + 1);

                    BOOL add = TRUE;
                    int index;
                    if (Plugins.FindDLL(pluginName.c_str(), index))
                    {
                        std::wstring msg = FormatStrW(LoadStrW(IDS_PLUGINEXISTS), Plugins.Get(index)->Name.c_str(),
                                                      Plugins.Get(index)->DLLName.c_str());
                        //                add = SalMessageBox(HWindow, buf2, LoadStr(IDS_QUESTION),
                        //                                    MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
                        gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), msg.c_str());
                        add = FALSE;
                    }
                    if (add && Plugins.AddPlugin(HWindow, pluginName.c_str()))
                    {
                        // added back by hand: plugins.ver may offer it again
                        Configuration.RemovedBundledPlugins =
                            sally::plugins_ver::ListWithout(Configuration.RemovedBundledPlugins, pluginName);
                        pluginAdded = TRUE;
                        int pluginIndex;
                        if (Plugins.FindDLL(pluginName.c_str(), pluginIndex))
                            addedPlugin = Plugins.Get(pluginIndex);
                    }
                }

                if (pluginAdded)
                {
                    if (Configuration.KeepPluginsSorted)
                        Plugins.UpdatePluginsOrder(TRUE);
                    // insert items and select the one that was added
                    RefreshListView(FALSE, -1, addedPlugin);
                }
            }
            return 0;
        }

        case IDB_PLUGINREMOVE:
        {
            RefreshPanels = TRUE;
            int index, lvIndex;
            CPluginData* p = GetSelectedPlugin(&index, &lvIndex);
            if (p != NULL)
            {
                const std::wstring name = p->Name;
                std::wstring msg = FormatStrW(LoadStrW(IDS_PLUGINREMOVEOK), name.c_str());
                if (gPrompter->AskYesNo(LoadStrW(IDS_QUESTION), msg.c_str()).type == PromptResult::kYes)
                {
                    // A plugin from the plugins folder (a relative name) is remembered, so
                    // plugins.ver does not install it again at the next release.
                    const std::wstring dllName = p->DLLName;
                    if (Plugins.Remove(HWindow, index, TRUE) &&
                        !dllName.empty() && dllName.find(L':') == std::wstring::npos &&
                        dllName.compare(0, 2, L"\\\\") != 0)
                    {
                        Configuration.RemovedBundledPlugins =
                            sally::plugins_ver::ListWith(Configuration.RemovedBundledPlugins, dllName);
                    }
                    RefreshListView(FALSE, lvIndex); // a DLL was removed, we have fresher data ...
                }
            }
            return 0;
        }

        case IDB_PLUGINTEST:
        {
            RefreshPanels = TRUE;
            CPluginData* p = GetSelectedPlugin();
            if (p != NULL)
            {
                if (p->InitDLL(HWindow))
                {
                    std::wstring msg = FormatStrW(LoadStrW(IDS_PLUGINTESTOK), p->Name.c_str());
                    gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE), msg.c_str());
                }
                RefreshListView(); // a DLL was loaded, we have fresher data ...
            }
            return 0;
        }

        case IDB_PLUGINTESTALL:
        {
            RefreshPanels = TRUE;
            if (Plugins.TestAll(HWindow)) // at least one plugin was loaded, we have fresher data ...
            {
                RefreshListView();
            }
            return 0;
        }

        case IDB_PLUGINFOCUS:
        {
            CPluginData* p = GetSelectedPlugin();
            if (p != NULL)
            {
                FocusPlugin = p->DLLName;
                const wchar_t* dllName = p->DLLName.c_str();
                if ((*dllName != L'\\' || *(dllName + 1) != L'\\') && // not UNC
                    (*dllName == 0 || *(dllName + 1) != L':'))          // not "c:" -> relative path to plugins subdirectory
                {
                    std::wstring modulePath;
                    if (gPathService != NULL &&
                        gPathService->GetModuleFileName(HInstance, modulePath).success)
                    {
                        const size_t separator = modulePath.find_last_of(L"\\/");
                        if (separator != std::wstring::npos)
                        {
                            modulePath.erase(separator + 1);
                            FocusPlugin = modulePath + L"plugins\\" + p->DLLName;
                        }
                    }
                }
                PostMessage(HWindow, WM_COMMAND, IDOK, 0);
            }
            return 0;
        }

        case IDB_PLUGINUNLOAD:
        {
            RefreshPanels = TRUE;
            CPluginData* p = GetSelectedPlugin();
            if (p != NULL)
            {
                p->Unload(HWindow, TRUE);
                RefreshListView(); // a DLL was loaded, we have fresher data ...
            }
            return 0;
        }
        }
        break;
    }

    case WM_SYSCOLORCHANGE:
    {
        DarkMode_ApplyListTreeThemeRecursive(HListView);
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CPluginKeys
//

static std::wstring GetKeyName(UINT vk)
{
    LONG scan = (LONG)MapVirtualKey(vk, 0) << 16;
    std::size_t capacity = 32;
    for (;;)
    {
        std::vector<wchar_t> buffer(capacity, L'\0');
        const int copied = GetKeyNameTextW(scan, buffer.data(),
                                           static_cast<int>(capacity));
        if (copied <= 0)
            return std::wstring();
        if (static_cast<std::size_t>(copied) + 1 < capacity)
            return std::wstring(buffer.data(), copied);
        if (capacity > static_cast<std::size_t>((std::numeric_limits<int>::max)()) / 2)
            return std::wstring();
        capacity *= 2;
    }
}

std::wstring GetHotKeyText(WORD hotKey)
{
    BYTE wVirtKey = LOBYTE(hotKey);
    BYTE wMods = HIBYTE(hotKey);
    std::wstring text;
    if (wVirtKey != 0 || wMods != 0)
    {
        if (wMods & HOTKEYF_CONTROL)
        {
            text += GetKeyName(VK_CONTROL);
            text += L'+';
        }
        if (wMods & HOTKEYF_SHIFT)
        {
            text += GetKeyName(VK_SHIFT);
            text += L'+';
        }
        if (wMods & HOTKEYF_ALT)
        {
            text += GetKeyName(VK_MENU);
            text += L'+';
        }
        text += GetKeyName(wVirtKey);
    }
    return text;
}

CPluginKeys::CPluginKeys(HWND hParent, CPluginData* plugin)
    // Unicode opt-in. WM_INITDIALOG formats this dialog's title with the
    // PLUGIN'S NAME and writes it back with SetWindowTextW; on an ANSI-class dialog USER32
    // re-narrows that through CP_ACP, so a plugin name outside the code page came back
    // mangled in its own title bar. Caught by gtest_wide_text_on_ansi_dialog, whose
    // inventory was empty until this call appeared.
    : CCommonDialog(HLanguage, IDD_PLUGINKEYS, IDD_PLUGINKEYS, hParent, ooStandard, NULL)
{
    HListView = NULL;
    Header = NULL;
    Plugin = plugin;
    MenuGeneration = Plugin->ActionMenuGeneration;
    Reset = FALSE;
    HotKeys = (DWORD*)malloc(sizeof(DWORD) * Plugin->MenuItems.Count);
    if (HotKeys == NULL)
        TRACE_E(LOW_MEMORY);
    else
    {
        int i;
        for (i = 0; i < Plugin->MenuItems.Count; i++)
        {
            HotKeys[i] = Plugin->MenuItems[i]->HotKey;
            if (MainWindow && MainWindow->NamedActions &&
                MainWindow->NamedActions->HasPluginMenuAction(Plugin->DLLName, Plugin->MenuItems[i]->ID))
                HotKeys[i] = (HotKeys[i] & ~HOTKEY_MASK) |
                    MainWindow->NamedActions->EffectivePluginHotKey(Plugin->DLLName, Plugin->MenuItems[i]->ID);
            OriginalHotKeys.push_back(HotKeys[i]);
        }
    }
}

CPluginKeys::~CPluginKeys()
{
    if (HotKeys != NULL)
        free(HotKeys);
}

BOOL CPluginKeys::IsGood()
{
    return HotKeys != NULL;
}

void CPluginKeys::CompleteReset(BOOL pluginUnloaded)
{
    if (Reset && pluginUnloaded)
    {
        const bool managed = MainWindow && MainWindow->NamedActions;
        if (managed && !MainWindow->NamedActions->ResetPluginMenuBindings(Plugin->DLLName))
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_ACTION_UNAVAILABLE));
            return;
        }
        for (int i = 0; i < Plugin->MenuItems.Count; i++)
            Plugin->MenuItems[i]->HotKey = managed ? (Plugin->MenuItems[i]->HotKey & HOTKEY_HINT) | Plugin->MenuItems[i]->DeclaredHotKey : 0;
        Plugin->HotKeysEnsureIntegrity();
    }
}

void CPluginKeys::Validate(CTransferInfo& ti)
{
    if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
    {
        gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_ACTION_STALE));
        ti.ErrorOn(IDL_COMMANDS);
        return;
    }
    if (MainWindow && MainWindow->NamedActions)
    {
        std::vector<std::pair<int, WORD>> changes;
        for (int i = 0; i < Plugin->MenuItems.Count; ++i)
            if (HotKeys[i] != OriginalHotKeys[i])
                changes.emplace_back(Plugin->MenuItems[i]->ID, HOTKEY_GET(HotKeys[i]));
        sally::commands::BindingSettings draft;
        if (!changes.empty() && !MainWindow->NamedActions->PreparePluginKeyChanges(Plugin->DLLName, changes, draft))
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_ACTION_UNAVAILABLE));
            ti.ErrorOn(IDC_PLUGINKEY);
        }
    }
}

void CPluginKeys::Transfer(CTransferInfo& ti)
{
    if (ti.Type == ttDataFromWindow)
    {
        if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
            return;
        if (MainWindow && MainWindow->NamedActions)
        {
            std::vector<std::pair<int, WORD>> changes;
            for (int i = 0; i < Plugin->MenuItems.Count; ++i)
                if (HotKeys[i] != OriginalHotKeys[i])
                    changes.emplace_back(Plugin->MenuItems[i]->ID, HOTKEY_GET(HotKeys[i]));
            if (changes.empty())
                return;
            sally::commands::BindingSettings draft;
            if (!MainWindow->NamedActions->PreparePluginKeyChanges(Plugin->DLLName, changes, draft) ||
                !MainWindow->NamedActions->Apply(draft))
                return;
            for (int i = 0; i < Plugin->MenuItems.Count; ++i)
                if (HotKeys[i] != OriginalHotKeys[i])
                    Plugin->MenuItems[i]->HotKey = HotKeys[i];
            return;
        }
        int i;
        for (i = 0; i < Plugin->MenuItems.Count; i++)
        {
            if (HotKeys[i] != 0)
            {
                WORD hotKey = HOTKEY_GET(HotKeys[i]);
                Plugins.RemoveHotKey(hotKey, NULL);        // remove 'hotKey' from all plugins
                Plugin->MenuItems[i]->HotKey = HotKeys[i]; // assign it to us
            }
        }
    }
}

void CPluginKeys::InitColumns()
{
    CALL_STACK_MESSAGE1("CPluginKeys::InitColumns()");
    LVCOLUMNW lvc;
    int header[2] = {IDS_PLUGIN_COMMAND, IDS_PLUGIN_KEY};

    lvc.mask = LVCF_FMT | LVCF_TEXT | LVCF_SUBITEM;
    lvc.fmt = LVCFMT_LEFT;
    int i;
    for (i = 0; i < 2; i++) // create columns
    {
        lvc.pszText = LoadStrW(header[i]);
        lvc.iSubItem = i;
        ListView_InsertColumnW(HListView, i, &lvc);
    }
}

void CPluginKeys::SetColumnWidths()
{
    RECT r;
    GetClientRect(HListView, &r);
    ListView_SetColumnWidth(HListView, 0, (int)((double)r.right * 0.70));
    // the last column will occupy the remaining space
    ListView_SetColumnWidth(HListView, 1, LVSCW_AUTOSIZE_USEHEADER);
}

void CPluginKeys::RefreshListView(BOOL setOnly)
{
    if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
        return;
    SendMessage(HListView, WM_SETREDRAW, FALSE, 0);

    HIMAGELIST hIcons = ImageList_LoadBitmap(HInstance, MAKEINTRESOURCE(IDB_MENUITEMS), 13, 0, RGB(255, 0, 255)); // destruction is handled by the listview
    HIMAGELIST hOldIcons = ListView_SetImageList(HListView, hIcons, LVSIL_SMALL);
    if (hOldIcons != NULL)
        ImageList_Destroy(hOldIcons);

    if (!setOnly)
        ListView_DeleteAllItems(HListView);

    int row = 0;
    int level = 0; // indentation
    int i;
    for (i = 0; i < Plugin->MenuItems.Count; i++)
    {
        CPluginMenuItem* item = Plugin->MenuItems[i];
        if (item->Type == pmitEndSubmenu && level > 0)
            level--;
        if ((item->Type != pmitItemOrSeparator && item->Type != pmitStartSubmenu) || item->Name.empty())
            continue;

        if (!setOnly)
        {
            LVITEMW lvi;
            lvi.mask = LVIF_IMAGE | LVIF_TEXT | LVIF_INDENT | LVIF_PARAM;
            lvi.iImage = item->Type == pmitStartSubmenu ? 1 : 0;
            lvi.iItem = row;
            lvi.iSubItem = 0;
            wchar_t pszTextBuff[] = L"";
            lvi.pszText = pszTextBuff;
            lvi.iIndent = level;
            lvi.lParam = i; // for identification
            ListView_InsertItemW(HListView, &lvi);
        }
        // command name
        wchar_t buff[500];
        lstrcpynW(buff, item->Name.c_str(), _countof(buff));
        RemoveAmpersands(buff);

        // remove the hint from the text if present
        if ((item->HotKey & HOTKEY_HINT) != 0)
        {
            wchar_t* p = buff;
            while (*p != 0)
            {
                if (*p == L'\t')
                {
                    *p = 0;
                    break;
                }
                p++;
            }
        }

        ListView_SetItemTextW(HListView, row, 0, buff);
        // shortcut key
        std::wstring hotKeyText = GetHotKeyText(LOWORD(HotKeys[i]));
        ListView_SetItemTextW(HListView, row, 1, hotKeyText.data());
        row++;
        if (item->Type == pmitStartSubmenu)
            level++;
    }

    if (!setOnly)
    {
        DWORD state = LVIS_SELECTED | LVIS_FOCUSED;
        ListView_SetItemState(HListView, 0, state, state);
        ListView_EnsureVisible(HListView, 0, FALSE);
    }

    SendMessage(HListView, WM_SETREDRAW, TRUE, 0);
}

CPluginMenuItem*
CPluginKeys::GetItem(int index)
{
    if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
        return NULL;
    LVITEMW lvi{};
    lvi.iItem = index;
    lvi.iSubItem = 0;
    lvi.mask = LVIF_PARAM;
    if (!ListView_GetItemW(HListView, &lvi))
        return NULL;
    int i = (int)lvi.lParam;
    if (i >= 0 && i < Plugin->MenuItems.Count)
        return Plugin->MenuItems[i];
    return NULL;
}

CPluginMenuItem*
CPluginKeys::GetSelectedItem(int* orgIndex)
{
    if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
        return NULL;
    int index = ListView_GetNextItem(HListView, -1, LVNI_SELECTED);
    if (index == -1)
        return NULL;
    if (orgIndex != NULL)
    {
        LVITEMW lvi{};
        lvi.iItem = index;
        lvi.iSubItem = 0;
        lvi.mask = LVIF_PARAM;
        if (!ListView_GetItemW(HListView, &lvi))
            return NULL;
        *orgIndex = (int)lvi.lParam;
    }
    return GetItem(index);
}

WORD CPluginKeys::GetHotKey(BYTE* virtKey, BYTE* mods)
{
    WORD hotKey = (WORD)SendDlgItemMessage(HWindow, IDC_PLUGINKEY, HKM_GETHOTKEY, 0, 0);
    if (virtKey != NULL)
        *virtKey = LOBYTE(hotKey);
    if (mods != NULL)
        *mods = HIBYTE(hotKey);
    return hotKey;
}

void CPluginKeys::EnableButtons()
{
    if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
        return;
    // get the selected item
    int orgIndex;
    CPluginMenuItem* item = GetSelectedItem(&orgIndex);
    BOOL keyAssigned = ((item != NULL) && (HotKeys[orgIndex] & HOTKEY_MASK) != 0);
    BOOL validItem = ((item != NULL) && (item->Type == pmitItemOrSeparator)); // separators are filtered out

    // get the hotkey
    BYTE virtKey;
    WORD hotKey = GetHotKey(&virtKey, NULL);
    BOOL valiKey = (virtKey != 0) && !IsSalHotKey(hotKey);

    BOOL changeFocus = FALSE;
    HWND focus = GetFocus();

    EnableWindow(GetDlgItem(HWindow, IDC_PLUGINKEY), validItem);
    if (GetDlgItem(HWindow, IDC_ASSIGN) == focus && !(validItem && valiKey))
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDC_ASSIGN), validItem && valiKey);
    if (GetDlgItem(HWindow, IDC_REMOVE) == focus && !(validItem && keyAssigned))
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDC_REMOVE), validItem && keyAssigned);

    if (changeFocus)
    {
        PostMessage(focus, BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
        focus = GetDlgItem(HWindow, IDOK);
        PostMessage(focus, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
        SetFocus(HListView);
    }
}

void CPluginKeys::HandleConflictWarning()
{
    if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
        return;
    wchar_t buff[500];
    buff[0] = 0;

    BYTE virtKey;
    WORD hotKey = GetHotKey(&virtKey);
    if (virtKey != 0)
    {
        // does the hot key belong to Salamander?
        if (IsSalHotKey(hotKey))
        {
            wcscpy_s(buff, _countof(buff), LoadStrW(IDS_HOTKEY_SAL_CONFLICT));
        }

        // search in ours
        if (buff[0] == 0)
        {
            int i;
            for (i = 0; i < Plugin->MenuItems.Count; i++)
            {
                if (HOTKEY_GET(HotKeys[i]) == hotKey)
                {
                    swprintf_s(buff, _countof(buff), LoadStrW(IDS_HOTKEY_PLUGIN_CONFLICT), Plugin->Name.c_str());
                    break;
                }
            }
        }

        // search in other plugins
        if (buff[0] == 0)
        {
            int pluginIndex;
            int menuItemIndex;
            if (Plugins.FindHotKey(hotKey, TRUE, Plugin, &pluginIndex, &menuItemIndex))
            {
                CPluginData* plugin = Plugins.Get(pluginIndex);
                swprintf_s(buff, _countof(buff), LoadStrW(IDS_HOTKEY_PLUGIN_CONFLICT), plugin->Name.c_str());
            }
        }
    }
    SetDlgItemTextW(HWindow, IDC_CONFLICT_WARNING, buff);
}

INT_PTR
CPluginKeys::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CPluginKeys::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // dialog box title
        wchar_t buff[500];
        wchar_t buff2[500];
        GetWindowTextW(HWindow, buff, 500);
        swprintf_s(buff2, buff, Plugin->Name.c_str());
        SetWindowTextW(HWindow, buff2);

        // listview setup
        HListView = GetDlgItem(HWindow, IDL_COMMANDS);
        ListView_SetUnicodeFormat(HListView, TRUE);
        ListView_SetExtendedListViewStyleEx(HListView, LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);

        // header line
        Header = new CToolbarHeader(HWindow, IDC_PLUGINHEADER, HListView, 0);
        if (Header == NULL)
            TRACE_E(LOW_MEMORY);

        // insert columns
        InitColumns();

        // insert items
        RefreshListView(FALSE);

        // set column widths
        SetColumnWidths();

        EnableButtons();
        HandleConflictWarning();

        break;
    }

    case WM_SYSCOLORCHANGE:
    {
        DarkMode_ApplyListTreeThemeRecursive(HListView);
        break;
    }

    case WM_SYSCOMMAND:
    {
        // suppress the beep when entering keys such as Alt+Shift+Z (for example)
        if (wParam == SC_KEYMENU && GetFocus() == GetDlgItem(HWindow, IDC_PLUGINKEY))
        {
            SetWindowLongPtr(HWindow, DWLP_MSGRESULT, 0);
            return TRUE;
        }
        break;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDC_PLUGINKEY:
        {
            if (HIWORD(wParam) == EN_CHANGE)
            {
                EnableButtons();
                HandleConflictWarning();
            }
            break;
        }

        case IDC_ASSIGN:
        {
            if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
                return 0;
            int orgIndex;
            CPluginMenuItem* item = GetSelectedItem(&orgIndex);
            if (item == NULL)
                return 0;
            WORD hotKey = GetHotKey();
            // remove redundancies
            int i;
            for (i = 0; i < Plugin->MenuItems.Count; i++)
                if (HOTKEY_GET(HotKeys[i]) == hotKey)
                    HotKeys[i] = (HotKeys[i] & ~HOTKEY_MASK) | HOTKEY_DIRTY;
            HotKeys[orgIndex] = (HotKeys[orgIndex] & ~HOTKEY_MASK) | HOTKEY_DIRTY; // protect this change from being overridden by the plugin's Connect()
            HotKeys[orgIndex] |= (DWORD)hotKey;
            SendDlgItemMessage(HWindow, IDC_PLUGINKEY, HKM_SETHOTKEY, 0, 0);
            EnableButtons();
            HandleConflictWarning();
            RefreshListView(TRUE);
            return 0;
        }

        case IDC_REMOVE:
        {
            if (MenuGeneration != Plugin->ActionMenuGeneration || OriginalHotKeys.size() != static_cast<std::size_t>(Plugin->MenuItems.Count))
                return 0;
            int orgIndex;
            CPluginMenuItem* item = GetSelectedItem(&orgIndex);
            BOOL keyAssigned = ((item != NULL) && (HotKeys[orgIndex] & HOTKEY_MASK) != 0);
            if (keyAssigned)
            {
                HotKeys[orgIndex] = (HotKeys[orgIndex] & ~HOTKEY_MASK) | HOTKEY_DIRTY; // protect this change from being overridden by the plugin's Connect()
                EnableButtons();
                HandleConflictWarning();
                RefreshListView(TRUE);
            }
            return 0;
        }

        case IDC_RESET:
        {
            std::wstring msg = FormatStrW(LoadStrW(IDS_PLUGINRESETKEYS), Plugin->Name.c_str());
            if (gPrompter->ConfirmError(LoadStrW(IDS_INFOTITLE), msg.c_str()).type == PromptResult::kOk)
            {
                Reset = TRUE;
                PostMessage(HWindow, WM_COMMAND, IDCANCEL, 0);
            }
            return 0;
        }
        }
        break;
    }

    case WM_NOTIFY:
    {
        if (wParam == IDL_COMMANDS)
        {
            switch (((LPNMHDR)lParam)->code)
            {
            case LVN_ITEMCHANGED:
            {
                int i;
                for (i = 0; i < ListView_GetItemCount(HListView); i++)
                {
                    CPluginMenuItem* item = GetItem(i);
                    if (item == NULL || item->Type == pmitStartSubmenu)
                    {
                        // clear SELECTION
                        ListView_SetItemState(HListView, i, 0, LVIS_SELECTED);
                    }
                }

                EnableButtons();
                return 0;
            }
            }
        }
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CArchiveUpdateDlg
//

CArchiveUpdateDlg::CArchiveUpdateDlg(HWND hParent, CFileTimeStamps* fileStamps, CFilesWindow* panel)
    : CCommonDialog(HLanguage, IDD_ARCHIVEUPDATE, IDD_ARCHIVEUPDATE, hParent)
{
    FileStamps = fileStamps;
    Panel = panel;
}

void CArchiveUpdateDlg::EnableButtons()
{
    int sel = (int)SendMessage(GetDlgItem(HWindow, IDL_UPDATEDFILES), LB_GETSELCOUNT, 0, 0);

    HWND focus = GetFocus();
    BOOL changeFocus = FALSE;
    if (GetDlgItem(HWindow, IDB_COPYSELTO) == focus && sel == 0)
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_COPYSELTO), sel != 0);
    if (GetDlgItem(HWindow, IDB_IGNORESEL) == focus && sel == 0)
        changeFocus = TRUE;
    EnableWindow(GetDlgItem(HWindow, IDB_IGNORESEL), sel != 0);
    if (changeFocus)
    {
        PostMessage(focus, BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
        focus = GetDlgItem(HWindow, IDOK);
        PostMessage(focus, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
        SetFocus(focus);
    }
}

INT_PTR
CArchiveUpdateDlg::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CArchiveUpdateDlg::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        SetDlgItemTextW(HWindow, IDT_ARCHIVENAME, FileStamps->GetZIPFile());
        HWND list = GetDlgItem(HWindow, IDL_UPDATEDFILES);
        FileStamps->AddFilesToListBox(list);
        SendMessage(list, LB_SETSEL, TRUE, -1);
        PostMessage(HWindow, WM_COMMAND, MAKELONG(IDL_UPDATEDFILES, LBN_SELCHANGE), (LPARAM)list);
        break;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDL_UPDATEDFILES:
        {
            if (HIWORD(wParam) == LBN_SELCHANGE)
            {
                EnableButtons();
            }
            break;
        }

        case IDCANCEL:
        {
            if (SendMessage(GetDlgItem(HWindow, IDL_UPDATEDFILES), LB_GETCOUNT, 0, 0) != 0)
            { // only if there are some files in the listbox
                if (gPrompter->AskYesNo(LoadStrW(IDS_QUESTION), LoadStrW(IDS_ARCREALLYIGNOREALL)).type != PromptResult::kYes)
                {
                    return 0; // cancel of cancel
                }
            }
            break;
        }

        case IDB_COPYSELTO:
        {
            HWND list = GetDlgItem(HWindow, IDL_UPDATEDFILES);
            int selCount = (int)SendMessage(list, LB_GETSELCOUNT, 0, 0);
            if (selCount > 0)
            {
                std::unique_ptr<int[]> indexes = std::make_unique<int[]>(selCount); // RAII: auto-deleted
                SendMessage(list, LB_GETSELITEMS, selCount, (LPARAM)indexes.get());
                IntSort(indexes.get(), 0, selCount - 1); // indexes may not be sorted, so sort them just in case

                std::wstring path = FileStamps->GetZIPFile();
                const wchar_t* initPath = NULL;
                if (!path.empty() && CutDirectory(path.data()))
                {
                    path.resize(wcslen(path.c_str()));
                    initPath = path.c_str();
                }
                if (Panel->CheckPath(TRUE, initPath) != ERROR_SUCCESS)
                    initPath = NULL;

                // let the selected files be copied
                FileStamps->CopyFilesTo(HWindow, indexes.get(), selCount, initPath);
            }
            return 0;
        }

        case IDB_IGNORESEL:
        {
            HWND list = GetDlgItem(HWindow, IDL_UPDATEDFILES);
            int selCount = (int)SendMessage(list, LB_GETSELCOUNT, 0, 0);
            if (selCount > 0)
            {
                if (gPrompter->AskYesNo(LoadStrW(IDS_QUESTION), LoadStrW(IDS_ARCREALLYIGNORESEL)).type == PromptResult::kYes)
                {
                    std::unique_ptr<int[]> indexes = std::make_unique<int[]>(selCount); // RAII: auto-deleted
                    SendMessage(list, LB_GETSELITEMS, selCount, (LPARAM)indexes.get());
                    IntSort(indexes.get(), 0, selCount - 1);     // indexes may not be sorted, so sort them just in case
                    FileStamps->Remove(indexes.get(), selCount); // remove selected files

                    // refill the listbox
                    SendMessage(list, LB_RESETCONTENT, 0, 0);
                    FileStamps->AddFilesToListBox(list);
                    PostMessage(HWindow, WM_COMMAND, MAKELONG(IDL_UPDATEDFILES, LBN_SELCHANGE), (LPARAM)list);

                    if (SendMessage(list, LB_GETCOUNT, 0, 0) == 0) // this was "ignore all"
                    {
                        PostMessage(HWindow, WM_COMMAND, IDCANCEL, 0);
                    }
                }
            }
            return 0;
        }
        }
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPageConfirmations
//

// used only to suppress quick search in the tree view
class CMyTreeView : public CWindow
{
public:
    CMyTreeView(HWND hDlg, int ctrlID) : CWindow(hDlg, ctrlID) {}

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        if (uMsg == WM_CHAR)
        {
            PostMessage(GetParent(HWindow), WM_USER_CHAR, wParam, lParam);
            return 0;
        }
        return CWindow::WindowProc(uMsg, wParam, lParam);
    }
};

CCfgPageConfirmations::CCfgPageConfirmations()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_CONFIRMATIONS, IDD_CFGPAGE_CONFIRMATIONS, PSP_USETITLE, NULL),
      List(20, 5)
{
    HTreeView = NULL;
    DisableNotification = FALSE;
}

void CCfgPageConfirmations::SetItemChecked(HTREEITEM hTreeItem, BOOL checked)
{
    TVITEM item;
    item.mask = TVIF_HANDLE | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
    item.hItem = hTreeItem;
    item.iImage = checked ? 1 : 0;
    item.iSelectedImage = item.iImage;
    TreeView_SetItem(HTreeView, &item);
}

//BOOL
//CCfgPageConfirmations::GetItemChecked(HTREEITEM hTreeItem)
//{
//  TVITEM item;
//  item.mask = TVIF_HANDLE | TVIF_IMAGE;
//  item.hItem = hTreeItem;
//  TreeView_GetItem(HTreeView, &item);
//  return item.iImage = 1;
//}

void CCfgPageConfirmations::Transfer(CTransferInfo& ti)
{
    DisableNotification = TRUE;
    int i;
    for (i = 0; i < List.Count; i++)
    {
        CConfirmationItem* cnfrm = &List[i];
        if (ti.Type == ttDataToWindow)
        {
            cnfrm->Checked = *cnfrm->Variable;
            SetItemChecked(cnfrm->HTreeItem, cnfrm->Checked);
        }
        else
        {
            *cnfrm->Variable = cnfrm->Checked;
        }
    }
    DisableNotification = FALSE;
}

HTREEITEM
CCfgPageConfirmations::AddItem(HTREEITEM hParent, int iImage, int textResID, int* value)
{
    TVINSERTSTRUCTW tvis;
    tvis.hParent = hParent;
    tvis.hInsertAfter = TVI_LAST;
    tvis.item.mask = TVIF_TEXT | TVIF_STATE; // | TVIF_PARAM;
    tvis.item.state = 0;
    if (iImage != -1)
    {
        tvis.item.mask |= TVIF_IMAGE | TVIF_SELECTEDIMAGE;
        tvis.item.iImage = iImage;
        tvis.item.iSelectedImage = iImage;
        tvis.item.state |= TVIS_EXPANDED;
    }

    std::wstring itemText = LoadStrOwned(textResID);
    tvis.item.pszText = itemText.data();
    tvis.item.stateMask = tvis.item.state;

    HTREEITEM ret = (HTREEITEM)SendMessageW(HTreeView, TVM_INSERTITEMW, 0, (LPARAM)&tvis);
    if (iImage == -1)
    {
        CConfirmationItem item;
        item.HTreeItem = ret;
        item.Variable = value;
        item.Checked = 0;
        List.Add(item); // put the leaf handles into an array for easy access
    }
    return ret;
}

void CCfgPageConfirmations::InitTree()
{
    // Confirm On
    HConfirmOn = AddItem(NULL, 2, IDS_CNFRM_CONFIRMON, NULL);
    HTREEITEM hFirst = AddItem(HConfirmOn, -1, IDS_CNFRM_FILEDIRDEL, &Configuration.CnfrmFileDirDel);
    AddItem(HConfirmOn, -1, IDS_CNFRM_NEDIRDEL, &Configuration.CnfrmNEDirDel);
    AddItem(HConfirmOn, -1, IDS_CNFRM_FILEOVER, &Configuration.CnfrmFileOver);
    AddItem(HConfirmOn, -1, IDS_CNFRM_SHFILEDEL, &Configuration.CnfrmSHFileDel);
    AddItem(HConfirmOn, -1, IDS_CNFRM_SHDIRDEL, &Configuration.CnfrmSHDirDel);
    AddItem(HConfirmOn, -1, IDS_CNFRM_SHFILEOVER, &Configuration.CnfrmSHFileOver);
    AddItem(HConfirmOn, -1, IDS_CNFRM_DIRALREADYEXISTS, &Configuration.CnfrmDirOver);
    AddItem(HConfirmOn, -1, IDS_CNFRM_NTFSPRESS, &Configuration.CnfrmNTFSPress);
    AddItem(HConfirmOn, -1, IDS_CNFRM_NTFSCRYPT, &Configuration.CnfrmNTFSCrypt);
    AddItem(HConfirmOn, -1, IDS_CNFRM_DAD, &Configuration.CnfrmDragDrop);
    AddItem(HConfirmOn, -1, IDS_CNFRM_UMDIFFDLG, &Configuration.CnfrmShowNamesToCompare);
    AddItem(HConfirmOn, -1, IDS_CNFRM_DSTIGNORED, &Configuration.CnfrmDSTShiftsIgnored);
    AddItem(HConfirmOn, -1, IDS_CNFRM_DSTCANIGN, &Configuration.CnfrmDSTShiftsOccured);

    // Show message
    HShowMessage = AddItem(NULL, 3, IDS_CNFRM_SHOWMESSAGE, NULL);
    AddItem(HShowMessage, -1, IDS_CNFRM_CLOSEARCHIVE, &Configuration.CnfrmCloseArchive);
    AddItem(HShowMessage, -1, IDS_CNFRM_CLOSEFIND, &Configuration.CnfrmCloseFind);
    AddItem(HShowMessage, -1, IDS_CNFRM_STOPFIND, &Configuration.CnfrmStopFind);
    AddItem(HShowMessage, -1, IDS_CNFRM_CREATEPATH, &Configuration.CnfrmCreatePath);
    AddItem(HShowMessage, -1, IDS_CNFRM_ALWAYSONTOP, &Configuration.CnfrmAlwaysOnTop);
    AddItem(HShowMessage, -1, IDS_CNFRM_ONSALCLOSE, &Configuration.CnfrmOnSalClose);
    AddItem(HShowMessage, -1, IDS_CNFRM_ONSENDEMAIL, &Configuration.CnfrmSendEmail);
    AddItem(HShowMessage, -1, IDS_CNFRM_ONADDTOARCHIVE, &Configuration.CnfrmAddToArchive);
    AddItem(HShowMessage, -1, IDS_CNFRM_ONCREATEDIR, &Configuration.CnfrmCreateDir);
    AddItem(HShowMessage, -1, IDS_CNFRM_COPYMOVEOPTNS, &Configuration.CnfrmCopyMoveOptionsNS);

    // select the first usable item
    TreeView_Select(HTreeView, hFirst, TVGN_CARET);
}

HIMAGELIST
CCfgPageConfirmations::CreateImageList()
{
    int iconSize = GetIconSizePx(ICONSIZE_16);
    HIMAGELIST hIL = CreateCheckboxImagelist(iconSize);

    HICON hIcon;
    LoadIconWithScaleDown(NULL, (PCWSTR)IDI_EXCLAMATION, iconSize, iconSize, &hIcon);
    ImageList_AddIcon(hIL, hIcon);
    DestroyIcon(hIcon);

    LoadIconWithScaleDown(NULL, (PCWSTR)IDI_QUESTION, iconSize, iconSize, &hIcon);
    ImageList_AddIcon(hIL, hIcon);
    DestroyIcon(hIcon);

    return hIL;
}

int CCfgPageConfirmations::FindInList(HTREEITEM hTreeItem)
{
    int i;
    for (i = 0; i < List.Count; i++)
    {
        if (List[i].HTreeItem == hTreeItem)
            return i;
    }
    return -1;
}

void CCfgPageConfirmations::ChangeSelected()
{
    HTREEITEM hSelected = TreeView_GetSelection(HTreeView);
    if (hSelected != NULL)
    {
        int index = FindInList(hSelected);
        if (index != -1)
        {
            List[index].Checked = !List[index].Checked;
            SetItemChecked(hSelected, List[index].Checked);
        }
    }
}

INT_PTR
CCfgPageConfirmations::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        CMyTreeView* treeView = new CMyTreeView(HWindow, IDC_CNFRM_TREE);
        HTreeView = treeView->HWindow;

        // DWORD style = GetWindowLongPtr(HTreeView, GWL_STYLE);
        // style |= TVS_CHECKBOXES;
        // SetWindowLongPtr(HTreeView, GWL_STYLE, style);

        HImageList = CreateImageList();
        TreeView_SetImageList(HTreeView, HImageList, TVSIL_NORMAL);
        InitTree();

        // dialog elements should stretch with the dialog size, set split controls
        ElasticVerticalLayout(1, IDC_CNFRM_TREE);

        break;
    }

    case WM_DESTROY:
    {
        // according to MSDN, TreeView does not destroy the image list, but the W2K checked build complains
        // during the following ImageList_Destroy call, so remove the image list just to be safe
        if (HTreeView != NULL)
            TreeView_SetImageList(HTreeView, NULL, TVSIL_NORMAL);
        if (HImageList != NULL)
        {
            ImageList_Destroy(HImageList);
            HImageList = NULL;
        }
        break;
    }

    // space on the item
    case WM_USER_CHAR:
    {
        if (wParam == ' ')
            ChangeSelected();
        break;
    }

    case WM_NOTIFY:
    {
        if (DisableNotification)
            break;

        if (wParam == IDC_CNFRM_TREE)
        {
            LPNMHDR nmh = (LPNMHDR)lParam;
            switch (nmh->code)
            {
            // mouse click on an unselected item -> toggle checkbox
            case TVN_SELCHANGED:
            {
                LPNMTREEVIEW pnmtv = (LPNMTREEVIEW)lParam;
                if (pnmtv->action == TVC_BYMOUSE)
                    ChangeSelected();
                break;
            }

            // mouse click on a selected item -> toggle checkbox
            case NM_CLICK:
            case NM_DBLCLK:
            {
                HTREEITEM hSelected = TreeView_GetSelection(HTreeView);
                if (hSelected != NULL)
                {
                    DWORD pos = GetMessagePos();
                    TVHITTESTINFO hti;
                    hti.pt.x = GET_X_LPARAM(pos);
                    hti.pt.y = GET_Y_LPARAM(pos);
                    ScreenToClient(HTreeView, &hti.pt);
                    HTREEITEM hHit = TreeView_HitTest(HTreeView, &hti);
                    if (hHit == hSelected && (hti.flags & TVHT_ONITEM) != 0)
                        ChangeSelected();
                }
                break;
            }
            }
        }
        break;
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPageDrives
//

CCfgPageDrives::CCfgPageDrives(BOOL focusIfPathIsInaccessibleGoTo)
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_DRIVES, IDD_CFGPAGE_DRIVES, PSP_USETITLE, NULL)
{
    IfPathIsInaccessibleGoToChanged = FALSE;
    FocusIfPathIsInaccessibleGoTo = focusIfPathIsInaccessibleGoTo;
}

void CCfgPageDrives::Transfer(CTransferInfo& ti)
{
    ti.CheckBox(IDC_DRVSPEC_FLOPPYMON, Configuration.DrvSpecFloppyMon);
    ti.CheckBox(IDC_DRVSPEC_FLOPPYSIMPLE, Configuration.DrvSpecFloppySimple);
    ti.CheckBox(IDC_DRVSPEC_REMOVABLEMON, Configuration.DrvSpecRemovableMon);
    ti.CheckBox(IDC_DRVSPEC_REMOVABLESIMPLE, Configuration.DrvSpecRemovableSimple);
    ti.CheckBox(IDC_DRVSPEC_FIXEDMON, Configuration.DrvSpecFixedMon);
    ti.CheckBox(IDC_DRVSPEC_FIXEDSIMPLE, Configuration.DrvSpecFixedSimple);
    ti.CheckBox(IDC_DRVSPEC_CDROMMON, Configuration.DrvSpecCDROMMon);
    ti.CheckBox(IDC_DRVSPEC_CDROMSIMPLE, Configuration.DrvSpecCDROMSimple);
    ti.CheckBox(IDC_DRVSPEC_REMOTEMON, Configuration.DrvSpecRemoteMon);
    ti.CheckBox(IDC_DRVSPEC_REMOTESIMPLE, Configuration.DrvSpecRemoteSimple);
    ti.CheckBox(IDC_DRVSPEC_REMOTEACT, Configuration.DrvSpecRemoteDoNotRefreshOnAct);
    if (ti.Type == ttDataToWindow)
    {
        // Fetch wide so a non-ASCII My-Documents/username path (the
        // IfPathIsInaccessibleGoToIsMyDocs=TRUE default) displays correctly instead of
        // mangling through the old GetIfPathIsInaccessibleGoTo -> WideToAnsi round trip.
        std::wstring path;
        GetIfPathIsInaccessibleGoToW(path);
        SetDlgItemTextW(HWindow, IDE_DRVSPEC_ONERRGOTO, path.c_str());
        IfPathIsInaccessibleGoToChanged = FALSE;
    }
    else
    {
        if (IfPathIsInaccessibleGoToChanged) // change only if the user actually edited the path
        {
            const std::wstring newPathW =
                GetWindowTextStringW(GetDlgItem(HWindow, IDE_DRVSPEC_ONERRGOTO));
            std::wstring path;
            GetIfPathIsInaccessibleGoToW(path, TRUE);
            if (IsTheSamePath(path.c_str(), newPathW.c_str())) // user wants to go to My Documents
            {
                Configuration.IfPathIsInaccessibleGoToIsMyDocs = TRUE;
                Configuration.IfPathIsInaccessibleGoTo.clear();
            }
            else
            {
                Configuration.IfPathIsInaccessibleGoTo = newPathW;
                Configuration.IfPathIsInaccessibleGoToIsMyDocs = FALSE;
            }
        }
    }
}

INT_PTR
CCfgPageDrives::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_PAINT:
    {
        // Horrible mess - I need a message that arrives
        // after WM_INITDIALOG so we can set the focus
        // hopefully this will survive until the next Salamander version :-)
        if (FocusIfPathIsInaccessibleGoTo)
        {
            SendMessage(HWindow, WM_NEXTDLGCTL, (WPARAM)GetDlgItem(HWindow, IDE_DRVSPEC_ONERRGOTO), TRUE);
            FocusIfPathIsInaccessibleGoTo = FALSE;
        }
        break;
    }

    case WM_COMMAND:
    {
        if (LOWORD(wParam) == IDB_BROWSECOMMAND)
        {
            // wide: same GetTargetDirectory narrowing fixed at
            // the sibling dialogs. This dialog's own Transfer() already handles
            // IDE_DRVSPEC_ONERRGOTO wide via ti.EditLineW - GetDlgItemTextW/
            // SetDlgItemTextW here are safe for the same reason (standard child controls are
            // always wide-registered by USER32 regardless of the dialog's own class), and
            // bring this handler in line with Transfer()'s existing treatment of the same
            // control.
            const std::wstring initDirW =
                GetWindowTextStringW(GetDlgItem(HWindow, IDE_DRVSPEC_ONERRGOTO));
            std::wstring pathW;
            if (GetTargetDirectoryW(HWindow, HWindow, LoadStrW(IDS_BROWSEONERRGOTOTITLE),
                                    LoadStrW(IDS_BROWSEONERRGOTOTEXT), pathW, FALSE, initDirW.c_str()))
            {
                SetDlgItemTextW(HWindow, IDE_DRVSPEC_ONERRGOTO, pathW.c_str());
            }
        }
        if (HIWORD(wParam) == EN_CHANGE && LOWORD(wParam) == IDE_DRVSPEC_ONERRGOTO)
            IfPathIsInaccessibleGoToChanged = TRUE;
        break;
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPageViewEdit
//

CCfgPageViewEdit::CCfgPageViewEdit()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_VIEWEDIT /*, empty page has no help */, PSP_USETITLE, NULL)
{
}

//
// ****************************************************************************
// CCfgPageViewers
//

CCfgPageViewers::CCfgPageViewers(BOOL alternative)
    // CCommonPropSheetPage's title is TCHAR*; LoadStr is permanently narrow.
    : CCommonPropSheetPage(alternative ?
                                        LoadStrW(IDS_ALTVIEWERS)
                                        : NULL,
                           HLanguage, IDD_CFGPAGE_VIEWERS, IDD_CFGPAGE_VIEWERS, PSP_USETITLE, NULL),
      ViewerMasks(10, 5)
{
    Alternative = alternative;
    SourceViewerMasks = Alternative ? MainWindow->AltViewerMasks : MainWindow->ViewerMasks;
    ViewerMasks.Load(*SourceViewerMasks);
    DisableNotification = FALSE;
    EditLB = NULL;
}

void CCfgPageViewers::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPageViewers::Transfer()");
    if (ti.Type == ttDataToWindow)
    {
        Dirty = FALSE;
        // populate the combo box with viewers
        HWND hCombo = GetDlgItem(HWindow, IDC_VIEW_TYPE);
        SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)LoadStrOwned(IDS_VIEWER_EXTERNAL).c_str());
        SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)LoadStrOwned(IDS_VIEWER_INTERNAL).c_str());
        int count = 0;
        int index;
        while ((index = Plugins.GetViewerIndex(count++)) != -1) // while "file viewer" plug-ins exist
        {
            CPluginData* p = Plugins.Get(index);
            if (p != NULL)
            {
                const std::wstring displayName = p->GetDisplayName();
                SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)displayName.c_str());
            }
            else
                TRACE_E("Unexpected situation in CCfgPageViewers::Transfer().");
        }

        // populate the list of viewers
        int i;
        for (i = 0; i < ViewerMasks.Count; i++)
            EditLB->AddItem((INT_PTR)ViewerMasks[i]);
        DisableNotification = TRUE;
        EditLB->SetCurSel(0);
        DisableNotification = FALSE;
        LoadControls();
        EnableControls();
    }
    else
    {
        MainWindow->EnterViewerMasksCS();
        SourceViewerMasks->Load(ViewerMasks);
        MainWindow->MarkFileChoicesChanged();
        MainWindow->LeaveViewerMasksCS();
    }
}

void CCfgPageViewers::Validate(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPageViewers::Validate()");
    if (Dirty)
    {
        int i;
        for (i = 0; i < ViewerMasks.Count; i++)
        {
            CMaskGroup masks(ViewerMasks[i]->Masks->GetMasksString());
            int errorPos1, errorPos2;
            const wchar_t* forbiddenChar = wcschr(masks.GetMasksString(), '|');
            if (forbiddenChar != NULL || !masks.PrepareMasks(errorPos1))
            {
                if (forbiddenChar != NULL)
                    errorPos1 = (int)(forbiddenChar - masks.GetMasksString());
                EditLB->SetCurSel(i);
                gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_INCORRECTSYNTAX));
                ti.ErrorOn(IDL_FILEMASKS);
                PostMessage(HWindow, WM_USER_EDIT, errorPos1, errorPos1 + 1);
                return;
            }

            CViewerMasksItem* item = ViewerMasks[i];
            if (item->ViewerType == VIEWER_EXTERNAL)
            {
                if (!ValidateCommandFile(HWindow, item->Command.c_str(), errorPos1, errorPos2))
                {
                    EditLB->SetCurSel(i);
                    ti.ErrorOn(IDE_COMMAND);
                    PostMessage(GetDlgItem(HWindow, IDE_COMMAND), EM_SETSEL,
                                errorPos1, errorPos2);
                    return;
                }
                if (!ValidateArguments(HWindow, item->Arguments.c_str(), errorPos1, errorPos2))
                {
                    EditLB->SetCurSel(i);
                    ti.ErrorOn(IDE_ARGUMENTS);
                    PostMessage(GetDlgItem(HWindow, IDE_ARGUMENTS), EM_SETSEL,
                                errorPos1, errorPos2);
                    return;
                }
                if (!ValidateInitDir(HWindow, item->InitDir.c_str(), errorPos1, errorPos2))
                {
                    EditLB->SetCurSel(i);
                    ti.ErrorOn(IDE_INITDIR);
                    PostMessage(GetDlgItem(HWindow, IDE_INITDIR), EM_SETSEL,
                                errorPos1, errorPos2);
                    return;
                }
            }
        }
    }
}

void CCfgPageViewers::LoadControls()
{
    CALL_STACK_MESSAGE1("CCfgPageViewers::LoadControls()");
    INT_PTR itemID;
    EditLB->GetCurSelItemID(itemID);
    BOOL empty = FALSE;
    if (itemID == -1)
        empty = TRUE;

    CViewerMasksItem* item = NULL;
    if (!empty)
        item = (CViewerMasksItem*)itemID;
    DisableNotification = TRUE;

    int type = item == NULL ? 2 : item->ViewerType;
    int cmbSel = -1;
    switch (type)
    {
    case VIEWER_EXTERNAL:
        cmbSel = 0;
        break;
    case VIEWER_INTERNAL:
        cmbSel = 1;
        break;

    default:
    {
        if (type < 0)
        {
            cmbSel = Plugins.GetViewerCount(-type - 1);
            if (cmbSel != -1)
                cmbSel += 2;
        }
    }
    }
    SendDlgItemMessage(HWindow, IDC_VIEW_TYPE, CB_SETCURSEL, cmbSel, 0);
    SendMessageW(GetDlgItem(HWindow, IDE_COMMAND), WM_SETTEXT, 0,
                 (LPARAM)(empty ? L"" : item->Command.c_str()));
    SendMessageW(GetDlgItem(HWindow, IDE_ARGUMENTS), WM_SETTEXT, 0,
                 (LPARAM)(empty ? L"" : item->Arguments.c_str()));
    SendMessage(GetDlgItem(HWindow, IDE_ARGUMENTS), EM_SETSEL, 0, -1); // so the browse overwrites the content
    SendMessageW(GetDlgItem(HWindow, IDE_INITDIR), WM_SETTEXT, 0,
                 (LPARAM)(empty ? L"" : item->InitDir.c_str()));
    SendMessage(GetDlgItem(HWindow, IDE_INITDIR), EM_SETSEL, 0, -1); // so the browse overwrites the content
    DisableNotification = FALSE;
}

void CCfgPageViewers::StoreControls()
{
    CALL_STACK_MESSAGE1("CCfgPageViewers::StoreControls()");
    int index;
    EditLB->GetCurSel(index);
    if (!DisableNotification && index >= 0 && index < EditLB->GetCount())
    {
        Dirty = TRUE;
        CViewerMasksItem* item = ViewerMasks[index];

        const std::wstring command = GetWindowTextStringW(GetDlgItem(HWindow, IDE_COMMAND));
        const std::wstring arguments = GetWindowTextStringW(GetDlgItem(HWindow, IDE_ARGUMENTS));
        const std::wstring initdir = GetWindowTextStringW(GetDlgItem(HWindow, IDE_INITDIR));
        item->Set(item->Masks->GetMasksString(), command.c_str(), arguments.c_str(), initdir.c_str());

        int cmbSel = (int)SendDlgItemMessage(HWindow, IDC_VIEW_TYPE, CB_GETCURSEL, 0, 0);
        int type;
        switch (cmbSel)
        {
        case 0:
            type = VIEWER_EXTERNAL;
            break;
        case 1:
            type = VIEWER_INTERNAL;
            break;

        default:
        {
            type = Plugins.GetViewerIndex(cmbSel - 2);
            if (type != -1)
                type = -type - 1;
            else
            {
                TRACE_E("Unexpected situation in CCfgPageViewers::StoreControls().");
                type = VIEWER_INTERNAL;
            }
            break;
        }
        }
        item->ViewerType = type;
    }
}

void CCfgPageViewers::EnableControls()
{
    CALL_STACK_MESSAGE1("CCfgPageViewers::EnableControls()");
    BOOL validItem = TRUE;
    INT_PTR itemID;
    EditLB->GetCurSelItemID(itemID);
    if (itemID == -1)
        validItem = FALSE;

    EnableWindow(GetDlgItem(HWindow, IDC_VIEW_TYPE), validItem);

    int type = (int)SendDlgItemMessage(HWindow, IDC_VIEW_TYPE, CB_GETCURSEL, 0, 0);
    BOOL external = (type == VIEWER_EXTERNAL);
    EnableWindow(GetDlgItem(HWindow, IDE_COMMAND), validItem & external);
    EnableWindow(GetDlgItem(HWindow, IDE_ARGUMENTS), validItem & external);
    EnableWindow(GetDlgItem(HWindow, IDE_INITDIR), validItem & external);

    EnableWindow(GetDlgItem(HWindow, IDB_BROWSECOMMAND), validItem & external);
    EnableWindow(GetDlgItem(HWindow, IDB_BROWSEARGUMENTS), validItem & external);
    EnableWindow(GetDlgItem(HWindow, IDB_BROWSEINITDIR), validItem & external);
}

INT_PTR
CCfgPageViewers::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CCfgPageViewers::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);

    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        EditLB = new CEditListBox(HWindow, IDL_FILEMASKS);
        if (EditLB == NULL)
            TRACE_E(LOW_MEMORY);
        else
        {
            EditLB->MakeHeader(IDS_MASKSHDR);
            EditLB->EnableDrag(::GetParent(HWindow));
        }
        ChangeToArrowButton(HWindow, IDB_BROWSECOMMAND);
        ChangeToArrowButton(HWindow, IDB_BROWSEARGUMENTS);
        ChangeToArrowButton(HWindow, IDB_BROWSEINITDIR);

        // dialog elements should stretch with the dialog size, set split controls
        ElasticVerticalLayout(1, IDL_FILEMASKS);

        break;
    }

    case WM_USER_EDIT:
    {
        SetFocus(GetDlgItem(HWindow, IDL_FILEMASKS));
        EditLB->OnBeginEdit((int)wParam, (int)lParam);
        return 0;
    }

    case WM_COMMAND:
    {
        if (HIWORD(wParam) == EN_CHANGE || (LOWORD(wParam) == IDC_VIEW_TYPE && HIWORD(wParam) == CBN_SELCHANGE))
        {
            EnableControls();
            StoreControls();
        }

        if (LOWORD(wParam) == IDL_FILEMASKS && HIWORD(wParam) == LBN_SELCHANGE)
        {
            EditLB->OnSelChanged();
            LoadControls();
            EnableControls();
        }

        switch (LOWORD(wParam))
        {
        case IDB_BROWSECOMMAND:
        {
            TrackExecuteMenu(HWindow, IDB_BROWSECOMMAND, IDE_COMMAND, FALSE,
                             CommandExecutes, IDS_EXEFILTER);
            return 0;
        }

        case IDB_BROWSEARGUMENTS:
        {
            TrackExecuteMenu(HWindow, IDB_BROWSEARGUMENTS, IDE_ARGUMENTS, FALSE,
                             ArgumentsExecutes);
            return 0;
        }

        case IDB_BROWSEINITDIR:
        {
            TrackExecuteMenu(HWindow, IDB_BROWSEINITDIR, IDE_INITDIR, FALSE,
                             InitDirExecutes);
            return 0;
        }
        }
        break;
    }

    case WM_NOTIFY:
    {
        /*
      LRESULT result;
      if (EditLB->OnWMNotify(lParam, result)) 
      {
        SetWindowLongPtr(HWindow, DWLP_MSGRESULT, result);
        return 0;
      }
*/
        NMHDR* nmhdr = (NMHDR*)lParam;
        switch (nmhdr->idFrom)
        {
        case IDL_FILEMASKS:
        {
            switch (nmhdr->code)
            {
            case EDTLBN_GETDISPINFO:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                if (dispInfo->ToDo == edtlbGetData)
                {
                    *dispInfo->Text = ((CViewerMasksItem*)dispInfo->ItemID)->Masks->GetMasksString();
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);
                    return TRUE;
                }
                else
                {
                    Dirty = TRUE;
                    CViewerMasksItem* item;
                    if (dispInfo->ItemID == -1)
                    {
                        item = new CViewerMasksItem();
                        if (item == NULL)
                        {
                            TRACE_E(LOW_MEMORY);
                            SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                            return TRUE;
                        }
                        ViewerMasks.Add(item);
                        item->Set(dispInfo->Text->c_str(), item->Command.c_str(), item->Arguments.c_str(), item->InitDir.c_str());
                        EditLB->SetItemData((INT_PTR)item);
                    }
                    else
                    {
                        item = (CViewerMasksItem*)dispInfo->ItemID;
                        item->Set(dispInfo->Text->c_str(), item->Command.c_str(), item->Arguments.c_str(), item->InitDir.c_str());
                    }

                    LoadControls();
                    EnableControls();
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                    return TRUE;
                }
                break;
            }
                /*
            case EDTLBN_MOVEITEM:
            {
              EDTLB_DISPINFO *dispInfo = (EDTLB_DISPINFO *)lParam;
              int index;
              EditLB->GetCurSel(index);
              int srcIndex = index;
              int dstIndex = index + (dispInfo->Up ? -1 : 1);

              // Raw swap storage for the memcpy trio below, NOT text. sizeof() is a
              // BYTE count, so this has to stay a byte buffer; the locals sweep widened
              // it, which quietly doubled it to 2*sizeof(CViewerMasksItem).
              char buf[sizeof(CViewerMasksItem)];
              memcpy(buf, ViewerMasks[srcIndex], sizeof(CViewerMasksItem));
              memcpy(ViewerMasks[srcIndex], ViewerMasks[dstIndex], sizeof(CViewerMasksItem));
              memcpy(ViewerMasks[dstIndex], buf, sizeof(CViewerMasksItem));

              SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);  // allow swapping
              return TRUE;
            }
*/
            case EDTLBN_MOVEITEM2:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                int index;
                EditLB->GetCurSel(index);
                int srcIndex = index;
                int dstIndex = dispInfo->NewIndex;

                CViewerMasksItem* tmp = ViewerMasks[srcIndex];

                if (srcIndex < dstIndex)
                {
                    int i;
                    for (i = srcIndex; i < dstIndex; i++)
                        ViewerMasks[i] = ViewerMasks[i + 1];
                }
                else
                {
                    int i;
                    for (i = srcIndex; i > dstIndex; i--)
                        ViewerMasks[i] = ViewerMasks[i - 1];
                }
                ViewerMasks[dstIndex] = tmp;

                // The owner-drawn rows store item pointers, so keep their identities in
                // the same order as the owning array.
                for (int i = 0; i < ViewerMasks.Count; i++)
                    EditLB->SetItemID(i, (INT_PTR)ViewerMasks[i]);

                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow change
                return TRUE;
            }

            case EDTLBN_DELETEITEM:
            {
                int index;
                EditLB->GetCurSel(index);
                ViewerMasks.Delete(index);
                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow deletion
                return TRUE;
            }
            }
            break;
        }
        }
        break;
    }

    case WM_DRAWITEM:
    {
        int idCtrl = (int)wParam;
        if (idCtrl == IDL_FILEMASKS)
        {
            EditLB->OnDrawItem(lParam);
            return TRUE;
        }
        break;
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPageEditors
//

CCfgPageEditors::CCfgPageEditors()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_EDITORS, IDD_CFGPAGE_EDITORS, PSP_USETITLE, NULL),
      EditorMasks(10, 5)
{
    SourceEditorMasks = MainWindow->EditorMasks;
    EditorMasks.Load(*SourceEditorMasks);
    DisableNotification = FALSE;
    EditLB = NULL;
}

void CCfgPageEditors::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPageEditors::Transfer()");
    if (ti.Type == ttDataToWindow)
    {
        Dirty = FALSE;
        int i;
        for (i = 0; i < EditorMasks.Count; i++)
            EditLB->AddItem((INT_PTR)EditorMasks[i]);
        EditLB->SetCurSel(0);
        LoadControls();
        EnableControls();
    }
    else
    {
        SourceEditorMasks->Load(EditorMasks);
        MainWindow->MarkFileChoicesChanged();
    }
}

void CCfgPageEditors::Validate(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPageEditors::Validate()");
    if (Dirty)
    {
        int i;
        for (i = 0; i < EditorMasks.Count; i++)
        {
            CMaskGroup masks(EditorMasks[i]->Masks->GetMasksString());
            int errorPos1, errorPos2;
            if (!masks.PrepareMasks(errorPos1))
            {
                EditLB->SetCurSel(i);
                gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_INCORRECTSYNTAX));
                ti.ErrorOn(IDL_FILEMASKS);
                PostMessage(HWindow, WM_USER_EDIT, errorPos1, errorPos1 + 1);
                return;
            }

            CEditorMasksItem* item = EditorMasks[i];
            if (!ValidateCommandFile(HWindow, item->Command.c_str(), errorPos1, errorPos2))
            {
                EditLB->SetCurSel(i);
                ti.ErrorOn(IDE_COMMAND);
                PostMessage(GetDlgItem(HWindow, IDE_COMMAND), EM_SETSEL,
                            errorPos1, errorPos2);
                return;
            }
            if (!ValidateArguments(HWindow, item->Arguments.c_str(), errorPos1, errorPos2))
            {
                EditLB->SetCurSel(i);
                ti.ErrorOn(IDE_ARGUMENTS);
                PostMessage(GetDlgItem(HWindow, IDE_ARGUMENTS), EM_SETSEL,
                            errorPos1, errorPos2);
                return;
            }
            if (!ValidateInitDir(HWindow, item->InitDir.c_str(), errorPos1, errorPos2))
            {
                EditLB->SetCurSel(i);
                ti.ErrorOn(IDE_INITDIR);
                PostMessage(GetDlgItem(HWindow, IDE_INITDIR), EM_SETSEL,
                            errorPos1, errorPos2);
                return;
            }
        }
    }
}

void CCfgPageEditors::LoadControls()
{
    CALL_STACK_MESSAGE1("CCfgPageEditors::LoadControls()");
    INT_PTR itemID;
    EditLB->GetCurSelItemID(itemID);
    BOOL empty = FALSE;
    if (itemID == -1)
        empty = TRUE;

    CEditorMasksItem* item = NULL;
    if (!empty)
        item = (CEditorMasksItem*)itemID;
    DisableNotification = TRUE;
    SendMessageW(GetDlgItem(HWindow, IDE_COMMAND), WM_SETTEXT, 0,
                 (LPARAM)(empty ? L"" : item->Command.c_str()));
    SendMessageW(GetDlgItem(HWindow, IDE_ARGUMENTS), WM_SETTEXT, 0,
                 (LPARAM)(empty ? L"" : item->Arguments.c_str()));
    SendMessage(GetDlgItem(HWindow, IDE_ARGUMENTS), EM_SETSEL, 0, -1); // so the browse overwrites the content
    SendMessageW(GetDlgItem(HWindow, IDE_INITDIR), WM_SETTEXT, 0,
                 (LPARAM)(empty ? L"" : item->InitDir.c_str()));
    SendMessage(GetDlgItem(HWindow, IDE_INITDIR), EM_SETSEL, 0, -1); // so the browse overwrites the content
    DisableNotification = FALSE;
}

void CCfgPageEditors::StoreControls()
{
    int index;
    EditLB->GetCurSel(index);
    if (!DisableNotification && index >= 0 && index < EditLB->GetCount())
    {
        Dirty = TRUE;
        CEditorMasksItem* item = EditorMasks[index];

        const std::wstring command = GetWindowTextStringW(GetDlgItem(HWindow, IDE_COMMAND));
        const std::wstring arguments = GetWindowTextStringW(GetDlgItem(HWindow, IDE_ARGUMENTS));
        const std::wstring initdir = GetWindowTextStringW(GetDlgItem(HWindow, IDE_INITDIR));
        item->Set(item->Masks->GetMasksString(), command.c_str(), arguments.c_str(), initdir.c_str());
    }
}

void CCfgPageEditors::EnableControls()
{
    CALL_STACK_MESSAGE1("CCfgPageEditors::EnableControls()");
    BOOL validItem = TRUE;
    INT_PTR itemID;
    EditLB->GetCurSelItemID(itemID);
    if (itemID == -1)
        validItem = FALSE;

    EnableWindow(GetDlgItem(HWindow, IDE_COMMAND), validItem);
    EnableWindow(GetDlgItem(HWindow, IDE_ARGUMENTS), validItem);
    EnableWindow(GetDlgItem(HWindow, IDE_INITDIR), validItem);

    EnableWindow(GetDlgItem(HWindow, IDB_BROWSECOMMAND), validItem);
    EnableWindow(GetDlgItem(HWindow, IDB_BROWSEARGUMENTS), validItem);
    EnableWindow(GetDlgItem(HWindow, IDB_BROWSEINITDIR), validItem);
}

INT_PTR
CCfgPageEditors::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CCfgPageEditors::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);

    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        EditLB = new CEditListBox(HWindow, IDL_FILEMASKS);
        if (EditLB == NULL)
            TRACE_E(LOW_MEMORY);
        else
        {
            EditLB->MakeHeader(IDS_MASKSHDR);
            EditLB->EnableDrag(::GetParent(HWindow));
        }
        ChangeToArrowButton(HWindow, IDB_BROWSECOMMAND);
        ChangeToArrowButton(HWindow, IDB_BROWSEARGUMENTS);
        ChangeToArrowButton(HWindow, IDB_BROWSEINITDIR);

        // dialog elements should stretch with the dialog size, set split controls
        ElasticVerticalLayout(1, IDL_FILEMASKS);

        break;
    }

    case WM_USER_EDIT:
    {
        SetFocus(GetDlgItem(HWindow, IDL_FILEMASKS));
        EditLB->OnBeginEdit((int)wParam, (int)lParam);
        return 0;
    }

    case WM_COMMAND:
    {
        if (HIWORD(wParam) == EN_CHANGE || HIWORD(wParam) == BN_CLICKED)
        {
            EnableControls();
            StoreControls();
        }

        if (LOWORD(wParam) == IDL_FILEMASKS && HIWORD(wParam) == LBN_SELCHANGE)
        {
            EditLB->OnSelChanged();
            EnableControls();
            LoadControls();
        }

        switch (LOWORD(wParam))
        {
        case IDB_BROWSECOMMAND:
        {
            TrackExecuteMenu(HWindow, IDB_BROWSECOMMAND, IDE_COMMAND, FALSE,
                             CommandExecutes, IDS_EXEFILTER);
            return 0;
        }

        case IDB_BROWSEARGUMENTS:
        {
            TrackExecuteMenu(HWindow, IDB_BROWSEARGUMENTS, IDE_ARGUMENTS, FALSE,
                             ArgumentsExecutes);
            return 0;
        }

        case IDB_BROWSEINITDIR:
        {
            TrackExecuteMenu(HWindow, IDB_BROWSEINITDIR, IDE_INITDIR, FALSE,
                             InitDirExecutes);
            return 0;
        }
        }
        break;
    }

    case WM_NOTIFY:
    {
        /*
      LRESULT result;
      if (EditLB->OnWMNotify(lParam, result)) 
      {
        SetWindowLongPtr(HWindow, DWLP_MSGRESULT, result);
        return 0;
      }
*/
        NMHDR* nmhdr = (NMHDR*)lParam;
        switch (nmhdr->idFrom)
        {
        case IDL_FILEMASKS:
        {
            switch (nmhdr->code)
            {
            case EDTLBN_GETDISPINFO:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                if (dispInfo->ToDo == edtlbGetData)
                {
                    *dispInfo->Text = ((CEditorMasksItem*)dispInfo->ItemID)->Masks->GetMasksString();
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);
                    return TRUE;
                }
                else
                {
                    Dirty = TRUE;
                    CEditorMasksItem* item;
                    if (dispInfo->ItemID == -1)
                    {
                        item = new CEditorMasksItem();
                        if (item == NULL)
                        {
                            TRACE_E(LOW_MEMORY);
                            SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                            return TRUE;
                        }
                        EditorMasks.Add(item);
                        item->Set(dispInfo->Text->c_str(), item->Command.c_str(), item->Arguments.c_str(), item->InitDir.c_str());
                        EditLB->SetItemData((INT_PTR)item);
                    }
                    else
                    {
                        item = (CEditorMasksItem*)dispInfo->ItemID;
                        item->Set(dispInfo->Text->c_str(), item->Command.c_str(), item->Arguments.c_str(), item->InitDir.c_str());
                    }

                    EnableControls();
                    LoadControls();
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                    return TRUE;
                }
                break;
            }
                /*
            case EDTLBN_MOVEITEM:
            {
              EDTLB_DISPINFO *dispInfo = (EDTLB_DISPINFO *)lParam;
              int index;
              EditLB->GetCurSel(index);
              int srcIndex = index;
              int dstIndex = index + (dispInfo->Up ? -1 : 1);

              // Raw swap storage for the memcpy trio below, NOT text. sizeof() is a
              // BYTE count, so this has to stay a byte buffer; the locals sweep widened
              // it, which quietly doubled it to 2*sizeof(CEditorMasksItem).
              char buf[sizeof(CEditorMasksItem)];
              memcpy(buf, EditorMasks[srcIndex], sizeof(CEditorMasksItem));
              memcpy(EditorMasks[srcIndex], EditorMasks[dstIndex], sizeof(CEditorMasksItem));
              memcpy(EditorMasks[dstIndex], buf, sizeof(CEditorMasksItem));

              SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);  // allow swapping
              return TRUE;
            }
*/
            case EDTLBN_MOVEITEM2:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                int index;
                EditLB->GetCurSel(index);
                int srcIndex = index;
                int dstIndex = dispInfo->NewIndex;

                CEditorMasksItem* tmp = EditorMasks[srcIndex];

                if (srcIndex < dstIndex)
                {
                    int i;
                    for (i = srcIndex; i < dstIndex; i++)
                        EditorMasks[i] = EditorMasks[i + 1];
                }
                else
                {
                    int i;
                    for (i = srcIndex; i > dstIndex; i--)
                        EditorMasks[i] = EditorMasks[i - 1];
                }
                EditorMasks[dstIndex] = tmp;

                // The owner-drawn rows store item pointers, so keep their identities in
                // the same order as the owning array.
                for (int i = 0; i < EditorMasks.Count; i++)
                    EditLB->SetItemID(i, (INT_PTR)EditorMasks[i]);

                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow change
                return TRUE;
            }

            case EDTLBN_DELETEITEM:
            {
                int index;
                EditLB->GetCurSel(index);
                EditorMasks.Delete(index);
                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow deletion
                return TRUE;
            }
            }
            break;
        }
        }
        break;
    }

    case WM_DRAWITEM:
    {
        int idCtrl = (int)wParam;
        if (idCtrl == IDL_FILEMASKS)
        {
            EditLB->OnDrawItem(lParam);
            return TRUE;
        }
        break;
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPageMainWindow
//

CMainWindowIconItem MainWindowIcons[MAINWINDOWICONS_COUNT] =
    {
        {IDI_SALAMANDER, IDS_SALAMANDERICON_DEFAULT}, // default icon
        {IDI_SALAMANDER_RED, IDS_SALAMANDERICON_RED},
        {IDI_SALAMANDER_GREEN, IDS_SALAMANDERICON_GREEN},
        {IDI_SALAMANDER_BLUE, IDS_SALAMANDERICON_BLUE},
        {IDI_APPLICATION_BLUE, IDS_APPLICATIONICON_BLUE},
        {IDI_APPLICATION_GECKO, IDS_APPLICATIONICON_GECKO},
};

CCfgPageMainWindow::CCfgPageMainWindow()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_MAINWINDOW, IDD_CFGPAGE_MAINWINDOW, PSP_USETITLE, NULL)
{
}

void CCfgPageMainWindow::LoadControls()
{
}

void CCfgPageMainWindow::EnableControls()
{
    BOOL usePrefix = IsDlgButtonChecked(HWindow, IDC_TITLEBAR_PREFIX);
    EnableWindow(GetDlgItem(HWindow, IDC_TITLEBAR_PREFIX_TEXT), usePrefix);
}

void CCfgPageMainWindow::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPageMainWindow::Transfer()");

    if (ti.Type == ttDataToWindow)
    {
        int resIDs[3] = {IDS_TITLEBAR_DIRECTORY, IDS_TITLEBAR_COMPOSITE, IDS_TITLEBAR_FULLPATH}; // must correspond with TITLE_BAR_MODE_xxx
        int i;
        for (i = 0; i < 3; i++)
            SendDlgItemMessageW(HWindow, IDC_TITLEBAR_MODE, CB_ADDSTRING, 0, (LPARAM)LoadStrOwned(resIDs[i]).c_str());
    }

    ti.CheckBox(IDC_STATUSAREA, Configuration.StatusArea);
    ti.CheckBox(IDC_SPLASHSCREEN, Configuration.ShowSplashScreen);
    ti.CheckBox(IDC_TITLEBAR_PATH, Configuration.TitleBarShowPath);
    if (ti.Type == ttDataToWindow)
        SendDlgItemMessage(HWindow, IDC_TITLEBAR_MODE, CB_SETCURSEL, Configuration.TitleBarMode, 0);
    else
        Configuration.TitleBarMode = (int)SendDlgItemMessage(HWindow, IDC_TITLEBAR_MODE, CB_GETCURSEL, 0, 0);

    // back up data so we can detect change
    BOOL oldUseTitleBarPrefix = Configuration.UseTitleBarPrefix;
    const std::wstring oldTitleBarPrefix = Configuration.TitleBarPrefix;

    ti.CheckBox(IDC_TITLEBAR_PREFIX, Configuration.UseTitleBarPrefix);
    ti.EditLineW(IDC_TITLEBAR_PREFIX_TEXT, Configuration.TitleBarPrefix);

    if (ti.Type == ttDataFromWindow)
    {
        // if the user changed prefix settings, remove any command line option
        if (Configuration.UseTitleBarPrefix != oldUseTitleBarPrefix ||
            Configuration.UseTitleBarPrefix && Configuration.TitleBarPrefix != oldTitleBarPrefix)
        {
            Configuration.UseTitleBarPrefixForced = FALSE;
            Configuration.TitleBarPrefixForced.clear();
        }
    }


    if (ti.Type == ttDataToWindow)
    {
        EnableControls();
    }
}

void CCfgPageMainWindow::Validate(CTransferInfo& ti)
{
}

BOOL CCfgPageAppearance::InitIconCombobox()
{
    HWND hCombo = GetDlgItem(HWindow, IDC_TITLEBAR_ICON_INDEX);

    // get the position of the original combobox
    RECT r;
    GetWindowRect(hCombo, &r);
    POINT p;
    p.x = r.left;
    p.y = r.top;
    ScreenToClient(HWindow, &p);

    // create the EX version capable of displaying an image list
    HWND hNewCombo = CreateWindowExW(0, WC_COMBOBOXEXW, NULL,
                                     WS_BORDER | WS_CHILD | CBS_DROPDOWNLIST | WS_TABSTOP,
                                     0, 0, 0, (MAINWINDOWICONS_COUNT + 1) * (r.bottom - r.top), // give it some reserve so the list is not clipped on HDPI
                                     HWindow,
                                     NULL,
                                     HInstance,
                                     NULL);
    SetWindowLongPtr(hNewCombo, GWLP_ID, IDC_TITLEBAR_ICON_INDEX);

    // since Vista, if font aliasing is set to Standard, the combobox had aliased font while the rest of the dialog
    // had the classic non-aliased one; set the correct font
    HFONT hFont = (HFONT)SendMessage(hCombo, WM_GETFONT, 0, 0);
    SendMessage(hNewCombo, WM_SETFONT, (WPARAM)hFont, MAKELPARAM(TRUE, 0));

    HIconsList = ImageList_Create(16, 16, GetImageListColorFlags() | ILC_MASK, 0, 1);

    COMBOBOXEXITEMW cbei;
    cbei.mask = CBEIF_TEXT | CBEIF_IMAGE | CBEIF_SELECTEDIMAGE;
    int i;
    for (i = 0; i < MAINWINDOWICONS_COUNT; i++)
    {
        HICON hIcon = LoadIcon(HInstance, MAKEINTRESOURCE(MainWindowIcons[i].IconResID));
        ImageList_AddIcon(HIconsList, hIcon);
        DestroyIcon(hIcon);

        cbei.iItem = i;
        std::wstring itemText = LoadStrOwned(MainWindowIcons[i].TextResID);
        cbei.pszText = itemText.data();
        cbei.iImage = i;
        cbei.iSelectedImage = i;
        SendMessageW(hNewCombo, CBEM_INSERTITEMW, 0, (LPARAM)&cbei);
    }

    SendMessage(hNewCombo, CBEM_SETIMAGELIST, 0, (LPARAM)HIconsList);

    SetWindowPos(hNewCombo, hCombo, p.x, p.y, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    DestroyWindow(hCombo);

    return TRUE;
}

INT_PTR
CCfgPageMainWindow::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_COMMAND:
    {
        if (HIWORD(wParam) == BN_CLICKED)
        {
            EnableControls();
        }
        break;
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPageAppearance
//

CCfgPageAppearance::CCfgPageAppearance()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_APPEARANCE, IDD_CFGPAGE_APPEARANCE, PSP_USETITLE, NULL)
{
    HIconsList = NULL;
    HPanelFont = NULL;
    HConfigurationFont = NULL;
    LocalUseCustomPanelFont = UseCustomPanelFont;
    memcpy(&LocalPanelLogFont, &LogFont, sizeof(LocalPanelLogFont));
    LocalUseCustomConfigurationFont = UseCustomConfigurationFont;
    LocalConfigurationLogFont = UseCustomConfigurationFont ? ConfigurationLogFont : Sally::Appearance::LocalizedDialogFont(Sally::Appearance::SystemDialogFont(0), LanguageID);
    NotificationEnabled = TRUE;
}

CCfgPageAppearance::~CCfgPageAppearance()
{
    if (HIconsList != NULL)
        ImageList_Destroy(HIconsList);
    if (HPanelFont != NULL)
        HANDLES(DeleteObject(HPanelFont));
    if (HConfigurationFont != NULL)
        HANDLES(DeleteObject(HConfigurationFont));
}

void CCfgPageAppearance::LoadControls()
{
    CALL_STACK_MESSAGE1("CCfgPageAppearance::LoadControls()");

    LOGFONT logFont;

    if (LocalUseCustomPanelFont)
        logFont = LocalPanelLogFont;
    else
        GetSystemGUIFont(&logFont);

    HWND hEdit = GetDlgItem(HWindow, IDE_PANELFONT);
    int origHeight = logFont.lfHeight;
    logFont.lfHeight = GetWindowFontHeight(hEdit); // use the edit line's font size for font preview
    if (HPanelFont != NULL)
        HANDLES(DeleteObject(HPanelFont));
    HPanelFont = HANDLES(CreateFontIndirect(&logFont));

    HDC hDC = HANDLES(GetDC(HWindow));
    SendMessage(hEdit, WM_SETFONT, (WPARAM)HPanelFont, MAKELPARAM(TRUE, 0));
    wchar_t buf[LF_FACESIZE + 200];
    // LOGFONT is the SDK's UNICODE-macro-driven typedef; lfFaceName is already
    // WCHAR[32] under _UNICODE, so AnsiToWide (narrow-only) is neither needed nor callable there.
    _snwprintf_s(buf, _TRUNCATE, LoadStrW(IDS_FONTDESCRIPTION),
                MulDiv(-origHeight, 72, GetDeviceCaps(hDC, LOGPIXELSY)),
                logFont.lfFaceName,
                LoadStrW(LocalUseCustomPanelFont ? IDS_FONTDESCRIPTION_CST : IDS_FONTDESCRIPTION_DEF));
    SetWindowTextW(hEdit, buf);

    HANDLES(ReleaseDC(HWindow, hDC));

    LOGFONTW configurationFont = LocalUseCustomConfigurationFont ? LocalConfigurationLogFont : Sally::Appearance::LocalizedDialogFont(Sally::Appearance::SystemDialogFont(0), LanguageID);
    hEdit = GetDlgItem(HWindow, IDE_CONFIGURATIONFONT);
    origHeight = configurationFont.lfHeight;
    configurationFont.lfHeight = GetWindowFontHeight(hEdit);
    if (HConfigurationFont != NULL)
        HANDLES(DeleteObject(HConfigurationFont));
    HConfigurationFont = HANDLES(CreateFontIndirectW(&configurationFont));
    SendMessageW(hEdit, WM_SETFONT, (WPARAM)HConfigurationFont, TRUE);
    hDC = HANDLES(GetDC(HWindow));
    _snwprintf_s(buf, _TRUNCATE, LoadStrW(IDS_FONTDESCRIPTION),
                MulDiv(-origHeight, 72, GetDeviceCaps(hDC, LOGPIXELSY)), configurationFont.lfFaceName,
                LoadStrW(LocalUseCustomConfigurationFont ? IDS_FONTDESCRIPTION_CST : IDS_FONTDESCRIPTION_DEF));
    SetWindowTextW(hEdit, buf);
    HANDLES(ReleaseDC(HWindow, hDC));
}

void CCfgPageAppearance::EnableControls()
{
    BOOL pathInTitle = IsDlgButtonChecked(HWindow, IDC_TITLEBAR_PATH);
    EnableWindow(GetDlgItem(HWindow, IDC_TITLEBAR_MODE), pathInTitle);
}

void CCfgPageAppearance::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPageAppearance::Transfer()");

    if (ti.Type == ttDataToWindow)
    {
        int resIDs[3] = {IDS_THEME_MODE_LIGHT, IDS_THEME_MODE_DARK, IDS_THEME_MODE_SYSTEM}; // must match THEME_MODE_*
        SendDlgItemMessage(HWindow, IDC_THEME_MODE, CB_RESETCONTENT, 0, 0);
        for (int i = 0; i < 3; i++)
            SendDlgItemMessageW(HWindow, IDC_THEME_MODE, CB_ADDSTRING, 0, (LPARAM)LoadStrOwned(resIDs[i]).c_str());
        SendDlgItemMessage(HWindow, IDC_THEME_MODE, CB_SETCURSEL, Configuration.ThemeMode, 0);
        auto fill = [&](int id, const std::vector<std::wstring>& labels) {
            SendDlgItemMessageW(HWindow, id, CB_RESETCONTENT, 0, 0);
            for (const auto& label : labels)
                SendDlgItemMessageW(HWindow, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        };
        fill(IDC_IDENTITY_PALETTE, {LoadStrOwned(IDS_SALAMANDERICON_GREEN), LoadStrOwned(IDS_SALAMANDERICON_RED), LoadStrOwned(IDS_APPLICATIONICON_BLUE), LoadStrOwned(IDS_IDENTITY_ORANGE)});
        fill(IDC_IDENTITY_LETTERING, {LoadStrOwned(IDS_IDENTITY_VECTOR), L"Candara", L"Bahnschrift", L"Corbel", L"Segoe UI", L"Georgia"});
        fill(IDC_IDENTITY_FONT, {L"Segoe UI", L"Corbel", L"Candara", L"Tahoma"});
        fill(IDC_IDENTITY_TONE, {LoadStrOwned(IDS_IDENTITY_COORDINATED), LoadStrOwned(IDS_IDENTITY_SLATE), LoadStrOwned(IDS_IDENTITY_BLACK)});
        const auto& style = Configuration.Identity;
        for (const auto& pair : {std::pair<int, int>{IDC_IDENTITY_PALETTE, style.Palette}, {IDC_IDENTITY_LETTERING, style.Lettering}, {IDC_IDENTITY_FONT, style.TextFont}, {IDC_IDENTITY_TONE, style.Tone}})
            SendDlgItemMessageW(HWindow, pair.first, CB_SETCURSEL, pair.second, 0);
        SetDlgItemInt(HWindow, IDC_IDENTITY_SHADE, style.Shade, FALSE);
        SendDlgItemMessageW(HWindow, IDC_IDENTITY_SLIDER, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
        SendDlgItemMessageW(HWindow, IDC_IDENTITY_SLIDER, TBM_SETPOS, TRUE, style.Shade);
        SendDlgItemMessageW(HWindow, IDC_IDENTITY_SHADE, EM_LIMITTEXT, 3, 0);
    }

    ti.CheckBox(IDC_FULLROWSELECT, Configuration.FullRowSelect);       // mutually exclusive with FullRowHighlight
    ti.CheckBox(IDC_FULLROWHIGHLIGHT, Configuration.FullRowHighlight); // mutually exclusive with FullRowSelect
    ti.CheckBox(IDC_ICONTINCTURE, Configuration.UseIconTincture);
    ti.CheckBox(IDC_PANELCAPTION, Configuration.ShowPanelCaption);
    ti.CheckBox(IDC_PANELZOOM, Configuration.ShowPanelZoom);
    ti.CheckBox(IDC_SHOWTABBAR, Configuration.ShowTabBar);
    ti.CheckBox(IDC_SINGLECLICK, Configuration.SingleClick);

    ti.EditLineW(IDC_INFOLINECONTENT, Configuration.InfoLineContent);
    ti.EditLine(IDC_THUMBNAILSIZE, Configuration.ThumbnailSize);
    if (ti.Type == ttDataFromWindow)
    {
        Configuration.ThumbnailSize = min(THUMBNAIL_SIZE_MAX, max(THUMBNAIL_SIZE_MIN, Configuration.ThumbnailSize));
        int themeMode = (int)SendDlgItemMessage(HWindow, IDC_THEME_MODE, CB_GETCURSEL, 0, 0);
        if (themeMode < THEME_MODE_LIGHT || themeMode > THEME_MODE_SYSTEM)
            themeMode = THEME_MODE_LIGHT;
        Configuration.ThemeMode = themeMode;
        Configuration.Identity = ReadIdentityControls();
    }
    else
        SendDlgItemMessage(HWindow, IDC_THUMBNAILSIZE, EM_LIMITTEXT, 4, 0);

    int oldMainWindowIconIndex = Configuration.MainWindowIconIndex;
    if (ti.Type == ttDataToWindow)
        SendDlgItemMessage(HWindow, IDC_TITLEBAR_ICON_INDEX, CB_SETCURSEL, Configuration.MainWindowIconIndex, 0);
    else
    {
        Configuration.MainWindowIconIndex = (int)SendDlgItemMessage(HWindow, IDC_TITLEBAR_ICON_INDEX, CB_GETCURSEL, 0, 0);
        if (Configuration.MainWindowIconIndex != oldMainWindowIconIndex)
            Configuration.MainWindowIconIndexForced = -1; // a change occurred, clear any command line option
    }

    if (ti.Type == ttDataToWindow)
    {
        EnableControls();
        LoadControls();
    }

    if (ti.Type == ttDataFromWindow)
    {
        UseCustomPanelFont = LocalUseCustomPanelFont;
        memcpy(&LogFont, &LocalPanelLogFont, sizeof(LocalPanelLogFont));
        UseCustomConfigurationFont = LocalUseCustomConfigurationFont;
        ConfigurationLogFont = LocalConfigurationLogFont;
    }
}

void CCfgPageAppearance::Validate(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPageAppearance::Validate()");
    int shade = 0;
    ti.EditLine(IDC_IDENTITY_SHADE, shade);
    if (!ti.IsGood()) return;
    if (shade < 0 || shade > 100)
    {
        ti.ErrorOn(IDC_IDENTITY_SHADE);
        return;
    }
    HWND hWnd;
    if (ti.GetControl(hWnd, IDC_INFOLINECONTENT))
    {
        const std::wstring buff = GetWindowTextStringW(hWnd);
        int errorPos1, errorPos2;
        if (!ValidateInfoLineItems(HWindow, buff.c_str(), errorPos1, errorPos2))
        {
            ti.ErrorOn(IDC_INFOLINECONTENT);
            PostMessage(hWnd, EM_SETSEL, errorPos1, errorPos2);
            return;
        }
    }
}

Sally::Artwork::IdentityStyle CCfgPageAppearance::ReadIdentityControls()
{
    Sally::Artwork::IdentityStyle style;
    style.Palette = static_cast<int>(SendDlgItemMessageW(HWindow, IDC_IDENTITY_PALETTE, CB_GETCURSEL, 0, 0));
    style.Lettering = static_cast<int>(SendDlgItemMessageW(HWindow, IDC_IDENTITY_LETTERING, CB_GETCURSEL, 0, 0));
    style.TextFont = static_cast<int>(SendDlgItemMessageW(HWindow, IDC_IDENTITY_FONT, CB_GETCURSEL, 0, 0));
    style.Tone = static_cast<int>(SendDlgItemMessageW(HWindow, IDC_IDENTITY_TONE, CB_GETCURSEL, 0, 0));
    BOOL valid = FALSE;
    const UINT shade = GetDlgItemInt(HWindow, IDC_IDENTITY_SHADE, &valid, FALSE);
    if (valid && shade <= 100) style.Shade = static_cast<int>(shade);
    Sally::Artwork::Normalize(style);
    return style;
}

INT_PTR
CCfgPageAppearance::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_HSCROLL:
        if (reinterpret_cast<HWND>(lParam) == GetDlgItem(HWindow, IDC_IDENTITY_SLIDER))
        {
            SetDlgItemInt(HWindow, IDC_IDENTITY_SHADE, static_cast<UINT>(SendDlgItemMessageW(HWindow, IDC_IDENTITY_SLIDER, TBM_GETPOS, 0, 0)), FALSE);
            return TRUE;
        }
        break;
    case WM_INITDIALOG:
    {
        InitIconCombobox();
        ChangeToArrowButton(HWindow, IDC_INFOLINEBROWSE);
        new CButton(HWindow, IDB_PANELFONT, BTF_RIGHTARROW);
        new CButton(HWindow, IDB_CONFIGURATIONFONT, BTF_RIGHTARROW);

        // attach the UpDown control to the edit line
        int resID[] = {IDC_THUMBNAILSIZE, -1};
        int upDownID[] = {IDC_THUMBNAILSIZE_UPDOWN};
        int i;
        for (i = 0; resID[i] != -1; i++)
        {
            HWND hEdit = GetDlgItem(HWindow, resID[i]);
            HWND hWnd = CreateUpDownControl(WS_VISIBLE | WS_CHILD | WS_BORDER | UDS_SETBUDDYINT |
                                                UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS,
                                            0, 0, 0, 0, HWindow, upDownID[i], HInstance,
                                            hEdit, THUMBNAIL_SIZE_MAX, THUMBNAIL_SIZE_MIN, 0);
            // move the UpDown control in the z-order right after the edit line; otherwise
            // drawing the dialog on a slow machine looked odd
            // (the UpDown was drawn only after all the other controls)
            SetWindowPos(hWnd, hEdit, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        }

        break;
    }

    case WM_COMMAND:
    {
        if (LOWORD(wParam) == IDC_IDENTITY_PREVIEW && HIWORD(wParam) == BN_CLICKED)
        {
            const auto draft = ReadIdentityControls();
            CAboutDialog preview(HWindow, &draft);
            preview.Execute();
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_IDENTITY_SHADE && HIWORD(wParam) == EN_CHANGE)
            SendDlgItemMessageW(HWindow, IDC_IDENTITY_SLIDER, TBM_SETPOS, TRUE, ReadIdentityControls().Shade);
        if (HIWORD(wParam) == BN_CLICKED)
        {
            EnableControls();
        }

        if (NotificationEnabled && HIWORD(wParam) == EN_CHANGE && LOWORD(wParam) == IDC_THUMBNAILSIZE)
        {
            // notification about changes in the edit line
            CTransferInfo ti(HWindow, ttDataFromWindow);
            int value;
            ti.EditLine(IDC_THUMBNAILSIZE, value); // the slider enforces the bounds itself
        }

        switch (LOWORD(wParam))
        {
        case IDC_FULLROWSELECT:
        {
            if (IsDlgButtonChecked(HWindow, IDC_FULLROWSELECT) == BST_CHECKED)
                CheckDlgButton(HWindow, IDC_FULLROWHIGHLIGHT, BST_UNCHECKED);
            return 0;
        }

        case IDC_FULLROWHIGHLIGHT:
        {
            if (IsDlgButtonChecked(HWindow, IDC_FULLROWHIGHLIGHT) == BST_CHECKED)
                CheckDlgButton(HWindow, IDC_FULLROWSELECT, BST_UNCHECKED);
            return 0;
        }

        case IDB_PANELFONT:
        case IDB_CONFIGURATIONFONT:
        {
            /* used by the export_mnu.py script which generates salmenu.mnu for the Translator
   keep synchronized with the InsertMenu() call below...
MENU_TEMPLATE_ITEM CfgPageAppearanceMenu[] = 
{
  {MNTT_PB, 0
  {MNTT_IT, IDS_USEDEFAULTFONT
  {MNTT_IT, IDS_USECUSTOMFONT
  {MNTT_PE, 0
};
*/
            HMENU hMenu = CreatePopupMenu();
            const bool configurationFont = LOWORD(wParam) == IDB_CONFIGURATIONFONT;
            BOOL& customFont = configurationFont ? LocalUseCustomConfigurationFont : LocalUseCustomPanelFont;
            LOGFONTW& selectedFont = configurationFont ? LocalConfigurationLogFont : LocalPanelLogFont;
            BOOL cstFont = customFont;
            InsertMenuW(hMenu, 0xFFFFFFFF, cstFont ? 0 : MF_CHECKED | MF_BYCOMMAND | MF_STRING, 1, LoadStrW(IDS_USEDEFAULTFONT));
            InsertMenuW(hMenu, 0xFFFFFFFF, cstFont ? MF_CHECKED : 0 | MF_BYCOMMAND | MF_STRING, 2, LoadStrW(IDS_USECUSTOMFONT));

            TPMPARAMS tpmPar;
            tpmPar.cbSize = sizeof(tpmPar);
            GetWindowRect((HWND)lParam, &tpmPar.rcExclude);
            DWORD cmd = TrackPopupMenuEx(hMenu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_RIGHTBUTTON, tpmPar.rcExclude.right, tpmPar.rcExclude.top,
                                         HWindow, &tpmPar);
            DestroyMenu(hMenu);
            if (cmd != 0)
            {
                if (cmd == 1) // standard font
                {
                    customFont = FALSE;
                    LoadControls();
                }
                if (cmd == 2) // custom font
                {
                    LOGFONTW candidate = selectedFont;
                    CHOOSEFONTW cf;
                    memset(&cf, 0, sizeof(cf));
                    cf.lStructSize = sizeof(cf);
                    cf.hwndOwner = HWindow;
                    cf.lpLogFont = &candidate;
                    cf.iPointSize = 10;
                    cf.Flags = CF_NOVERTFONTS | CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;
                    if (ChooseFontW(&cf) != 0)
                    {
                        selectedFont = candidate;
                        customFont = TRUE;
                        LoadControls();
                    }
                    return 0;
                }
            }
            return 0;
        }

        case IDC_INFOLINEBROWSE:
        {
            TrackExecuteMenu(HWindow, IDC_INFOLINEBROWSE, IDC_INFOLINECONTENT, FALSE,
                             InfoLineContentItems);
            return 0;
        }
        }
        break;
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPageChangeDrive
//

const int DRIVES_COUNT = 'z' - 'a' + 1;
const wchar_t FIRST_DRIVE = 'a'; // use 'A' here if uppercase letters are desired

// restrict the listbox so clicks outside existing items have no effect
class CDriveListBox : public CWindow
{
public:
    CDriveListBox(HWND hDlg, int ctrlID) : CWindow(hDlg, ctrlID) {}

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        switch (uMsg)
        {
        case WM_LBUTTONDOWN:
        {
            if (GetFocus() != HWindow)
                SendMessage(GetParent(HWindow), WM_NEXTDLGCTL, (WPARAM)HWindow, TRUE);
            int index = LOWORD(SendMessage(HWindow, LB_ITEMFROMPOINT, 0,
                                           MAKELPARAM(LOWORD(lParam), HIWORD(lParam))));
            if (index < 0 || index >= DRIVES_COUNT)
                return 0; // nonsense, ignore it

            // ignore clicks outside an item
            RECT r;
            SendMessage(HWindow, LB_GETITEMRECT, index, (LPARAM)&r);
            POINT pt;
            pt.x = LOWORD(lParam);
            pt.y = HIWORD(lParam);
            if (!PtInRect(&r, pt))
                return 0;

            break;
        }

        case WM_LBUTTONDBLCLK:
        {
            SendMessage(HWindow, WM_LBUTTONDOWN, wParam, lParam);
            return 0;
        }
        }
        return CWindow::WindowProc(uMsg, wParam, lParam);
    }
};

CCfgPageChangeDrive::CCfgPageChangeDrive()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_CHANGEDRIVE, IDD_CFGPAGE_CHANGEDRIVE, PSP_USETITLE, NULL)
{
    CharSize.cx = 0;
    CharSize.cy = 0;
}

void CCfgPageChangeDrive::SetDrivesToListbox(int resID, DWORD drives)
{
    HWND hList = GetDlgItem(HWindow, resID);
    int i;
    for (i = 0; i < DRIVES_COUNT; i++)
    {
        BOOL select = (drives & (1 << i)) != 0;
        SendMessage(hList, LB_SETSEL, select, i);
    }
    // focus at the end; move it back to the beginning
    SendMessage(hList, LB_SETCARETINDEX, 0, FALSE);
}

DWORD
CCfgPageChangeDrive::GetDrivesFromListbox(int resID)
{
    HWND hList = GetDlgItem(HWindow, resID);
    DWORD drives = 0;
    int i;
    for (i = 0; i < DRIVES_COUNT; i++)
    {
        BOOL selected = (BOOL)SendMessage(hList, LB_GETSEL, i, 0);
        if (selected)
            drives |= (1 << i);
    }
    return drives;
}

void CCfgPageChangeDrive::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPageChangeDrive::Transfer()");

    ti.CheckBox(IDC_CHD_SHOWMYDOC, Configuration.ChangeDriveShowMyDoc);
    ti.CheckBox(IDC_CHD_SHOWANOTHER, Configuration.ChangeDriveShowAnother);
    ti.CheckBox(IDC_CHD_SHOWNET, Configuration.ChangeDriveShowNet);
    ti.CheckBox(IDC_CHD_SHOWCLOUDSTORAGE, Configuration.ChangeDriveCloudStorage);

    if (ti.Type == ttDataToWindow)
    {
        SetDrivesToListbox(IDL_CHD_DRIVES, Configuration.VisibleDrives);
        SetDrivesToListbox(IDL_CHD_SEPARATORS, Configuration.SeparatedDrives);
        if (Plugins.GetFirstNethoodPluginFSName())
            EnableWindow(GetDlgItem(HWindow, IDC_CHD_SHOWNET), FALSE);
    }
    else
    {
        Configuration.VisibleDrives = GetDrivesFromListbox(IDL_CHD_DRIVES);
        Configuration.SeparatedDrives = GetDrivesFromListbox(IDL_CHD_SEPARATORS);
    }
}

void CCfgPageChangeDrive::InitList(int resID)
{
    HWND hList = GetDlgItem(HWindow, resID);

    RECT r;
    GetWindowRect(hList, &r);

    SendMessage(hList, LB_SETCOLUMNWIDTH, CharSize.cx + 2, 0);
    // set the height according to the controls; LBS_NOINTEGRALHEIGHT is used because with some fonts the height would otherwise be zero
    SendMessage(hList, LB_SETITEMHEIGHT, 0, MAKELPARAM(/*CharSize.cy + 3*/ r.bottom - r.top - 4, 0));
    SendMessage(hList, LB_SETCOUNT, DRIVES_COUNT, 0);
}

void CondenseChangeDriveHintTexts(HWND page)
{
    int staticsArr[] = {IDC_STATIC_6, IDS_CHD_HOTPATHS, IDC_STATIC_7, IDS_CHD_PLUGINS, IDC_STATIC_8, 0};
    CondenseStaticTexts(page, staticsArr);
}

void CondenseKeyboardHintTexts(HWND page)
{
    int staticsArr[] = {IDC_STATIC_2, IDC_KEYBOARD_SHORTCUTS, 0};
    CondenseStaticTexts(page, staticsArr);
}

INT_PTR
CCfgPageChangeDrive::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        CondenseChangeDriveHintTexts(HWindow);

        // store dimensions of the largest character in CharSize
        HFONT hFont = (HFONT)SendDlgItemMessage(HWindow, IDL_CHD_DRIVES, WM_GETFONT, 0, 0);
        HDC hDC = HANDLES(GetDC(HWindow));
        HFONT hOldFont = (HFONT)SelectObject(hDC, hFont);
        wchar_t buff[] = L" :";
        int i;
        for (i = 0; i < DRIVES_COUNT; i++)
        {
            buff[0] = FIRST_DRIVE + i;
            SIZE sz;
            GetTextExtentPoint32W(hDC, buff, 2, &sz);
            if (sz.cx > CharSize.cx || sz.cy > CharSize.cy)
                CharSize = sz;
        }
        SelectObject(hDC, hOldFont);
        HANDLES(ReleaseDC(HWindow, hDC));

        // improved list boxes -- double-click works, clicks outside an item are ignored
        new CDriveListBox(HWindow, IDL_CHD_DRIVES);
        new CDriveListBox(HWindow, IDL_CHD_SEPARATORS);

        // setup listboxes
        InitList(IDL_CHD_DRIVES);
        InitList(IDL_CHD_SEPARATORS);

        // HINTS for Drives, Hot Paths, Plugins
        CHyperLink* hl;
        hl = new CHyperLink(HWindow, IDS_CHD_HOTPATHS, STF_DOTUNDERLINE);
        if (hl != NULL)
            hl->SetActionShowHint(LoadStrW(IDS_CHDHOTPATHS_HINT));
        hl = new CHyperLink(HWindow, IDS_CHD_PLUGINS, STF_DOTUNDERLINE);
        if (hl != NULL)
            hl->SetActionShowHint(LoadStrW(IDS_CHDPLUGINS_HINT));

        break;
    }

    case WM_DRAWITEM:
    {
        LPDRAWITEMSTRUCT lpdis = (LPDRAWITEMSTRUCT)lParam;
        if ((int)lpdis->itemID >= 0 && (int)lpdis->itemID < DRIVES_COUNT)
        {
            RECT r = lpdis->rcItem;
            HDC hDC = lpdis->hDC;

            BOOL selected = (lpdis->itemState & ODS_SELECTED) != 0;
            BOOL focused = (GetFocus() == lpdis->hwndItem);

            DarkModeColors colors;
            BOOL useDark = DarkMode_GetColors(&colors);
            if (useDark)
            {
                FillRectWithColor(hDC, &r, colors.InputBackground);
                if (selected)
                {
                    RECT rr = r;
                    InflateRect(&rr, -1, -1);
                    FillRectWithColor(hDC, &rr, focused ? colors.Highlight : colors.InactiveSelection);
                }

                COLORREF textColor = selected ? (focused ? colors.HighlightText : colors.InputText) : colors.DisabledText;
                SetTextColor(hDC, textColor);
            }
            else
            {
                FillRect(hDC, &r, (HBRUSH)(COLOR_WINDOW + 1));
                if (selected)
                {
                    RECT rr = r;
                    InflateRect(&rr, -1, -1);
                    FillRect(hDC, &rr, (HBRUSH)(UINT_PTR)((focused ? COLOR_HIGHLIGHT : COLOR_3DFACE) + 1));
                }

                int textColor;
                if (selected)
                    textColor = focused ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT;
                else
                    textColor = focused ? COLOR_GRAYTEXT : COLOR_GRAYTEXT;

                SetTextColor(hDC, GetSysColor(textColor));
            }
            SetBkMode(hDC, TRANSPARENT);
            RECT dr = r;
            wchar_t text[] = L" :";
            text[0] = FIRST_DRIVE + lpdis->itemID;
            DrawTextW(hDC, text, 2, &dr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            if (lpdis->itemState & ODS_FOCUS)
            {
                SetTextColor(hDC, useDark ? colors.InputText : GetSysColor(COLOR_WINDOWTEXT));
                DrawFocusRect(hDC, &r);
            }
        }
        return TRUE;
    }

    case WM_CHARTOITEM:
    {
        int index = LowerCase[LOBYTE(LOWORD(wParam))] - 'a';
        HWND hList = (HWND)lParam;
        SendMessage(hList, LB_SETCARETINDEX, index, FALSE);
        BOOL selected = (BOOL)SendMessage(hList, LB_GETSEL, index, 0);
        SendMessage(hList, LB_SETSEL, !selected, index);
        return -1;
    }

    case WM_COMMAND:
    {
        if (LOWORD(wParam) == IDL_CHD_DRIVES || LOWORD(wParam) == IDL_CHD_SEPARATORS)
        {
            if (HIWORD(wParam) == LBN_SETFOCUS || HIWORD(wParam) == LBN_KILLFOCUS)
            {
                InvalidateRect((HWND)lParam, NULL, TRUE);
                return 0;
            }
        }
        break;
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPagePanels
//

CCfgPagePanels::CCfgPagePanels()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_PANELS, IDD_CFGPAGE_PANELS, PSP_USETITLE, NULL)
{
}

void CCfgPagePanels::Validate(CTransferInfo& ti)
{
    if (!IsDlgButtonChecked(HWindow, IDC_DISABLEDANDD))
        return;
    const std::wstring text = GetWindowTextStringW(GetDlgItem(HWindow, IDE_DRAGDROPDELAY));
    wchar_t* end = nullptr;
    errno = 0;
    const auto delay = wcstoll(text.c_str(), &end, 10);
    if (text.empty() || (text.front() != L'+' && (text.front() < L'0' || text.front() > L'9')) ||
        end == text.c_str() || *end != L'\0' || errno == ERANGE || delay < 0 || delay > INT_MAX)
    {
        gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_INVALIDNUMBER));
        ti.ErrorOn(IDE_DRAGDROPDELAY);
    }
}

void CCfgPagePanels::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CCfgPagePanels::Transfer()");

    // keep values in Configuration.FileNameFormat for backward compatibility
    const int MANGLE_ITEMS = 6;
    int mangles[MANGLE_ITEMS] = {4 /*ONTHEDISK*/, 5 /*EXPLORER*/, 6 /*VC*/, 7 /*PARTMIXEDCASE*/, 2 /*LOWERCASE*/, 3 /*UPPERCASE*/};

    const int SIZE_ITEMS = 3;
    int sizes[SIZE_ITEMS] = {SIZE_FORMAT_BYTES, SIZE_FORMAT_KB, SIZE_FORMAT_MIXED};

    if (ti.Type == ttDataToWindow)
    {
        int resIDs[MANGLE_ITEMS] = {IDS_NAMEMANGLE_ONTHEDISK, IDS_NAMEMANGLE_EXPLORER, IDS_NAMEMANGLE_VC, IDS_NAMEMANGLE_PARTMIXEDCASE, IDS_NAMEMANGLE_LOWERCASE, IDS_NAMEMANGLE_UPPERCASE}; // must correspond with TITLE_BAR_MODE_xxx
        BOOL selected = FALSE;
        int i;
        for (i = 0; i < MANGLE_ITEMS; i++)
        {
            SendDlgItemMessageW(HWindow, IDC_NAMEMANGLE, CB_ADDSTRING, 0, (LPARAM)LoadStrOwned(resIDs[i]).c_str());
            if (!selected && Configuration.FileNameFormat == mangles[i])
            {
                SendDlgItemMessage(HWindow, IDC_NAMEMANGLE, CB_SETCURSEL, i, 0);
                selected = TRUE;
            }
        }
        if (!selected)
            SendDlgItemMessage(HWindow, IDC_NAMEMANGLE, CB_SETCURSEL, 0, 0); // ONTHEDISK

        int resID2s[SIZE_ITEMS] = {IDS_SIZEMODE_BYTES, IDS_SIZEMODE_KB, IDS_SIZEMODE_MIXED}; // must correspond with TITLE_BAR_MODE_xxx
        selected = FALSE;
        for (i = 0; i < SIZE_ITEMS; i++)
        {
            SendDlgItemMessageW(HWindow, IDC_SIZEFORMAT, CB_ADDSTRING, 0, (LPARAM)LoadStrOwned(resID2s[i]).c_str());
            if (!selected && Configuration.SizeFormat == sizes[i])
            {
                SendDlgItemMessage(HWindow, IDC_SIZEFORMAT, CB_SETCURSEL, i, 0);
                selected = TRUE;
            }
        }
        if (!selected)
            SendDlgItemMessage(HWindow, IDC_SIZEFORMAT, CB_SETCURSEL, 0, 0); // SIZE_FORMAT_BYTES
    }
    else
    {
        int index = (int)SendDlgItemMessage(HWindow, IDC_NAMEMANGLE, CB_GETCURSEL, 0, 0);
        if (index < 0 || index >= MANGLE_ITEMS)
            index = 0; // ONTHEDISK
        Configuration.FileNameFormat = mangles[index];

        index = (int)SendDlgItemMessage(HWindow, IDC_SIZEFORMAT, CB_GETCURSEL, 0, 0);
        if (index < 0 || index >= SIZE_ITEMS)
            index = 0; // SIZE_FORMAT_BYTES
        Configuration.SizeFormat = sizes[index];
    }

    ti.CheckBox(IDC_NOTHIDDENSYSTEM, Configuration.NotHiddenSystemFiles);
    ti.CheckBox(IDC_INCLUDEDIRS, Configuration.IncludeDirs);
    ti.CheckBox(IDC_DISABLEDANDD, Configuration.UseDragDropMinTime);
    if (ti.Type == ttDataToWindow || Configuration.UseDragDropMinTime)
        ti.EditLine(IDE_DRAGDROPDELAY, Configuration.DragDropMinTime);
    ti.CheckBox(IDC_QUICKSEARCH_ALT, Configuration.QuickSearchEnterAlt);
    ti.CheckBox(IDE_PRIMARYCTXMENU, Configuration.PrimaryContextMenu);
    ti.CheckBox(IDC_SHIFTFORHOTPATHS, Configuration.ShiftForHotPaths);
    ti.CheckBox(IDC_CLICKTORENAME, Configuration.ClickQuickRename);
    ti.CheckBox(IDC_SORTUSESLOCALE, Configuration.SortUsesLocale);
    ti.CheckBox(IDC_SORTDETECTNUMBERS, Configuration.SortDetectNumbers);
    ti.CheckBox(IDC_SORTNEWERONTOP, Configuration.SortNewerOnTop);
    ti.CheckBox(IDC_SORTDIRSBYEXT, Configuration.SortDirsByExt);
    ti.CheckBox(IDC_SORTDIRSBYNAME, Configuration.SortDirsByName);

    if (ti.Type == ttDataToWindow)
        EnableControls();
}

void CCfgPagePanels::EnableControls()
{
    BOOL useDDMin = IsDlgButtonChecked(HWindow, IDC_DISABLEDANDD);
    EnableWindow(GetDlgItem(HWindow, IDE_DRAGDROPDELAY), useDDMin);
}

INT_PTR
CCfgPagePanels::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_COMMAND:
    {
        if (HIWORD(wParam) == BN_CLICKED)
            EnableControls();
        break;
    }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// Tab configuration uses the normal configuration draft: no live effects before Apply.
CCfgPageTabs::CCfgPageTabs()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_TABS, IDD_CFGPAGE_TABS, PSP_USETITLE, NULL)
{
}

namespace
{
constexpr int DestinationChoices[] = {0, 2, 3, 4, 1};
constexpr int DestinationLabels[] = {IDS_DESTINATION_RECENT, IDS_DESTINATION_NEAREST,
    IDS_DESTINATION_SUCCESS, IDS_DESTINATION_FIXED, IDS_DESTINATION_ASK};
constexpr int DestinationNotes[] = {IDS_DESTINATION_NOTE_RECENT, IDS_DESTINATION_NOTE_ASK,
    IDS_DESTINATION_NOTE_NEAREST, IDS_DESTINATION_NOTE_SUCCESS, IDS_DESTINATION_NOTE_FIXED};
int SelectedDestinationPolicy(HWND window)
{
    const auto index = SendDlgItemMessage(window, IDC_DESTINATION_POLICY, CB_GETCURSEL, 0, 0);
    return index >= 0 && index < _countof(DestinationChoices) ? DestinationChoices[index] : 0;
}
}

void CCfgPageTabs::Transfer(CTransferInfo& ti)
{
    ti.CheckBox(IDC_TABSATEND, Configuration.TabsOpenAtEnd);
    ti.CheckBox(IDC_TREE_SELECTNEW, Configuration.TreeSelectNewFolder);
    ti.CheckBox(IDC_TREE_REVEAL_ACTIVATE, Configuration.TreeFilesShowFolders);
    if (ti.Type == ttDataToWindow)
    {
        SendDlgItemMessage(HWindow, IDC_TREE_SEARCH_FOLLOW, CB_RESETCONTENT, 0, 0);
        for (const auto text : {IDS_TREE_TYPING_EXIT, IDS_TREE_TYPING_LIVE})
            SendDlgItemMessageW(HWindow, IDC_TREE_SEARCH_FOLLOW, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(LoadStrW(text)));
        SendDlgItemMessage(HWindow, IDC_TREE_SEARCH_FOLLOW, CB_SETCURSEL, Configuration.TreeTypingFollow == 1 ? 1 : 0, 0);
    }
    else
        Configuration.TreeTypingFollow = SendDlgItemMessage(HWindow, IDC_TREE_SEARCH_FOLLOW, CB_GETCURSEL, 0, 0) == 1 ? 1 : 0;
    ti.EditLineW(IDE_FIXED_DESTINATION, Configuration.FixedDestinationFolder);
    if (ti.Type == ttDataToWindow)
    {
        SendDlgItemMessage(HWindow, IDC_DESTINATION_POLICY, CB_RESETCONTENT, 0, 0);
        for (int i = 0; i < _countof(DestinationChoices); ++i)
        {
            SendDlgItemMessageW(HWindow, IDC_DESTINATION_POLICY, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(LoadStrW(DestinationLabels[i])));
            if (DestinationChoices[i] == sally::tabs::NormalizeDestinationPolicy(Configuration.DestinationPolicy))
                SendDlgItemMessage(HWindow, IDC_DESTINATION_POLICY, CB_SETCURSEL, i, 0);
        }
        EnableControls();
    }
    else Configuration.DestinationPolicy = SelectedDestinationPolicy(HWindow);
}

void CCfgPageTabs::Validate(CTransferInfo& ti)
{
    if (SelectedDestinationPolicy(HWindow) == static_cast<int>(sally::tabs::DestinationPolicy::FixedFolder))
    {
        const auto path = GetWindowTextStringW(GetDlgItem(HWindow, IDE_FIXED_DESTINATION));
        if (!sally::tabs::IsAbsoluteDestinationFolder(path))
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_DESTINATION_INVALID));
            ti.ErrorOn(IDE_FIXED_DESTINATION);
        }
    }
}

void CCfgPageTabs::EnableControls()
{
    const int policy = SelectedDestinationPolicy(HWindow);
    SetDlgItemTextW(HWindow, IDC_DESTINATION_NOTE, LoadStrW(DestinationNotes[policy]));
    const int show = policy == 4 ? SW_SHOW : SW_HIDE;
    for (const int id : {IDC_FIXED_DESTINATION_LABEL, IDE_FIXED_DESTINATION, IDB_FIXED_DESTINATION})
        ShowWindow(GetDlgItem(HWindow, id), show);
}

INT_PTR CCfgPageTabs::DialogProc(UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NOTIFY && lParam && reinterpret_cast<NMHDR*>(lParam)->code == PSN_KILLACTIVE)
    {
        SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // Keep invalid drafts editable across pages; Apply/OK validates all.
        return TRUE;
    }
    if (message == WM_COMMAND)
    {
        if (LOWORD(wParam) == IDC_DESTINATION_POLICY && HIWORD(wParam) == CBN_SELCHANGE) EnableControls();
        if (LOWORD(wParam) == IDB_FIXED_DESTINATION)
        {
            const auto initial = GetWindowTextStringW(GetDlgItem(HWindow, IDE_FIXED_DESTINATION));
            std::wstring path;
            if (GetTargetDirectoryW(HWindow, HWindow, LoadStrW(IDS_DESTINATION_FIXED), LoadStrW(IDS_DESTINATION_NOTE_FIXED), path, FALSE, initial.c_str()))
                SetDlgItemTextW(HWindow, IDE_FIXED_DESTINATION, path.c_str());
        }
    }
    return CCommonPropSheetPage::DialogProc(message, wParam, lParam);
}

// CTaskListDialog
//

CTaskListDialog::CTaskListDialog(HWND parent)
    : CCommonDialog(HLanguage, IDD_TASKLIST, IDD_TASKLIST, parent, ooStandard, NULL)
{
    DisplayedVersion = 0;
}

void CTaskListDialog::Refresh()
{
    CALL_STACK_MESSAGE1("CTaskListDialog::Refresh()");

    HWND list = GetDlgItem(HWindow, IDC_SALAMLIST);
    if (list == NULL)
    {
        TRACE_E("Unexpected situation in CTaskListDialog::Refresh()");
        return;
    }

    // save the text of the previously selected item
    wchar_t oldSelected[250];
    int oldIndex = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
    if (oldIndex == LB_ERR || SendMessageW(list, LB_GETTEXT, oldIndex, (LPARAM)oldSelected) == LB_ERR)
        oldSelected[0] = 0;

    SendMessageW(list, LB_RESETCONTENT, 0, 0);

    CProcessListItem items[MAX_TL_ITEMS];
    int c = TaskList.GetItems(items, &DisplayedVersion);
    DWORD PID = GetCurrentProcessId();
    int i;
    for (i = 0; i < c; i++)
    {
        wchar_t date[50], time[50];
        if (GetTimeFormatW(LOCALE_USER_DEFAULT, 0, &items[i].StartTime, NULL, time, (int)_countof(time)) == 0)
        {
            swprintf_s(time, _countof(time), L"%u:%02u:%02u", items[i].StartTime.wHour, items[i].StartTime.wMinute,
                       items[i].StartTime.wSecond);
        }
        if (GetDateFormatW(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &items[i].StartTime, NULL, date, (int)_countof(date)) == 0)
        {
            swprintf_s(date, _countof(date), L"%u.%u.%u", items[i].StartTime.wDay, items[i].StartTime.wMonth,
                       items[i].StartTime.wYear);
        }

        wchar_t buf[100];
        swprintf_s(buf, _countof(buf), LoadStrW(IDS_TASKLISTLINE), items[i].PID, date, time,
                   (items[i].PID == PID ? LoadStrW(IDS_TASKLISTCURLINE) : L""));
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)buf);

        if (wcscmp(buf, oldSelected) == 0)
            SendMessageW(list, LB_SETCURSEL, i, 0);
    }
    if (SendMessageW(list, LB_GETCURSEL, 0, 0) == LB_ERR)
        SendMessageW(list, LB_SETCURSEL, 0, 0); // fallback
}

DWORD
CTaskListDialog::GetCurPID()
{
    HWND list = GetDlgItem(HWindow, IDC_SALAMLIST);
    if (list != NULL)
    {
        int i = (int)SendMessageW(list, LB_GETCARETINDEX, 0, 0);
        wchar_t buf[100];
        if (SendMessageW(list, LB_GETTEXT, i, (LPARAM)buf) != LB_ERR)
        {
            return wcstoul(buf + 4, NULL, 10);
        }
    }
    return -1;
}

INT_PTR
CTaskListDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CTaskListDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        Refresh();
        SetTimer(HWindow, IDT_UPDATETASKLIST, 200, NULL);
        break;
    }

    case WM_DESTROY:
    {
        KillTimer(HWindow, IDT_UPDATETASKLIST);
        break;
    }

    case WM_TIMER:
    {
        if (wParam == IDT_UPDATETASKLIST)
        {
            DWORD version;
            TaskList.GetItems(NULL, &version);
            if (version > DisplayedVersion)
                Refresh();
            return 0;
        }
        break;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDB_BREAKTASK:
        {
            DWORD pid = GetCurPID();
            if (pid == GetCurrentProcessId())
            {
                gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_CURRENTPROCESSBREAK));
                return 0;
            }
            if (pid != -1)
            {
                if (gPrompter->AskYesNo(LoadStrW(IDS_QUESTION), LoadStrW(IDS_CONFIRM_BREAK)).type == PromptResult::kYes)
                {
                    if (!TaskList.FireEvent(TASKLIST_TODO_BREAK, pid))
                    {
                        TRACE_I("Unable to deliver break-message.");
                    }
                }
            }
            return 0;
        }

        case IDB_KILLTASK:
        {
            DWORD pid = GetCurPID();
            if (pid == GetCurrentProcessId())
            {
                if (gPrompter->AskYesNo(LoadStrW(IDS_QUESTION), LoadStrW(IDS_CURRENTPROCESSTERMINATE)).type == PromptResult::kYes)
                {
                    TRACE_I("CTaskListDialog::DialogProc(IDB_KILLTASK): calling ExitProcess(668).");
                    // ExitProcess(668);
                    TerminateProcess(GetCurrentProcess(), 668); // harder exit (this call still performs some operations)
                }
                return 0;
            }
            if (pid != -1)
            {
                if (gPrompter->AskYesNo(LoadStrW(IDS_QUESTION), LoadStrW(IDS_CONFIRM_TERMINATE)).type == PromptResult::kYes)
                {
                    if (!TaskList.FireEvent(TASKLIST_TODO_TERMINATE, pid))
                    {
                        TRACE_I("Unable to deliver terminate-message.");
                    }
                }
            }
            return 0;
        }

        case IDB_SHOWTASK:
        {
            DWORD pid = GetCurPID();
            if (pid != -1)
            {
                TaskList.FireEvent(TASKLIST_TODO_HIGHLIGHT, pid);
            }
            return 0;
        }

        case IDB_REFRESHLIST:
        {
            Refresh();
            return 0;
        }
        }
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CCfgPageKeyboard
//

namespace
{
    constexpr int ShellControls[] = {IDC_SHELL_DEFAULT, IDC_SHELL_CTRL, IDC_SHELL_SHIFT, IDC_SHELL_ALT};

    std::wstring ShellTargetLabel(const WindowsTerminalCatalog& catalog, const ShellTarget& target)
    {
        std::wstring label;
        if (target.kind == ShellTargetKind::Unassigned)
            label = LoadStrOwned(IDS_SHELL_NOT_ASSIGNED);
        else if (target.kind == ShellTargetKind::ComSpec)
            label = LoadStrOwned(IDS_SHELL_COMSPEC);
        else if (target.kind == ShellTargetKind::WindowsTerminalDefault)
            label = LoadStrOwned(IDS_SHELL_WT_DEFAULT);
        else
        {
            label = target.profileName.empty() ? target.profileGuid : target.profileName;
            const auto matches = std::count_if(catalog.profiles.begin(), catalog.profiles.end(), [&](const auto& profile)
            { return _wcsicmp(profile.name.c_str(), target.profileName.c_str()) == 0; });
            if (matches > 1 && !target.profileGuid.empty())
                label += L" [" + target.profileGuid + L"]";
        }
        if (!Sally::ShellProfiles::Available(catalog, target))
            label += L" (" + LoadStrOwned(IDS_SHELL_UNAVAILABLE_LABEL) + L")";
        return label;
    }
}

CCfgPageKeyboard::CCfgPageKeyboard()
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGE_KEYBOARD, IDD_CFGPAGE_KEYBOARD, PSP_USETITLE, NULL)
{
}

void CCfgPageKeyboard::RefreshShellProfiles(bool force)
{
    ShellCatalog = gWindowsTerminalService != nullptr ? gWindowsTerminalService->Refresh(force) : WindowsTerminalCatalog{};
    for (size_t slot = 0; slot < LocalShellTargets.size(); ++slot)
    {
        auto& choices = ShellChoices[slot];
        choices.clear();
        if (slot != 0)
        {
            ShellTarget none;
            none.kind = ShellTargetKind::Unassigned;
            choices.push_back(none);
        }
        choices.push_back(ShellTarget{});
        if (ShellCatalog.installed)
        {
            ShellTarget terminal;
            terminal.kind = ShellTargetKind::WindowsTerminalDefault;
            choices.push_back(terminal);
            for (const auto& profile : ShellCatalog.profiles)
            {
                ShellTarget target;
                target.kind = ShellTargetKind::WindowsTerminalProfile;
                target.profileGuid = profile.guid;
                target.profileName = profile.name;
                choices.push_back(std::move(target));
            }
        }
        ShellTarget displayed = LocalShellTargets[slot], resolved;
        if (Sally::ShellProfiles::Available(ShellCatalog, displayed) &&
            ResolveWindowsTerminalTarget(ShellCatalog, displayed, resolved))
            displayed = std::move(resolved);
        auto selected = std::find_if(choices.begin(), choices.end(), [&](const auto& target)
        { return Sally::ShellProfiles::SameTarget(target, displayed); });
        if (selected == choices.end())
        {
            choices.push_back(LocalShellTargets[slot]);
            selected = choices.end() - 1;
        }
        const int selection = static_cast<int>(selected - choices.begin());
        const HWND combo = GetDlgItem(HWindow, ShellControls[slot]);
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        HDC dc = GetDC(combo);
        const HFONT font = reinterpret_cast<HFONT>(SendMessageW(combo, WM_GETFONT, 0, 0));
        const HGDIOBJ previousFont = dc != nullptr && font != nullptr ? SelectObject(dc, font) : nullptr;
        int droppedWidth = 0;
        for (const auto& target : choices)
        {
            const auto label = ShellTargetLabel(ShellCatalog, target);
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            SIZE size{};
            if (dc != nullptr && GetTextExtentPoint32W(dc, label.c_str(), static_cast<int>(label.size()), &size))
                droppedWidth = (std::max<int>)(droppedWidth, size.cx);
        }
        if (previousFont != nullptr) SelectObject(dc, previousFont);
        if (dc != nullptr) ReleaseDC(combo, dc);
        SendMessageW(combo, CB_SETCURSEL, selection, 0);
        // Measure with the actual Configuration font so duplicate GUID tails
        // remain readable at larger sizes. Windows positions the list on screen.
        droppedWidth += GetSystemMetrics(SM_CXVSCROLL) + 4 * GetSystemMetrics(SM_CXEDGE);
        MONITORINFO monitor{sizeof(monitor)};
        if (GetMonitorInfoW(MonitorFromWindow(combo, MONITOR_DEFAULTTONEAREST), &monitor))
            droppedWidth = (std::min<int>)(droppedWidth, monitor.rcWork.right - monitor.rcWork.left);
        SendMessageW(combo, CB_SETDROPPEDWIDTH, droppedWidth, 0);
    }
    UpdateShellStatus();
}

void CCfgPageKeyboard::UpdateShellStatus()
{
    bool conflict = false, unavailable = false;
    for (size_t slot = 0; slot < LocalShellTargets.size(); ++slot)
    {
        unavailable |= !Sally::ShellProfiles::Available(ShellCatalog, LocalShellTargets[slot]);
        if (slot > 0 && LocalShellTargets[slot].kind != ShellTargetKind::Unassigned)
            conflict |= CommandShellShortcutConflicts(slot - 1);
    }
    SetDlgItemTextW(HWindow, IDC_SHELL_STATUS, conflict ? LoadStrW(IDS_SHELL_SHORTCUT_CONFLICT) :
        unavailable ? LoadStrW(IDS_SHELL_PROFILE_UNAVAILABLE) : L"");
}

void CCfgPageKeyboard::Transfer(CTransferInfo& ti)
{
    if (ti.Type == ttDataToWindow)
    {
        LocalShellTargets[0].kind = static_cast<ShellTargetKind>(Configuration.CommandShellTargetKind);
        LocalShellTargets[0].profileGuid = Configuration.CommandShellProfileGuid;
        LocalShellTargets[0].profileName = Configuration.CommandShellProfileName;
        std::copy(Configuration.CommandShellShortcuts.begin(), Configuration.CommandShellShortcuts.end(), LocalShellTargets.begin() + 1);
        RefreshShellProfiles(false);
    }
    else
    {
        Configuration.CommandShellTargetKind = static_cast<int>(LocalShellTargets[0].kind);
        Configuration.CommandShellProfileGuid = LocalShellTargets[0].profileGuid;
        Configuration.CommandShellProfileName = LocalShellTargets[0].profileName;
        std::copy(LocalShellTargets.begin() + 1, LocalShellTargets.end(), Configuration.CommandShellShortcuts.begin());
    }
}

void CCfgPageKeyboard::Validate(CTransferInfo& ti)
{
    for (size_t slot = 1; slot < LocalShellTargets.size(); ++slot)
        if (LocalShellTargets[slot].kind != ShellTargetKind::Unassigned && CommandShellShortcutConflicts(slot - 1))
        {
            gPrompter->ShowError(LoadStrW(IDS_CONFIGURATION), LoadStrW(IDS_SHELL_SHORTCUT_CONFLICT));
            ti.ErrorOn(ShellControls[slot]);
            return;
        }
}

INT_PTR CCfgPageKeyboard::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_INITDIALOG)
    {
        CondenseKeyboardHintTexts(HWindow);
        CHyperLink* link = new CHyperLink(HWindow, IDC_KEYBOARD_SHORTCUTS);
        if (link != nullptr)
            link->SetActionPostCommand(CM_HELP_KEYBOARD);
    }
    else if (uMsg == WM_COMMAND)
    {
        if (LOWORD(wParam) == CM_HELP_KEYBOARD)
        {
            OpenHtmlHelp(NULL, HWindow, HHCDisplayContext, CM_HELP_KEYBOARD, FALSE);
            return 0;
        }
        if (LOWORD(wParam) == IDC_ACTION_KEYBOARD && MainWindow && MainWindow->NamedActions)
        {
            std::vector<sally::commands::Chord> reserved;
            const unsigned modifiers[] = {sally::commands::Control, sally::commands::Shift, sally::commands::Alt};
            for (std::size_t slot = 1; slot < LocalShellTargets.size(); ++slot)
                if (LocalShellTargets[slot].kind != ShellTargetKind::Unassigned)
                    for (const auto extended : {0u, static_cast<unsigned>(sally::commands::Extended)})
                        reserved.push_back({VK_DIVIDE, static_cast<std::uint16_t>(modifiers[slot - 1] | extended)});
            sally::commands::ShowKeyboardEditor(HWindow, *MainWindow->NamedActions, {}, reserved);
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_SHELL_REFRESH)
        {
            RefreshShellProfiles(true); // Catalog only; never changes the semantic draft.
            return TRUE;
        }
        if (HIWORD(wParam) == CBN_SELCHANGE)
            for (size_t slot = 0; slot < LocalShellTargets.size(); ++slot)
                if (LOWORD(wParam) == ShellControls[slot])
                {
                    const auto choice = static_cast<size_t>(SendDlgItemMessageW(HWindow, ShellControls[slot], CB_GETCURSEL, 0, 0));
                    if (choice < ShellChoices[slot].size())
                        LocalShellTargets[slot] = ShellChoices[slot][choice];
                    UpdateShellStatus();
                    break;
                }
    }
    return CCommonPropSheetPage::DialogProc(uMsg, wParam, lParam);
}
