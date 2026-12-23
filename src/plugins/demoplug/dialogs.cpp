// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

//****************************************************************************
//
// Copyright (c) 2023 Open Salamander Authors
//
// This is a part of the Open Salamander SDK library.
//
//****************************************************************************

#include "precomp.h"
#include "SallyUrls.h"

#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))

//****************************************************************************
//
// CCommonDialog
//

CCommonDialog::CCommonDialog(HINSTANCE hInstance, int resID, HWND hParent, CObjectOrigin origin)
    : CDialog(hInstance, resID, hParent, origin)
{
}

CCommonDialog::CCommonDialog(HINSTANCE hInstance, int resID, int helpID, HWND hParent, CObjectOrigin origin)
    : CDialog(hInstance, resID, helpID, hParent, origin)
{
}

INT_PTR
CCommonDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // horizontally and vertically center the dialog relative to the parent
        if (Parent != NULL)
            SalamanderGeneral->MultiMonCenterWindow(HWindow, Parent, TRUE);
        break; // ask DefDlgProc to handle focus
    }
    }
    return CDialog::DialogProc(uMsg, wParam, lParam);
}

void CCommonDialog::NotifDlgJustCreated()
{
    SalamanderGUI->ArrangeHorizontalLines(HWindow);
}

//
// ****************************************************************************
// CCommonPropSheetPage
//

void CCommonPropSheetPage::NotifDlgJustCreated()
{
    SalamanderGUI->ArrangeHorizontalLines(HWindow);
}

//
// ****************************************************************************
// CConfigPageFirst
//

CConfigPageFirst::CConfigPageFirst(sally::demo_actions::ConfigurationValues& values)
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGEFIRST, IDD_CFGPAGEFIRST, PSP_HASHELP, NULL), Values(values)
{
}

void CConfigPageFirst::Validate(CTransferInfo& ti)
{
    int dummy;                          // test value only (Validate is called when leaving the window via OK)
    ti.EditLine(IDC_TESTNUMBER, dummy); // check whether it is a number
    if (ti.IsGood() && dummy >= 10)     // ensure the number is not greater than or equal to 10
    {
        SalamanderGeneral->SalMessageBox(HWindow, L"Number must be less then 10.", L"Error",
                                         MB_OK | MB_ICONEXCLAMATION);
        ti.ErrorOn(IDC_TESTNUMBER);
        // PostMessage(GetDlgItem(HWindow, IDC_TESTNUMBER), EM_SETSEL, errorPos1, errorPos2);  // highlight the error position
    }
}

void CConfigPageFirst::Transfer(CTransferInfo& ti)
{
    if (ti.Type == ttDataToWindow)
    {
        HWND edit = GetDlgItem(HWindow, IDC_TESTSTRING);
        SendMessageW(edit, EM_LIMITTEXT, 0x7ffffffe, 0);
        SetWindowTextW(edit, Values.Text.c_str());
        SendMessageW(edit, EM_SETSEL, 0, -1);
    }
    else
        Values.Text = SPLGetDlgItemTextOwned(HWindow, IDC_TESTSTRING);
    ti.EditLine(IDC_TESTNUMBER, Values.Number);

    HWND hWnd;
    if (ti.GetControl(hWnd, IDC_COMBO))
    {
        if (ti.Type == ttDataToWindow) // Transfer() called when opening the window (data -> window)
        {
            SendMessageW(hWnd, CB_RESETCONTENT, 0, 0);
            SendMessageW(hWnd, CB_ADDSTRING, 0, (LPARAM)L"first");
            SendMessageW(hWnd, CB_ADDSTRING, 0, (LPARAM)L"second");
            SendMessageW(hWnd, CB_ADDSTRING, 0, (LPARAM)L"third");
            SendMessageW(hWnd, CB_SETCURSEL, Values.Selection, 0);
        }
        else // ttDataFromWindow; Transfer() called when OK is pressed (window -> data)
        {
            Values.Selection = (int)SendMessage(hWnd, CB_GETCURSEL, 0, 0);
        }
    }
}

