// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
	Automation Plugin for Open Salamander
	
	Copyright (c) 2009-2023 Milan Kase <manison@manison.cz>
	Copyright (c) 2010-2023 Open Salamander Authors
	
	cfgdlg.cpp
	Configuration dialog.
*/

#include "precomp.h"
#include "common/SalLanguageUi.h"
#include "automationplug.h"
#include "cfgdlg.h"
#include "directory_list.h"
#include "lang\lang.rh"

extern HINSTANCE g_hLangInst;
extern CAutomationPluginInterface g_oAutomationPlugin;
extern CSalamanderGeneralAbstract* SalamanderGeneral;



CAutomationConfigDialog::CAutomationConfigDialog(HWND hwndParent)
    : CDialog(g_hLangInst, IDD_CONFIG, IDD_CONFIG, hwndParent)
{
    m_hwndSubclassedEdit = NULL;
    m_pHeader = NULL;
    m_nBrowseBtnState = PBS_NORMAL;
    m_bMouseCaptured = false;
    m_bBrowsing = false;
}

INT_PTR CAutomationConfigDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // Transfer variables first.
        INT_PTR res = CDialog::DialogProc(uMsg, wParam, lParam);
        OnInitDialog();
        InitializeActions();
        return res;
    }

    case WM_DESTROY:
        m_actions.Close();
        break;

    case WM_NOTIFY:
    {
        NMHDR* pnmhdr = reinterpret_cast<NMHDR*>(lParam);
        if (pnmhdr->idFrom == IDC_DIRLIST)
        {
            return OnDirListNotify(pnmhdr);
        }
        break;
    }

    case WM_COMMAND:
    {
        HWND hwndFrom = reinterpret_cast<HWND>(lParam);
        HWND hwndList = GetDlgItem(HWindow, IDC_DIRLIST);
        if (hwndFrom == hwndList || GetParent(hwndFrom) == hwndList)
        {
            // command forwarded from the list view,
            // do not pass it to the CDialog::DialogProc
            // since if it is IDOK the dialog will close
            return FALSE;
        }

        if (LOWORD(wParam) == IDC_DIRLISTHEADER)
        {
            if (OnHeaderCommand(HIWORD(wParam)))
            {
                return TRUE;
            }
        }

        break;
    }

    case WM_USER_RECALCWIDTH:
        // this is posted as the result of end-label-edit
        // notification which may require change of the column
        // width if the new text is longer than the previous one
        ListView_SetColumnWidth(GetDlgItem(HWindow, IDC_DIRLIST),
                                0, LVSCW_AUTOSIZE);
        break;
    }

    return CDialog::DialogProc(uMsg, wParam, lParam);
}

void CAutomationConfigDialog::Transfer(CTransferInfo& ti)
{
    int bEnableDebugger;
    int cDirs;
    int iDir;
    LVITEMW lvi = {
        0,
    };
    HWND hwndList = GetDlgItem(HWindow, IDC_DIRLIST);
    _ASSERTE(hwndList);
    ListView_SetUnicodeFormat(hwndList, TRUE);

    if (ti.Type == ttDataToWindow)
    {
        bEnableDebugger = g_oAutomationPlugin.IsDebuggerEnabled();

        LVCOLUMNW lvcol = {
            0,
        };
        SendMessageW(hwndList, LVM_INSERTCOLUMNW, 0, reinterpret_cast<LPARAM>(&lvcol));

        cDirs = g_oAutomationPlugin.GetScriptDirectoryCount();
        lvi.mask = LVIF_TEXT;
        for (iDir = 0; iDir < cDirs; iDir++)
        {
            lvi.iItem = iDir;
            lvi.pszText = const_cast<PWSTR>(g_oAutomationPlugin.GetScriptDirectoryRaw(iDir));
            SendMessageW(hwndList, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&lvi));
        }

        ListView_SetColumnWidth(hwndList, 0, LVSCW_AUTOSIZE);
    }

    ti.CheckBox(IDC_ENABLEDBG, bEnableDebugger);

    if (ti.Type == ttDataFromWindow)
    {
        g_oAutomationPlugin.EnableDebugger(!!bEnableDebugger);

        g_oAutomationPlugin.RemoveAllScriptDirectories();
        cDirs = ListView_GetItemCount(hwndList);
        lvi.mask = LVIF_TEXT;
        for (iDir = 0; iDir < cDirs; iDir++)
        {
            const std::wstring directory = sally::automation::GetListViewItemTextOwned(hwndList, iDir);
            g_oAutomationPlugin.AddScriptDirectory(directory.c_str());
        }
    }
}