//
// ****************************************************************************
// CConfigPageSecond
//

CConfigPageSecond::CConfigPageSecond(sally::demo_actions::ConfigurationValues& values)
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGESECOND, 0, NULL), Values(values) // second config page has no help
{
}

void CConfigPageSecond::Transfer(CTransferInfo& ti)
{
    ti.CheckBox(IDC_CHECK, Values.CheckBox);

    ti.RadioButton(IDC_RADIO1, 10, Values.RadioBox);
    ti.RadioButton(IDC_RADIO2, 13, Values.RadioBox);
    ti.RadioButton(IDC_RADIO3, 20, Values.RadioBox);
}

//
// ****************************************************************************
// CConfigPageViewer
//

CConfigPageViewer::CConfigPageViewer(sally::demo_actions::ConfigurationValues& values)
    : CCommonPropSheetPage(NULL, HLanguage, IDD_CFGPAGEVIEWER, IDD_CFGPAGEVIEWER, PSP_HASHELP, NULL), Values(values)
{
}

void CConfigPageViewer::Transfer(CTransferInfo& ti)
{
    ti.RadioButton(IDC_CFG_SAVEPOSONCLOSE, 1, Values.SavePosition);
    ti.RadioButton(IDC_CFG_SETBYMAINWINDOW, 0, Values.SavePosition);
}

//
// ****************************************************************************
// CConfigDialog
//

// helper object for centering the configuration dialog relative to the parent
class CCenteredPropertyWindow : public CWindow
{
protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        switch (uMsg)
        {
        case WM_WINDOWPOSCHANGING:
        {
            WINDOWPOS* pos = (WINDOWPOS*)lParam;
            if (pos->flags & SWP_SHOWWINDOW)
            {
                HWND hParent = GetParent(HWindow);
                if (hParent != NULL)
                    SalamanderGeneral->MultiMonCenterWindow(HWindow, hParent, TRUE);
            }
            break;
        }

        case WM_APP + 1000: // detach from the dialog (it is already centered)
        {
            DetachWindow();
            delete this; // a bit ugly, but nothing will touch 'this' anymore, so it is fine
            return 0;
        }
        }
        return CWindow::WindowProc(uMsg, wParam, lParam);
    }
};

#ifndef LPDLGTEMPLATEEX
#include <pshpack1.h>
typedef struct DLGTEMPLATEEX
{
    WORD dlgVer;
    WORD signature;
    DWORD helpID;
    DWORD exStyle;
    DWORD style;
    WORD cDlgItems;
    short x;
    short y;
    short cx;
    short cy;
} DLGTEMPLATEEX, *LPDLGTEMPLATEEX;
#include <poppack.h>
#endif // LPDLGTEMPLATEEX

// helper callback for centering the configuration dialog relative to the parent and removing the '?' button from the caption
int CALLBACK CenterCallback(HWND HWindow, UINT uMsg, LPARAM lParam)
{
    if (uMsg == PSCB_INITIALIZED) // attach to the dialog
    {
        CCenteredPropertyWindow* wnd = new CCenteredPropertyWindow;
        if (wnd != NULL)
        {
            wnd->AttachToWindow(HWindow);
            if (wnd->HWindow == NULL)
                delete wnd; // window is not attached, dispose of it right away
            else
            {
                PostMessage(wnd->HWindow, WM_APP + 1000, 0, 0); // to detach CCenteredPropertyWindow from the dialog
            }
        }
    }
    if (uMsg == PSCB_PRECREATE) // remove the '?' button from the property sheet header
    {
        // Remove the DS_CONTEXTHELP style from the dialog box template
        if (((LPDLGTEMPLATEEX)lParam)->signature == 0xFFFF)
            ((LPDLGTEMPLATEEX)lParam)->style &= ~DS_CONTEXTHELP;
        else
            ((LPDLGTEMPLATE)lParam)->style &= ~DS_CONTEXTHELP;
    }
    return 0;
}

CConfigDialog::CConfigDialog(HWND parent, sally::demo_actions::ConfigurationValues& values)
    : CPropertyDialog(parent, HLanguage, LangStr(IDS_CFG_TITLE).c_str(),
                      values.LastPage, PSH_USECALLBACK | PSH_NOAPPLYNOW | PSH_HASHELP,
                      NULL, &values.LastPage, CenterCallback),
      PageFirst(values), PageSecond(values), PageViewer(values)
{
    Add(&PageFirst);
    Add(&PageSecond);
    Add(&PageViewer);
}

//
// ****************************************************************************
// CPathDialog
//

CPathDialog::CPathDialog(HWND parent, std::wstring& path, BOOL* filePath)
    : CCommonDialog(HLanguage, IDD_PATHDLG, IDD_PATHDLG, parent)
{
    Path = &path;
    FilePath = filePath;
}

void CPathDialog::Transfer(CTransferInfo& ti)
{
    if (ti.Type == ttDataToWindow)
    {
        HWND edit = GetDlgItem(HWindow, IDC_PATHSTRING);
        SendMessageW(edit, EM_LIMITTEXT, 0x7ffffffe, 0);
        SetWindowTextW(edit, Path->c_str());
        SendMessageW(edit, EM_SETSEL, 0, -1);
    }
    else
        *Path = SPLGetDlgItemTextOwned(HWindow, IDC_PATHSTRING);
    ti.CheckBox(IDC_FILECHECK, *FilePath);
}

INT_PTR
CPathDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CPathDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        /*
      SetFocus(GetDlgItem(HWindow, IDOK));  // we want our own focus handling
      CDialog::DialogProc(uMsg, wParam, lParam);
      return FALSE;
*/
        break; // ask DefDlgProc to handle focus
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//****************************************************************************
//
// CToolTipExample
//

class CToolTipExample : public CWindow
{
public:
    CToolTipExample(HWND hDlg, int ctrlID) : CWindow(hDlg, ctrlID) {}

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        switch (uMsg)
        {
        case WM_MOUSEMOVE:
        {
            DWORD mousePos = GetMessagePos();
            POINT p;
            p.x = GET_X_LPARAM(mousePos);
            p.y = GET_Y_LPARAM(mousePos);

            BOOL hit = (WindowFromPoint(p) == HWindow);

            if (GetCapture() == HWindow)
            {
                if (!hit)
                {
                    ReleaseCapture();
                }
            }
            else
            {
                if (hit)
                {
                    SalamanderGUI->SetCurrentToolTip(HWindow, 0);
                    SetCapture(HWindow);
                }
            }
            break;
        }

        case WM_CAPTURECHANGED:
        {
            SalamanderGUI->SetCurrentToolTip(NULL, 0);
            break;
        }

        case WM_USER_TTGETTEXTW:
        {
            DWORD id = (DWORD)wParam;
            wchar_t* text = (wchar_t*)lParam;
            SalStrCopyN(text, L"ToolTip", TOOLTIP_TEXT_MAX);
            return 0;
        }
        }
        return CWindow::WindowProc(uMsg, wParam, lParam);
    }
};

//****************************************************************************
//
// CCtrlExampleDialog
//

CCtrlExampleDialog::CCtrlExampleDialog(HWND hParent)
    : CCommonDialog(HLanguage, IDD_CTRLEXAMPLE, hParent)
{
    TimerStarted = FALSE;
    StringTemplate.clear();
    Text = NULL;
    CachedText = NULL;
    Progress = NULL;
    ProgressNumber = 0;
    LastTickCount = 0;
}