void CAutomationConfigDialog::OnInitDialog()
{
    if (Parent != NULL)
    {
        SalamanderGeneral->MultiMonCenterWindow(HWindow, Parent, TRUE);
    }

    m_pHeader = SalamanderGUI->AttachToolbarHeader(HWindow,
                                                   IDC_DIRLISTHEADER, GetDlgItem(HWindow, IDC_DIRLIST),
                                                   TLBHDRMASK_NEW | TLBHDRMASK_MODIFY | TLBHDRMASK_DELETE |
                                                       TLBHDRMASK_UP | TLBHDRMASK_DOWN);
    // enable/disable toolbar buttons
    DirSelChanged();
}

BOOL CAutomationConfigDialog::OnDirListNotify(NMHDR* pnmhdr)
{
    switch (pnmhdr->code)
    {
    case LVN_KEYDOWN:
        return OnDirListKeyDown(reinterpret_cast<NMLVKEYDOWN*>(pnmhdr));

    case LVN_BEGINLABELEDITW:
        return OnDirListBeginLabelEdit(reinterpret_cast<NMLVDISPINFOW*>(pnmhdr));

    case LVN_ENDLABELEDITW:
        return OnDirListEndLabelEdit(reinterpret_cast<NMLVDISPINFOW*>(pnmhdr));

    case LVN_ITEMCHANGED:
        return OnDirListItemChanged(reinterpret_cast<NMLISTVIEW*>(pnmhdr));
    }

    return FALSE;
}

BOOL CAutomationConfigDialog::OnDirListKeyDown(NMLVKEYDOWN* pnmkey)
{
    if (m_actions.Connected()) return FALSE; // Resolved/suppressed keys belong only to the action resolver.
    switch (pnmkey->wVKey)
    {
    case VK_F2:
        return EditDirectory();

    case VK_DELETE:
        return DeleteDirectory();

    case VK_INSERT:
        return NewDirectory();

    case VK_UP:
    case VK_DOWN:
    {
        if (GetKeyState(VK_MENU) & 0x8000) // Alt key
        {
            return MoveDirectory(pnmkey->wVKey == VK_UP ? -1 : +1);
        }
        break;
    }
    }

    return FALSE;
}

BOOL CAutomationConfigDialog::EditDirectory()
{
    int iSel;
    HWND hwndList;

    hwndList = GetDlgItem(HWindow, IDC_DIRLIST);

    iSel = ListView_GetNextItem(hwndList, -1, LVNI_ALL | LVNI_SELECTED);
    if (iSel >= 0)
    {
        SendMessageW(hwndList, LVM_EDITLABELW, iSel, 0);
        return TRUE;
    }

    return FALSE;
}

BOOL CAutomationConfigDialog::DeleteDirectory()
{
    int iSel;
    HWND hwndList;

    hwndList = GetDlgItem(HWindow, IDC_DIRLIST);

    iSel = ListView_GetNextItem(hwndList, -1, LVNI_ALL | LVNI_SELECTED);
    if (iSel >= 0)
    {
        ListView_DeleteItem(hwndList, iSel);

        if (ListView_GetItemCount(hwndList) > 0)
        {
            if (iSel > 0)
            {
                --iSel;
            }

            ListView_SetItemState(hwndList, iSel, LVIS_SELECTED, LVIS_SELECTED);
        }

        return TRUE;
    }

    return FALSE;
}

BOOL CAutomationConfigDialog::MoveDirectory(int iDelta)
{
    return sally::automation::MoveDirectoryListItem(GetDlgItem(HWindow, IDC_DIRLIST), iDelta);
}