BOOL CCtrlExampleDialog::CreateChilds()
{
    CGUIStaticTextAbstract* text;

    Text = SalamanderGUI->AttachStaticText(HWindow, IDC_CE_STNONE, 0);
    if (Text == NULL)
        return FALSE;

    CachedText = SalamanderGUI->AttachStaticText(HWindow, IDC_CE_STCACHE, STF_CACHED_PAINT);
    if (CachedText == NULL)
        return FALSE;

    text = SalamanderGUI->AttachStaticText(HWindow, IDC_CE_STBOLD, STF_BOLD | STF_HANDLEPREFIX);
    if (text == NULL)
        return FALSE;

    text = SalamanderGUI->AttachStaticText(HWindow, IDC_CE_STUNDERLINE, STF_UNDERLINE);
    if (text == NULL)
        return FALSE;

    text = SalamanderGUI->AttachStaticText(HWindow, IDC_CE_STEND, STF_END_ELLIPSIS);
    if (text == NULL)
        return FALSE;

    text = SalamanderGUI->AttachStaticText(HWindow, IDC_CE_STPATH, STF_PATH_ELLIPSIS);
    if (text == NULL)
        return FALSE;

    text = SalamanderGUI->AttachStaticText(HWindow, IDC_CE_STPATH2, STF_PATH_ELLIPSIS);
    if (text == NULL)
        return FALSE;
    text->SetPathSeparator('/');

    CGUIHyperLinkAbstract* hl;

    // A hyperlink can be reached in the dialog via the keyboard if the .RC assigns it the WS_TABSTOP style.
    hl = SalamanderGUI->AttachHyperLink(HWindow, IDC_CE_HLOPEN, STF_UNDERLINE | STF_HYPERLINK_COLOR);
    if (hl == NULL)
        return FALSE;
    hl->SetActionPostCommand(sally::demo_actions::OpenProject);

    hl = SalamanderGUI->AttachHyperLink(HWindow, IDC_CE_HLCOMMAND, STF_UNDERLINE | STF_HYPERLINK_COLOR);
    if (hl == NULL)
        return FALSE;
    hl->SetActionPostCommand(CM_POSTEDCOMMAND);

    hl = SalamanderGUI->AttachHyperLink(HWindow, IDC_CE_HLHINT, STF_DOTUNDERLINE);
    if (hl == NULL)
        return FALSE;
    hl->SetActionShowHint(L"text 1 text 1 text 1 text 1\ntext 2 text 2 text 2 ");

    Progress = SalamanderGUI->AttachProgressBar(HWindow, IDC_CE_PROGRESS);
    if (Progress == NULL)
        return FALSE;

    Progress2 = SalamanderGUI->AttachProgressBar(HWindow, IDC_CE_PROGRESS2);
    if (Progress2 == NULL)
        return FALSE;

    SalamanderGUI->ChangeToArrowButton(HWindow, IDC_CE_PB);

    if (!SalamanderGUI->AttachButton(HWindow, IDC_CE_PBTEXT, BTF_RIGHTARROW))
        return FALSE;

    if (!SalamanderGUI->AttachButton(HWindow, IDC_CE_PBDROP, BTF_DROPDOWN))
        return FALSE;

    CGUIColorArrowButtonAbstract* colorArrowButton;
    colorArrowButton = SalamanderGUI->AttachColorArrowButton(HWindow, IDC_CE_PBCOLOR, TRUE);
    if (colorArrowButton == NULL)
        return FALSE;
    colorArrowButton->SetColor(RGB(0, 128, 255), RGB(0, 128, 255));

    colorArrowButton = SalamanderGUI->AttachColorArrowButton(HWindow, IDC_CE_PBCOLOR2, TRUE);
    if (colorArrowButton == NULL)
        return FALSE;
    colorArrowButton->SetColor(RGB(0, 0, 0), RGB(255, 255, 0));

    new CToolTipExample(HWindow, IDC_CE_TOOLTIP);

    CGUIToolbarHeaderAbstract* toolbarHeader = NULL;
    toolbarHeader = SalamanderGUI->AttachToolbarHeader(HWindow, IDC_LIST_HEADER, GetDlgItem(HWindow, IDC_LIST), TLBHDRMASK_MODIFY | TLBHDRMASK_UP | TLBHDRMASK_DOWN);
    if (toolbarHeader != NULL)
    {
        //    toolbarHeader->EnableToolbar(TLBHDRMASK_UP | TLBHDRMASK_DOWN);
        //    toolbarHeader->CheckToolbar(TLBHDRMASK_UP);
    }

    return TRUE;
}