BOOL CAutomationConfigDialog::NewDirectory()
{
    LVITEMW lvi = {
        0,
    };
    int iSel;
    HWND hwndList;

    hwndList = GetDlgItem(HWindow, IDC_DIRLIST);

    lvi.mask = LVIF_STATE /*LVIF_TEXT*/;
    lvi.iItem = INT_MAX;
    lvi.state = LVIS_SELECTED;
    iSel = static_cast<int>(SendMessageW(hwndList, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&lvi)));
    if (iSel < 0) return FALSE;
    ListView_EnsureVisible(hwndList, iSel, FALSE);
    if (!SendMessageW(hwndList, LVM_EDITLABELW, iSel, 0))
    {
        ListView_DeleteItem(hwndList, iSel);
        return FALSE;
    }

    return TRUE;
}

BOOL CAutomationConfigDialog::OnDirListBeginLabelEdit(NMLVDISPINFOW* nmlv)
{
    HWND hwndEdit = ListView_GetEditControl(nmlv->hdr.hwndFrom);
    _ASSERTE(IsWindow(hwndEdit));

    // autocomplete must be attached before we subclass
    // the edit control to not mess the subclass chain
    // while unsubclassing
    SHAutoComplete(hwndEdit, SHACF_FILESYS_DIRS);

    SubclassLabelEdit(hwndEdit);

    m_pHeader->EnableToolbar(0);

    return TRUE;
}

BOOL CAutomationConfigDialog::OnDirListEndLabelEdit(NMLVDISPINFOW* nmlv)
{
    UnsubclassLabelEdit();

    if (nmlv->item.pszText == NULL)
    {
        if (!m_bBrowsing)
        {
            // the edit was cancelled,
            // if the text is empty (e.g. new directory insertion
            // was cancelled), delete the item
            if (sally::automation::GetListViewItemTextOwned(nmlv->hdr.hwndFrom,
                                         nmlv->item.iItem)
                    .empty())
                DeleteDirectory();
        }

        DirSelChanged();

        return TRUE;
    }
    else if (nmlv->item.pszText[0] == L'\0')
    {
        // the text was deleted, remove the item
        DeleteDirectory();
        return TRUE;
    }

    // TODO: validate the path

    // accept the edited text
    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);

    // the width of the column might be changed,
    // defer recalcing the width once the new text will
    // be set after we return from this notification handler
    PostMessage(HWindow, WM_USER_RECALCWIDTH, 0, 0);

    DirSelChanged();

    return TRUE;
}

BOOL CAutomationConfigDialog::OnDirListItemChanged(NMLISTVIEW* nmlv)
{
    DirSelChanged();
    return TRUE;
}

void CAutomationConfigDialog::DirSelChanged()
{
    DWORD dwEnable;
    int iSel;
    HWND hwndList;

    hwndList = GetDlgItem(HWindow, IDC_DIRLIST);
    dwEnable = TLBHDRMASK_NEW;

    iSel = ListView_GetNextItem(hwndList, -1, LVNI_ALL | LVNI_SELECTED);
    if (iSel >= 0)
    {
        dwEnable |= TLBHDRMASK_MODIFY | TLBHDRMASK_DELETE;

        if (iSel != 0)
        {
            dwEnable |= TLBHDRMASK_UP;
        }

        int cItems = ListView_GetItemCount(hwndList);
        _ASSERTE(cItems > 0);
        if (iSel != cItems - 1)
        {
            dwEnable |= TLBHDRMASK_DOWN;
        }
    }

    m_pHeader->EnableToolbar(dwEnable);
}

BOOL CAutomationConfigDialog::OnHeaderCommand(int nId)
{
    unsigned command = 0;
    switch (nId)
    {
    case TLBHDR_MODIFY: command = sally::automation_actions::EditDirectory; break;
    case TLBHDR_NEW: command = sally::automation_actions::NewDirectory; break;
    case TLBHDR_DELETE: command = sally::automation_actions::RemoveScriptDirectory; break;
    case TLBHDR_UP: command = sally::automation_actions::MoveUp; break;
    case TLBHDR_DOWN: command = sally::automation_actions::MoveDown; break;
    }
    if (command && m_actions.Route(command)) return TRUE;
    switch (nId)
    {
    case TLBHDR_MODIFY:
        return EditDirectory();

    case TLBHDR_NEW:
        return NewDirectory();

    case TLBHDR_DELETE:
        return DeleteDirectory();

    case TLBHDR_UP:
        return MoveDirectory(-1);

    case TLBHDR_DOWN:
        return MoveDirectory(1);

    default:
        _ASSERTE(0);
    }

    return FALSE;
}