INT_PTR
CCtrlExampleDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CPathDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    if (uMsg == WM_COMMAND)
    {
        auto command = static_cast<unsigned>(LOWORD(wParam));
        if (command == IDC_LIST_HEADER)
        {
            if (HIWORD(wParam) == TLBHDR_MODIFY) command = sally::demo_actions::Modify;
            else if (HIWORD(wParam) == TLBHDR_UP) command = sally::demo_actions::MoveUp;
            else if (HIWORD(wParam) == TLBHDR_DOWN) command = sally::demo_actions::MoveDown;
        }
        if (ForwardedAction == command) ForwardedAction = 0;
        else if (Commands.Connected() && sally::demo_actions::Lookup(L"controls", command))
        {
            if (ActionInputCaptured) { ActionInputCaptured = false; Commands.Route(command, &ActionInputOrigin); }
            return TRUE;
        }
    }

    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        if (!CreateChilds())
        {
            EndDialog(HWindow, IDCANCEL); // cancel modal initialization when a control cannot attach
            return FALSE;           // stop processing
        }
        StringTemplate = SPLGetDlgItemTextOwned(HWindow, IDC_CE_ST);
        TimerStarted = SetTimer(HWindow, 1, 20, NULL) != 0;
        //Progress2->SetProgress(450, NULL);

        CQuadWord current(123456, 0);
        CQuadWord total(543267, 0);
        Progress2->SetProgress2(current, total, NULL);

        //Progress2->SetSelfMoveTime(0); // progress moves on every WM_TIMER
        Progress2->SetSelfMoveTime(1000); // automatic movement for one second
        Progress2->SetSelfMoveSpeed(100); // speed: 10 moves per second
        break;
    }

    case WM_TIMER:
    {
        Progress2->SetProgress(-1, NULL);
        DWORD ticks = SalGetTickCount();
        const std::wstring text = SPLFormatStringOwned(StringTemplate.c_str(), ticks);
        int i;
        for (i = 0; i < 50; i++) // emphasize the blinking effect
        {
            SetDlgItemTextW(HWindow, IDC_CE_ST, text.c_str());
            Text->SetText(text.c_str());
            CachedText->SetText(text.c_str());
        }

        ProgressNumber += 1;

        // update the progress bar every 100 ms
        if (ticks - LastTickCount > 100)
        {
            LastTickCount = ticks;

            if (ProgressNumber > 1200) // grows 0..1000; 1001-1200 waits for 100%
            {
                ProgressNumber = 0;
            }
            Progress->SetProgress(ProgressNumber, NULL);

            // unknown progress, move the rectangle from left to right and back
            //        Progress2->SetProgress(-1);
        }

        break;
    }

    case WM_DESTROY:
    {
        if (TimerStarted)
            KillTimer(HWindow, 1);
        break;
    }

    case WM_LBUTTONDOWN:
    {
        SetCapture(HWindow);
        break;
    }

    case WM_LBUTTONUP:
    {
        ReleaseCapture();
        break;
    }

    case WM_MOUSEMOVE:
    {
        if (GetCapture() == HWindow)
        {
            DWORD pos = GetMessagePos();
            short xPos = GET_X_LPARAM(pos);

            HWND hWnd = GetDlgItem(HWindow, IDC_CE_STNONE);
            RECT r;
            GetWindowRect(hWnd, &r);
            if (xPos >= r.left && xPos < r.right)
                r.right = xPos;
            int width = r.right - r.left;
            int height = r.bottom - r.top;

            SetWindowPos(GetDlgItem(HWindow, IDC_CE_STEND), NULL, 0, 0, width, height, SWP_NOZORDER | SWP_NOMOVE);
            SetWindowPos(GetDlgItem(HWindow, IDC_CE_STPATH), NULL, 0, 0, width, height, SWP_NOZORDER | SWP_NOMOVE);
            SetWindowPos(GetDlgItem(HWindow, IDC_CE_STPATH2), NULL, 0, 0, width, height, SWP_NOZORDER | SWP_NOMOVE);
        }
        break;
    }

    case WM_USER_BUTTONDROPDOWN:
    {
        CGUIMenuPopupAbstract* popup = SalamanderGUI->CreateMenuPopup();
        if (popup != NULL)
        {
            RECT r;
            GetWindowRect(GetDlgItem(HWindow, (int)wParam), &r);

            MENU_ITEM_INFO mii;
            mii.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_ID;
            mii.Type = MENU_TYPE_STRING;

            wchar_t buffDrop[] = L"Drop";
            mii.String = buffDrop;
            mii.ID = 1;
            popup->InsertItem(-1, TRUE, &mii);

            wchar_t buffDropSpecial[] = L"Drop Special";
            mii.String = buffDropSpecial;
            mii.ID = 2;
            popup->InsertItem(-1, TRUE, &mii);

            // using salamander popup menu
            //popup->Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON,
            //             r.left, r.bottom, HWindow, &r);

            // using windows popup menu
            HMENU hMenu = CreatePopupMenu();
            popup->FillMenuHandle(hMenu);
            TPMPARAMS tpm;
            tpm.cbSize = sizeof(tpm);
            tpm.rcExclude = r;
            DWORD flags = TPM_RETURNCMD | TPM_LEFTALIGN;
            if (LOWORD(wParam) == IDC_CE_PB)
                flags |= TPM_HORIZONTAL;
            else
                flags |= TPM_VERTICAL;
            TrackPopupMenuEx(hMenu, flags, r.left, r.bottom, HWindow, &tpm);
            DestroyMenu(hMenu);

            SalamanderGUI->DestroyMenuPopup(popup);
        }

        return 0;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case sally::demo_actions::OpenProject:
            ShellExecuteW(HWindow, L"open", Sally::Urls::Repository, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        case CM_POSTEDCOMMAND:
        {
            SalamanderGeneral->SalMessageBox(HWindow, L"SOMETHING", L"Demo plugin",
                                             MB_OK | MB_ICONINFORMATION);
            return 0;
        }

        case IDC_CE_PBCOLOR2:
        case IDC_CE_PBCOLOR:
        case IDC_CE_PBTEXT:
        case IDC_CE_PB:
        {
            CGUIMenuPopupAbstract* popup = SalamanderGUI->CreateMenuPopup();
            if (popup != NULL)
            {
                MENU_ITEM_INFO mii;
                mii.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_ID;
                mii.Type = MENU_TYPE_STRING;

                wchar_t buffItem1[] = L"Item 1";
                mii.String = buffItem1;
                mii.ID = 1;
                popup->InsertItem(-1, TRUE, &mii);

                wchar_t buffItem2[] = L"Item xxxxx 2";
                mii.String = buffItem2;
                mii.ID = 2;
                popup->InsertItem(-1, TRUE, &mii);

                wchar_t buffItem3[] = L"Item 3";
                mii.String = buffItem3;
                mii.ID = 3;
                popup->InsertItem(-1, TRUE, &mii);

                RECT r;
                GetWindowRect(GetDlgItem(HWindow, LOWORD(wParam)), &r);

                DWORD cmd;
                if (LOWORD(wParam) == IDC_CE_PB || LOWORD(wParam) == IDC_CE_PBTEXT)
                {
                    // use the standard menu
                    HMENU hMenu = CreatePopupMenu();
                    popup->FillMenuHandle(hMenu);
                    TPMPARAMS tpm;
                    tpm.cbSize = sizeof(tpm);
                    tpm.rcExclude = r;
                    DWORD flags = TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN;
                    if (LOWORD(wParam) == IDC_CE_PB)
                        flags |= TPM_HORIZONTAL;
                    else
                        flags |= TPM_VERTICAL;
                    cmd = TrackPopupMenuEx(hMenu, flags, r.right, r.top, HWindow, &tpm);
                    DestroyMenu(hMenu);
                }
                else
                {
                    // use our custom menu
                    DWORD flags = MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON /*| MENU_TRACK_LEFTALIGN*/;
                    if (LOWORD(wParam) == IDC_CE_PBCOLOR)
                        flags |= /*MENU_TRACK_HORIZONTAL*/ 0;
                    else
                        flags |= MENU_TRACK_VERTICAL;
                    cmd = popup->Track(flags, r.right, r.top, HWindow, &r);
                }
                if (cmd != 0)
                {
                    // do something
                }
                SalamanderGUI->DestroyMenuPopup(popup);
            }
            return 0;
        }

        case sally::demo_actions::Modify:
        case sally::demo_actions::MoveUp:
        case sally::demo_actions::MoveDown:
        case IDC_LIST_HEADER:
        {
            if (GetFocus() != GetDlgItem(HWindow, IDC_LIST))
                SetFocus(GetDlgItem(HWindow, IDC_LIST));
            const auto notification = LOWORD(wParam) == sally::demo_actions::Modify ? TLBHDR_MODIFY :
                LOWORD(wParam) == sally::demo_actions::MoveUp ? TLBHDR_UP :
                LOWORD(wParam) == sally::demo_actions::MoveDown ? TLBHDR_DOWN : HIWORD(wParam);
            switch (notification)
            {
            case TLBHDR_MODIFY:
                MessageBoxW(HWindow, L"Modify", L"ToolbarHeader", MB_OK);
                break;
            case TLBHDR_UP:
                MessageBoxW(HWindow, L"Up", L"ToolbarHeader", MB_OK);
                break;
            case TLBHDR_DOWN:
                MessageBoxW(HWindow, L"Down", L"ToolbarHeader", MB_OK);
                break;
            }
            return 0;
        }
        }
        break;
    }
    }
    if (uMsg == WM_DESTROY) Commands.Close();
    const auto result = CCommonDialog::DialogProc(uMsg, wParam, lParam);
    if (uMsg == WM_INITDIALOG) InitializeActions();
    return result;
}

void CCtrlExampleDialog::InitializeActions()
{
    const auto label = LangStr(sally::demo_actions::PaletteLabel);
    Commands.Initialize(sally::plugin_actions::GetConnection(), HWindow, L"controls", label.c_str(),
        sally::demo_actions::Palette, sally::demo_actions::Lookup, sally::demo_actions::Adapter,
        [this] { return sally::plugin_actions::DialogActionWindow::Controls(HWindow, {IDC_CE_HLOPEN, IDC_CE_HLCOMMAND, IDC_LIST}); },
        [](unsigned) { return true; }, [this](unsigned command) {
            sally::plugin_actions::DialogActionWindow::ModalOperation modal(Commands);
            if (!modal) return SALLY_ACTION_UNAVAILABLE;
            ForwardedAction = command; DialogProc(WM_COMMAND, command, 0); ForwardedAction = 0;
            return SALLY_ACTION_OK;
        });
    Commands.TrackListSelectionWrites();
    Commands.SetInputStarted([this] {
        ActionInputCaptured = Commands.CaptureMenu(ActionInputOrigin); Commands.EndMenu();
    });
}