void CAutomationConfigDialog::SubclassLabelEdit(HWND hwndEdit)
{
    sally::plugin_actions::DialogActionWindow::ChildInputTransition inputs(m_actions);
    if (!SetWindowSubclass(hwndEdit, LabelEditSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this))) return;
    m_hwndSubclassedEdit = hwndEdit;
    m_nBrowseBtnState = PBS_NORMAL;
    m_bMouseCaptured = false;
}

void CAutomationConfigDialog::UnsubclassLabelEdit()
{
    sally::plugin_actions::DialogActionWindow::ChildInputTransition inputs(m_actions);
    if (IsWindow(m_hwndSubclassedEdit))
    {
        RemoveWindowSubclass(m_hwndSubclassedEdit, LabelEditSubclassProc, 1);
    }

    m_hwndSubclassedEdit = NULL;
}

LRESULT CALLBACK CAutomationConfigDialog::LabelEditSubclassProc(
    HWND hwnd,
    UINT uMsg,
    WPARAM wParam,
    LPARAM lParam, UINT_PTR subclass, DWORD_PTR data)
{
    LRESULT res;
    auto* pDialog = reinterpret_cast<CAutomationConfigDialog*>(data);
    _ASSERTE(pDialog);

    switch (uMsg)
    {
    case WM_WINDOWPOSCHANGING:
    {
        WINDOWPOS* wp = reinterpret_cast<WINDOWPOS*>(lParam);
        if (!(wp->flags & SWP_NOSIZE))
        {
            HWND hwndList = GetDlgItem(pDialog->HWindow, IDC_DIRLIST);
            RECT rc = {
                0,
            };
#if 0				
				rc.left = LVIR_BOUNDS;
				SendMessage(hwndList, LVM_GETITEMRECT, 0,
					reinterpret_cast<LPARAM>(&rc));

#else
            GetClientRect(hwndList, &rc);
            rc.left += 4;
#endif
            wp->cx = rc.right - rc.left;
        }
        break;
    }

    case WM_NCCALCSIZE:
    {
        NCCALCSIZE_PARAMS* nccs;

        res = DefSubclassProc(hwnd, uMsg, wParam, lParam);

        nccs = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
        pDialog->m_rcBrowseBtn = nccs->rgrc[0];
        nccs->rgrc[0].right -= BROWSEBTN_WIDTH;
        pDialog->m_rcBrowseBtn.left = nccs->rgrc[0].right;
        if (wParam)
        {
            // convert button coordinates from parent
            // client coordinates to control window
            // coordinates
            OffsetRect(&pDialog->m_rcBrowseBtn,
                       -nccs->rgrc[1].left,
                       -nccs->rgrc[1].top);
        }

        // normalize rect
        LONG tmp;
        if (pDialog->m_rcBrowseBtn.left > pDialog->m_rcBrowseBtn.right)
        {
            tmp = pDialog->m_rcBrowseBtn.left;
            pDialog->m_rcBrowseBtn.left = pDialog->m_rcBrowseBtn.right;
            pDialog->m_rcBrowseBtn.right = tmp;
        }
        if (pDialog->m_rcBrowseBtn.top > pDialog->m_rcBrowseBtn.bottom)
        {
            tmp = pDialog->m_rcBrowseBtn.top;
            pDialog->m_rcBrowseBtn.top = pDialog->m_rcBrowseBtn.bottom;
            pDialog->m_rcBrowseBtn.bottom = tmp;
        }

        // FIXME
        OffsetRect(&pDialog->m_rcBrowseBtn, -1, -pDialog->m_rcBrowseBtn.top);

        return res;
    }

    case WM_NCPAINT:
    {
        res = DefSubclassProc(hwnd, uMsg, wParam, lParam);

        pDialog->DrawBrowseBtn();

        return res;
    }

    case WM_NCHITTEST:
    {
        res = DefSubclassProc(hwnd, uMsg, wParam, lParam);

        if (res == HTNOWHERE && pDialog->ScreenPointInButtonRect(MAKEPOINTS(lParam)))
        {
            res = HTMENU;
        }

        return res;
    }

    case WM_NCLBUTTONDOWN:
    {
        res = DefSubclassProc(hwnd, uMsg, wParam, lParam);

        if (pDialog->ScreenPointInButtonRect(MAKEPOINTS(lParam)))
        {
            SetCapture(hwnd);
            pDialog->m_bMouseCaptured = true;
            pDialog->m_nBrowseBtnState = PBS_PRESSED;
            pDialog->DrawBrowseBtn();
        }

        return res;
    }

    case WM_LBUTTONUP:
    {
        res = DefSubclassProc(hwnd, uMsg, wParam, lParam);

        if (pDialog->m_bMouseCaptured)
        {
            POINT pt;

            pt.x = GET_X_LPARAM(lParam);
            pt.y = GET_Y_LPARAM(lParam);

            ReleaseCapture();
            pDialog->m_bMouseCaptured = false;

            if (pDialog->m_nBrowseBtnState != PBS_NORMAL)
            {
                pDialog->m_nBrowseBtnState = PBS_NORMAL;
                pDialog->DrawBrowseBtn();
            }

            ClientToScreen(hwnd, &pt);
            if (pDialog->ScreenPointInButtonRect(pt))
            {
                pDialog->OnBrowseBtnClicked();
            }
        }

        return res;
    }

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, LabelEditSubclassProc, subclass);
        if (pDialog->m_hwndSubclassedEdit == hwnd) pDialog->m_hwndSubclassedEdit = nullptr;
        break;
    }

    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

void CAutomationConfigDialog::DrawBrowseBtn()
{
    bool bFallback = true;
    HDC hDC = GetWindowDC(m_hwndSubclassedEdit);

    HTHEME hTheme;

    hTheme = OpenThemeData(m_hwndSubclassedEdit, L"button");
    if (hTheme != NULL)
    {
        bFallback = false;
        DrawThemeBackground(hTheme, hDC, BP_PUSHBUTTON, m_nBrowseBtnState, &m_rcBrowseBtn, NULL);
        CloseThemeData(hTheme);
    }

    if (bFallback)
    {
        UINT uState = 0;

        if (m_nBrowseBtnState == PBS_HOT)
        {
            uState = DFCS_HOT;
        }
        else if (m_nBrowseBtnState == PBS_PRESSED)
        {
            uState = DFCS_PUSHED;
        }

        DrawFrameControl(hDC, &m_rcBrowseBtn, DFC_BUTTON, DFCS_BUTTONPUSH | uState);
    }

    int width = m_rcBrowseBtn.right - m_rcBrowseBtn.left;
    int height = m_rcBrowseBtn.bottom - m_rcBrowseBtn.top;
    HDC hMemDC = CreateCompatibleDC(hDC);
    HBITMAP hMaskBmp = CreateBitmap(width, height, 1, 1, NULL);
    HGDIOBJ hOldBmp = SelectObject(hMemDC, hMaskBmp);

    RECT rcArrow;
    rcArrow.left = rcArrow.top = 0;
    rcArrow.right = width;
    rcArrow.bottom = height;
    DrawFrameControl(hMemDC, &rcArrow, DFC_MENU, DFCS_MENUARROW);

    SetTextColor(hDC, GetSysColor(COLOR_BTNTEXT));
    BitBlt(hDC, m_rcBrowseBtn.left + 1, m_rcBrowseBtn.top + 1, width, height, hMemDC, 0, 0, SRCAND);
    SelectObject(hMemDC, hOldBmp);
    DeleteDC(hMemDC);
    DeleteObject(hMaskBmp);

    ReleaseDC(m_hwndSubclassedEdit, hDC);
}

bool CAutomationConfigDialog::ScreenPointInButtonRect(POINT pt)
{
    RECT rcEdit;

    GetWindowRect(m_hwndSubclassedEdit, &rcEdit);
    pt.x -= rcEdit.left;
    pt.y -= rcEdit.top;
    return !!PtInRect(&m_rcBrowseBtn, pt);
}

void CAutomationConfigDialog::OnBrowseBtnClicked()
{
    SallyActionOriginV1 origin{};
    if (!m_actions.CaptureMenu(origin)) return;
    struct PopupScope
    {
        sally::plugin_actions::DialogActionWindow& Actions;
        HMENU Menu = nullptr;
        ~PopupScope() { if (Menu) DestroyMenu(Menu); Actions.EndMenu(); }
    } scope{m_actions};
    const auto menu = scope.Menu = SalLoadMenu(g_hLangInst, IDM_BROWSE);
    if (!menu) return;
    const auto popup = GetSubMenu(menu, 0);
    for (const auto command : {ID_BROWSE, ID_SALDIR, ID_ENVVAR})
    {
        const int length = GetMenuStringW(popup, command, nullptr, 0, MF_BYCOMMAND);
        std::wstring label(static_cast<size_t>(length) + 1, L'\0');
        label.resize(GetMenuStringW(popup, command, label.data(), static_cast<int>(label.size()), MF_BYCOMMAND));
        label = m_actions.MenuLabel(command, label.c_str());
        ModifyMenuW(popup, command, MF_BYCOMMAND | MF_STRING, command, label.c_str());
    }
    RECT button = m_rcBrowseBtn;
    MapWindowPoints(m_hwndSubclassedEdit, nullptr, reinterpret_cast<POINT*>(&button), 2);
    const auto command = TrackPopupMenuEx(popup, TPM_NONOTIFY | TPM_RETURNCMD,
        button.right, button.top, m_hwndSubclassedEdit, nullptr);
    DestroyMenu(menu); scope.Menu = nullptr;
    m_actions.EndMenu();
    if (command) m_actions.Route(command, &origin);
}

void CAutomationConfigDialog::BrowseDirectory()
{
    const auto list = GetDlgItem(HWindow, IDC_DIRLIST);
    const int selected = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    if (selected < 0) return;
    const std::wstring initial = IsWindow(m_hwndSubclassedEdit) ? SPLGetWindowTextOwned(m_hwndSubclassedEdit) :
        sally::automation::GetListViewItemTextOwned(list, selected);
    std::wstring expanded;
    if (!g_oAutomationPlugin.ExpandPath(initial.c_str(), expanded)) return;
    // End the native label editor before opening the picker. Cancellation must
    // not delete its empty row until the original list generation is revalidated.
    struct BrowsingScope { bool& Flag; ~BrowsingScope() { Flag = false; } } browsing{m_bBrowsing};
    m_bBrowsing = true;
    SendMessageW(list, LVM_CANCELEDITLABEL, 0, 0);
    m_actions.Observe();
    sally::plugin_actions::DialogActionWindow::ModalOperation operation(m_actions);
    if (!operation) { m_bBrowsing = false; return; }
    std::wstring directory;
    const bool accepted = SPLGetTargetDirectoryOwned(SalamanderGeneral, HWindow, HWindow,
        SPLLoadStrOwned(SalamanderGeneral, g_hLangInst, IDS_ADDDIRTITLE).c_str(),
        SPLLoadStrOwned(SalamanderGeneral, g_hLangInst, IDS_ADDDIRDESCR).c_str(), directory, FALSE, expanded.c_str());
    const bool current = operation.Finish();
    m_bBrowsing = false;
    if (!current) return;
    if (accepted)
    {
        LVITEMW item{}; item.pszText = directory.data();
        SendMessageW(list, LVM_SETITEMTEXTW, selected, reinterpret_cast<LPARAM>(&item));
        ListView_SetColumnWidth(list, 0, LVSCW_AUTOSIZE);
    }
    else if (sally::automation::GetListViewItemTextOwned(list, selected).empty()) DeleteDirectory();
    DirSelChanged();
}

void CAutomationConfigDialog::InitializeActions()
{
    using namespace sally::automation_actions;
    const auto label = SPLLoadStrOwned(SalamanderGeneral, g_hLangInst, PaletteLabel);
    m_actions.TrackListSelectionWrites();
    m_actions.TrackEditSelectionWrites();
    m_actions.Initialize(sally::plugin_actions::GetConnection(), HWindow, L"configuration", label.c_str(), Palette,
        Lookup, Adapter, [this] { return ActionSnapshot(); },
        [this](unsigned command) { return ActionAvailable(command); },
        [this](unsigned command) { return ExecuteAction(command); }, false,
        [this](HWND focus, unsigned key, bool control, bool shift, bool alt) {
            if (focus != GetDlgItem(HWindow, IDC_DIRLIST) || IsWindow(m_hwndSubclassedEdit)) return false;
            return (!alt && (key == VK_INSERT || key == VK_DELETE || key == VK_F2)) ||
                (alt && (key == VK_UP || key == VK_DOWN));
        });
}

sally::plugin_actions::ActionState::Fields CAutomationConfigDialog::ActionSnapshot()
{
    auto fields = sally::plugin_actions::DialogActionWindow::Controls(HWindow, {IDC_ENABLEDBG});
    const auto list = GetDlgItem(HWindow, IDC_DIRLIST);
    const int count = ListView_GetItemCount(list);
    for (int i = 0; i < count; ++i)
        fields.push_back({static_cast<unsigned>(i), ListView_GetItemState(list, i, LVIS_SELECTED | LVIS_FOCUSED),
            sally::automation::GetListViewItemTextOwned(list, i)});
    if (!m_bBrowsing && IsWindow(m_hwndSubclassedEdit))
    {
        DWORD start = 0, end = 0;
        SendMessageW(m_hwndSubclassedEdit, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
        fields.push_back({IDC_DIRLIST, static_cast<std::uint64_t>(start) | (static_cast<std::uint64_t>(end) << 32),
            SPLGetWindowTextOwned(m_hwndSubclassedEdit)});
    }
    return fields;
}

bool CAutomationConfigDialog::ActionAvailable(unsigned command)
{
    using namespace sally::automation_actions;
    if (m_bBrowsing) return false;
    const auto list = GetDlgItem(HWindow, IDC_DIRLIST);
    const int selected = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    if (command == Browse || command == SallyDirectory || command == Environment) return selected >= 0;
    if (IsWindow(m_hwndSubclassedEdit)) return false; // Preserve native inline text editing.
    if (command == sally::automation_actions::NewDirectory) return true;
    if (selected < 0) return false;
    if (command == MoveUp) return selected > 0;
    if (command == MoveDown) return selected + 1 < ListView_GetItemCount(list);
    return command == sally::automation_actions::EditDirectory || command == RemoveScriptDirectory;
}

SallyActionStatusV1 CAutomationConfigDialog::ExecuteAction(unsigned command)
{
    using namespace sally::automation_actions;
    BOOL success = TRUE;
    switch (command)
    {
    case sally::automation_actions::NewDirectory: success = this->NewDirectory(); break;
    case sally::automation_actions::EditDirectory: success = this->EditDirectory(); break;
    case RemoveScriptDirectory: success = DeleteDirectory(); break;
    case MoveUp: success = MoveDirectory(-1); break;
    case MoveDown: success = MoveDirectory(1); break;
    case Browse: BrowseDirectory(); break;
    case SallyDirectory: case Environment:
        if (!IsWindow(m_hwndSubclassedEdit) && !this->EditDirectory()) return SALLY_ACTION_UNAVAILABLE;
        if (!IsWindow(m_hwndSubclassedEdit)) return SALLY_ACTION_UNAVAILABLE;
        InsertVariable(command == SallyDirectory ? L"$(SalDir)" : L"$[]", command == SallyDirectory ? -1 : 2);
        break;
    default: return SALLY_ACTION_MISSING;
    }
    return success ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
}

void CAutomationConfigDialog::InsertVariable(PCWSTR pszVar, int nCaretPos)
{
    int iStart, iEnd, nLen;

    nLen = GetWindowTextLengthW(m_hwndSubclassedEdit);
    SendMessageW(m_hwndSubclassedEdit, EM_GETSEL, (WPARAM)&iStart, (LPARAM)&iEnd);
    if (iStart == 0 && iEnd == nLen)
    {
        iStart = nLen;
        SendMessageW(m_hwndSubclassedEdit, EM_SETSEL, iStart, iStart);
    }

    SendMessageW(m_hwndSubclassedEdit, EM_REPLACESEL, TRUE, (LPARAM)pszVar);

    if (nCaretPos < 0)
    {
        iStart += (int)wcslen(pszVar);
    }
    else
    {
        iStart += nCaretPos;
    }

    SendMessageW(m_hwndSubclassedEdit, EM_SETSEL, iStart, iStart);
}
