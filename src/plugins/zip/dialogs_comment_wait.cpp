// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include <crtdbg.h>
#include <ostream>
#include <commctrl.h>
#include <stdio.h>

#include "versinfo.rh2"

#include "spl_com.h"
#include "spl_base.h"
#include "spl_gen.h"
#include "spl_arc.h"
#include "spl_menu.h"
#include "dbg.h"

#include "array2.h"

#include "selfextr\\comdefs.h"
#include "config.h"
#include "typecons.h"
#include "zip.rh"
#include "zip.rh2"
#include "lang\lang.rh"
#include "chicon.h"
#include "common.h"
#include "add_del.h"
#include "dialogs.h"
//#include "prevsfx.h"

//******************************************************************************
//
// CCommentDialog
//


LRESULT CALLBACK EditControlProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR subclass, DWORD_PTR)
try
{
    CALL_STACK_MESSAGE4("EditControlProc(, 0x%X, 0x%IX, 0x%IX)", uMsg, wParam,
                        lParam);
    switch (uMsg)
    {
    case WM_ERASEBKGND:
    {
        TEXTMETRIC tm;
        HGDIOBJ hOldFont = SelectObject((HDC)wParam, (HFONT)SendMessage(hWnd, WM_GETFONT, 0, 0));
        GetTextMetrics((HDC)wParam, &tm);
        SelectObject((HDC)wParam, hOldFont);
        RECT rc;
        GetClientRect(hWnd, &rc);
        int clwidth = rc.right - rc.left;
        rc.top = (LONG)((SendMessage(hWnd, EM_GETLINECOUNT, 0, 0) -
                         SendMessage(hWnd, EM_GETFIRSTVISIBLELINE, 0, 0)) *
                            tm.tmHeight +
                        1);
        if (rc.top < rc.bottom)
        {
            FillRect((HDC)wParam, &rc, (HBRUSH)(COLOR_WINDOW + 1));
            rc.bottom = rc.top;
        }
        else
        {
            rc.top = rc.bottom - (rc.bottom - 1) % tm.tmHeight;
            if (rc.top < rc.bottom)
            {
                FillRect((HDC)wParam, &rc, (HBRUSH)(COLOR_WINDOW + 1));
                rc.bottom = rc.top;
            }
        }
        rc.top = 1;
        int m = (int)SendMessage(hWnd, EM_GETMARGINS, 0, 0);
        rc.left = 0;
        rc.right = LOWORD(m);
        FillRect((HDC)wParam, &rc, (HBRUSH)(COLOR_WINDOW + 1));
        rc.left = clwidth - HIWORD(m);
        rc.right = clwidth;
        FillRect((HDC)wParam, &rc, (HBRUSH)(COLOR_WINDOW + 1));
        rc.left = 0;
        rc.right = clwidth;
        rc.top = 0;
        rc.bottom = 1;
        FillRect((HDC)wParam, &rc, (HBRUSH)(COLOR_WINDOW + 1));
        return TRUE;
    }
    }
    if (uMsg == WM_NCDESTROY) RemoveWindowSubclass(hWnd, EditControlProc, subclass);
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}
catch (...)
{
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

INT_PTR WINAPI CommentDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CCommentDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CCommentDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_COMMENT, [dlg](unsigned command) {
                return dlg->DialogProc(WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(dlg->Dlg, command)));
            })) PostMessageW(hDlg, WM_COMMAND, IDCANCEL, 0);
        return result;
    }
    if (!dlg) return FALSE;
    if (dlg->NamedActions.Message(uMsg, wParam, lParam)) return TRUE;
    if (uMsg == WM_COMMAND && dlg->NamedActions.Route(LOWORD(wParam))) return TRUE;
    const auto result = dlg->DialogProc(uMsg, wParam, lParam);
    if (uMsg == WM_NCDESTROY)
    {
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, 0);
        dlg->Dlg = nullptr;
    }
    return result;
}
catch (...)
{
    if (uMsg == WM_NCDESTROY) SetWindowLongPtrW(hDlg, GWLP_USERDATA, 0);
    else if (IsWindow(hDlg)) PostMessageW(hDlg, WM_COMMAND, IDCANCEL, 0);
    return FALSE;
}

INT_PTR
CCommentDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CCommentDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_COMMENT),
                          Parent, CommentDlgProc, (LPARAM)this);
}

INT_PTR
CCommentDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CCommentDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);

    case WM_SHOWWINDOW:
        if (FirstShow)
        {
            // clear the selection of the entire text
            SendMessage(CommentHWnd, EM_SETSEL, 0, 0);
            FirstShow = FALSE;
        }
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDCANCEL:
            return OnCancel();

        //menu
        case CM_SAVE:
            Saved = Save();
            return TRUE;

        case CM_CLOSE:
            return OnCancel();
        }
        break;

    case WM_SIZE:
    {
        switch (wParam)
        {
        case SIZE_MAXIMIZED:
        case SIZE_RESTORED:
            SetWindowPos(CommentHWnd, 0, 0, 0, LOWORD(lParam), HIWORD(lParam), SWP_NOMOVE | SWP_NOZORDER);
        }
        return TRUE;
    }

    case WM_DESTROY:
    {
        RemoveWindowSubclass(CommentHWnd, EditControlProc, 1);
    }
    }
    return FALSE;
}

BOOL CCommentDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CCommentDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    CommentHWnd = GetDlgItem(Dlg, IDC_COMMENT);

    SetWindowSubclass(CommentHWnd, EditControlProc, 1, 0);

    SetDlgItemZipLegacyText(Dlg, IDC_COMMENT, PackObject->Comment);
    SendDlgItemMessage(Dlg, IDC_COMMENT, EM_SETLIMITTEXT, MAX_ZIPCOMMENT, 0);

    // The archive path is an application-owned UTF-16 filesystem identity.
    const std::wstring title = SPLFormatStringOwned(
        LangStr(IDS_COMMENTDLGTITLE).c_str(), PackObject->ZipName.c_str());
    SetWindowTextW(Dlg, title.c_str());
    SendMessage(Dlg, WM_SETICON, ICON_SMALL, (WPARAM)LoadIcon(DLLInstance, MAKEINTRESOURCE(IDI_COMMENT)));

    // disable the 'save' item
    if (PackObject->MultiVol)
    {
        HMENU menu = GetMenu(Dlg);
        if (menu)
        {
            MENUITEMINFO mi;
            memset(&mi, 0, sizeof(mi));
            mi.cbSize = sizeof(mi);
            mi.fMask = MIIM_STATE;
            mi.fState = MFS_DISABLED;
            SetMenuItemInfo(menu, CM_SAVE, FALSE, &mi);
        }
    }
    // set a thin frame
    LONG style = GetWindowLong(CommentHWnd, GWL_EXSTYLE);
    if (style)
    {
        style = style & ~(LONG)WS_EX_CLIENTEDGE | WS_EX_STATICEDGE;
        SetWindowLong(CommentHWnd, GWL_EXSTYLE, style);
        //SetWindowPos(hwndPath, 0, 0, 0, w, ShortPathControlHeigth, SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    RECT r;
    if (GetWindowRect(Parent, &r))
    {
        SetWindowPos(Dlg, 0, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
    }

    //CenterDlgToParent();
    return TRUE;
}

BOOL CCommentDialog::OnCancel()
{
    CALL_STACK_MESSAGE1("CCommentDialog::OnCancel()");
    if (NamedActions.Busy()) return TRUE;
    if (!PackObject->MultiVol && SendMessage(CommentHWnd, EM_GETMODIFY, 0, 0))
    {
        const bool connected = NamedActions.Window.Connected();
        std::optional<sally::plugin_actions::DialogActionWindow::ModalOperation> confirmation;
        if (connected)
        {
            confirmation.emplace(NamedActions.Window);
            if (!*confirmation) return TRUE;
        }
        const auto choice = SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_COMMENTMODIFIED).c_str(), LoadStrW(IDS_PLUGINNAME).c_str(), MB_YESNOCANCEL | MB_ICONEXCLAMATION);
        if (confirmation && !confirmation->Finish()) return TRUE;
        switch (choice)
        {
        case IDYES:
            Saved = false;
            if (!NamedActions.Route(CM_SAVE)) Saved = Save();
            if (!Saved || SendMessageW(CommentHWnd, EM_GETMODIFY, 0, 0)) return TRUE;
        case IDNO:
            break;
        default:
            return TRUE;
        }
    }

    EndDialog(Dlg, IDOK);
    return TRUE;
}

BOOL CCommentDialog::Save()
{
    CALL_STACK_MESSAGE1("CCommentDialog::Save()");
    if (PackObject->MultiVol)
        return FALSE;
    std::string staged;
    if (!ReadDlgItemZipLegacyTextExact(Dlg, IDC_COMMENT, staged) ||
        staged.size() > MAX_ZIPCOMMENT)
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_LOWMEM).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    if (sally::plugin_actions::GetConnection() && !NamedActions.Continuation()) return FALSE;
    std::memcpy(PackObject->Comment, staged.c_str(), staged.size() + 1);
    int ret = PackObject->SaveComment();
    if (ret)
    {
        if (ret != IDS_NODISPLAY)
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(ret).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    std::string current;
    if (ReadDlgItemZipLegacyTextExact(Dlg, IDC_COMMENT, current) && current == staged)
        SendMessage(CommentHWnd, EM_SETMODIFY, FALSE, 0);

    return TRUE;
}

//******************************************************************************
//
// CWaitForDialog
//

INT_PTR WINAPI WaitForDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CWaitForDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CWaitForDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_WAITFOR, [dlg](unsigned command) {
                return dlg->DialogProc(WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(dlg->Dlg, command)));
            })) PostMessageW(hDlg, WM_COMMAND, IDCANCEL, 0);
        return result;
    }
    if (!dlg) return FALSE;
    if (dlg->NamedActions.Message(uMsg, wParam, lParam)) return TRUE;
    if (uMsg == WM_COMMAND && dlg->NamedActions.Route(LOWORD(wParam))) return TRUE;
    const auto result = dlg->DialogProc(uMsg, wParam, lParam);
    if (uMsg == WM_NCDESTROY)
    {
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, 0);
        dlg->Dlg = nullptr;
    }
    return result;
}
catch (...)
{
    if (uMsg == WM_NCDESTROY) SetWindowLongPtrW(hDlg, GWLP_USERDATA, 0);
    else if (IsWindow(hDlg)) PostMessageW(hDlg, WM_COMMAND, IDCANCEL, 0);
    return FALSE;
}

INT_PTR
CWaitForDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CWaitForDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_WAITFOR),
                          Parent, WaitForDlgProc, (LPARAM)this);
}

INT_PTR
CWaitForDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CWaitForDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            return OnOK();

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;

        case IDHELP:
            SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_WAITFOR, FALSE);
            return TRUE;
        }
        break;

    case WM_HELP:
        SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_WAITFOR, FALSE);
        return TRUE;
    }
    return FALSE;
}

BOOL CWaitForDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CWaitForDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    SetDlgItemTextW(Dlg, IDC_STATIC_2, LoadStrW(IDS_WAITFOR_INFO).c_str());
    SetDlgItemTextW(Dlg, IDC_FILENAME, WaitFor.c_str());
    SendDlgItemMessage(Dlg, IDC_FILENAME, EM_SETLIMITTEXT, 0, 0);

    CenterDlgToParent();
    return TRUE;
}

BOOL CWaitForDialog::OnOK()
{
    CALL_STACK_MESSAGE1("CWaitForDialog::OnOK()");
    WaitFor = SPLGetDlgItemTextOwned(Dlg, IDC_FILENAME);
    std::string encoded;
    if (!TryWideToZipText(WaitFor.c_str(), encoded) || encoded.size() >= EncodedCapacity)
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_TOOLONGNAME).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    memcpy(EncodedOutput, encoded.c_str(), encoded.size() + 1);
    EndDialog(Dlg, IDOK);
    return TRUE;
}

INT_PTR
WaitForDialog(HWND parent, char* waitFor, size_t waitForCapacity)
{
    CALL_STACK_MESSAGE1("WaitForDialog(, )");
    CWaitForDialog dlg(parent, waitFor, waitForCapacity);
    return dlg.Proceed();
}

//******************************************************************************
//
// CChangeTextDialog
//

INT_PTR WINAPI ChangeTextDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CChangeTextsDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CChangeTextsDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_CHANGELANG, [dlg](unsigned command) {
                return dlg->DialogProc(WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(dlg->Dlg, command)));
            })) PostMessageW(hDlg, WM_COMMAND, IDCANCEL, 0);
        return result;
    }
    if (!dlg) return FALSE;
    if (dlg->NamedActions.Message(uMsg, wParam, lParam)) return TRUE;
    if (uMsg == WM_COMMAND && dlg->NamedActions.Route(LOWORD(wParam))) return TRUE;
    const auto result = dlg->DialogProc(uMsg, wParam, lParam);
    if (uMsg == WM_NCDESTROY)
    {
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, 0);
        dlg->Dlg = nullptr;
    }
    return result;
}
catch (...)
{
    if (uMsg == WM_NCDESTROY) SetWindowLongPtrW(hDlg, GWLP_USERDATA, 0);
    else if (IsWindow(hDlg)) PostMessageW(hDlg, WM_COMMAND, IDCANCEL, 0);
    return FALSE;
}

INT_PTR
CChangeTextsDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CChangeTextDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_CHANGELANG),
                          Parent, ChangeTextDlgProc, (LPARAM)this);
}

INT_PTR
CChangeTextsDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CChangeTextsDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        SendDlgItemMessage(Dlg, IDC_ASK, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
        CenterDlgToParent();
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            if (SendDlgItemMessage(Dlg, IDC_ASK, BM_GETCHECK, 0, 0) == BST_CHECKED)
                *ChangeLangReaction = CLR_ASK;
            if (SendDlgItemMessage(Dlg, IDC_REPLACE, BM_GETCHECK, 0, 0) == BST_CHECKED)
                *ChangeLangReaction = CLR_REPLACE;
            if (SendDlgItemMessage(Dlg, IDC_LEAVE, BM_GETCHECK, 0, 0) == BST_CHECKED)
                *ChangeLangReaction = CLR_PRESERVE;
            EndDialog(Dlg, IDOK);
            return TRUE;

        case IDCANCEL:
            if (SendDlgItemMessage(Dlg, IDC_ASK, BM_GETCHECK, 0, 0) == BST_CHECKED)
                *ChangeLangReaction = CLR_ASK;
            if (SendDlgItemMessage(Dlg, IDC_REPLACE, BM_GETCHECK, 0, 0) == BST_CHECKED)
                *ChangeLangReaction = CLR_REPLACE;
            if (SendDlgItemMessage(Dlg, IDC_LEAVE, BM_GETCHECK, 0, 0) == BST_CHECKED)
                *ChangeLangReaction = CLR_PRESERVE;
            EndDialog(Dlg, IDCANCEL);
            return TRUE;

        case IDHELP:
            SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_CHANGELANG, FALSE);
            return TRUE;
        }
        break;
    case WM_HELP:
        SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_CHANGELANG, FALSE);
        return TRUE;
    }
    return FALSE;
}

INT_PTR
ChangeTextsDialog(HWND parent, int* changeLangReaction)
{
    CALL_STACK_MESSAGE1("ChangeTextsDialog(, )");
    CChangeTextsDialog dlg(parent, changeLangReaction);
    return dlg.Proceed();
}

//******************************************************************************
//
// other functions
//

BOOL LoadSfxLangs(HWND dlg, const wchar_t* selectedSfxFile, bool isConfig)
{
    CALL_STACK_MESSAGE2("LoadSfxLangs(, , %d)", isConfig);
    if (!SfxLanguages)
    {
        if (!LoadLangChache(dlg) && !isConfig)
            return FALSE;
    }

    CSfxLang* lang;
    int index;
    // W - the names go into the combo through CB_ADDSTRING/CB_SELECTSTRING, which
    // resolve to the wide messages under UNICODE.
    wchar_t langName[128];
    wchar_t selLang[128];
    selLang[0] = 0;

    int i;
    for (i = 0; i < SfxLanguages->Count; i++)
    {
        lang = (*SfxLanguages)[i];
        if (GetLocaleInfoW(MAKELCID(MAKELANGID(lang->LangID, SUBLANG_NEUTRAL), SORT_DEFAULT), LOCALE_SLANGUAGE, langName, 128))
        {
            wchar_t* c = wcschr(langName, L' ');
            if (c)
                *c = 0;
            index = (int)SendDlgItemMessageW(dlg, IDC_LANGUAGE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(langName));
            if (index != CB_ERR && index != CB_ERRSPACE)
            {
                SendDlgItemMessageW(dlg, IDC_LANGUAGE, CB_SETITEMDATA, index, (LPARAM)lang);

                const std::wstring fileName = ZipTextToWide(lang->FileName.c_str());
                if (selectedSfxFile != NULL &&
                    CompareStringOrdinal(fileName.c_str(), -1, selectedSfxFile, -1, TRUE) == CSTR_EQUAL)
                {
                    lstrcpyW(selLang, langName);
                }
            }
        }
    }

    if (!*selLang ||
        SendDlgItemMessageW(dlg, IDC_LANGUAGE, CB_SELECTSTRING, -1, reinterpret_cast<LPARAM>(selLang)) == CB_ERR)
    {
        SendDlgItemMessageW(dlg, IDC_LANGUAGE, CB_SETCURSEL, 0, 0);
    }

    return TRUE;
}

BOOL LoadLangChache(HWND parent)
{
    CALL_STACK_MESSAGE1("LoadLangChache()");
    const auto showDirectoryError = [parent](DWORD error) {
        std::wstring message = LangStr(IDS_UNABLEREADSFXDIR).c_str();
        message += SPLGetErrorTextOwned(SalamanderGeneral, error);
        SalamanderGeneral->SalMessageBox(parent, message.c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
    };

    std::wstring modulePath;
    if (!SPLGetModuleFileNameOwned(DLLInstance, modulePath))
    {
        showDirectoryError(GetLastError());
        return FALSE;
    }
    std::wstring directory = modulePath;
    SPLCutDirectoryOwned(SalamanderGeneral, directory);
    std::wstring pattern = directory;
    SPLSalPathAppendOwned(pattern, L"sfx\\*.sfx");
    WIN32_FIND_DATAW fd;
    HANDLE find = FindFirstFileW(pattern.c_str(), &fd);
    if (find == INVALID_HANDLE_VALUE)
    {
        int le = GetLastError();
        if (le == ERROR_FILE_NOT_FOUND || le == ERROR_NO_MORE_FILES)
        {
            SalamanderGeneral->SalMessageBox(parent, LoadStrW(IDS_NOSFXINSTALLED).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        }
        else
        {
            showDirectoryError(le);
        }
        return FALSE;
    }

    SfxLanguages = new TIndirectArray2<CSfxLang>(8);
    if (!SfxLanguages)
    {
        SalamanderGeneral->SalMessageBox(parent, LoadStrW(IDS_LOWMEM).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }

    SPLSalPathAppendOwned(directory, L"sfx");

    CSfxLang* lang;
    BOOL ret;
    int le;
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            std::wstring candidate = directory;
            SPLSalPathAppendOwned(candidate, fd.cFileName);
            int r = LoadSfxFileData(candidate.c_str(), &lang);
            if (r || !SfxLanguages->Add(lang))
            {
                if (!r)
                {
                    delete lang;
                    r = IDS_LOWMEM;
                }
                if (r == IDS_LOWMEM)
                {
                    SfxLanguages->Destroy();
                    SalamanderGeneral->SalMessageBox(parent, LoadStrW(IDS_LOWMEM).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
                    break;
                }
                else
                {
                    const std::wstring errorText = SPLFormatStringOwned(LangStr(r).c_str(), fd.cFileName);
                    if (SalamanderGeneral->SalMessageBox(parent, errorText.c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OKCANCEL | MB_ICONEXCLAMATION) != IDOK)
                    {
                        SfxLanguages->Destroy();
                        break;
                    }
                }
            }
        }

        ret = FindNextFileW(find, &fd);
        le = GetLastError();
        if (!ret && le != ERROR_NO_MORE_FILES)
        {
            showDirectoryError(le);
            break;
        }
    } while (ret);

    FindClose(find);
    if (SfxLanguages->Count == 0)
    {
        delete SfxLanguages;
        SfxLanguages = NULL;
        SalamanderGeneral->SalMessageBox(parent, LoadStrW(IDS_UNABLEREADALLSFX).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    return TRUE;
}

int FormatNumber(__UINT64 number, wchar_t* buffer, const wchar_t* text)
{
    CALL_STACK_MESSAGE3("FormatNumber(0x%I64X, , %ls)", number, text);
    __UINT64 i;
    wchar_t buf1[32];
    wchar_t* dest;
    wchar_t* dest2;
    int digits = 0;

    dest = buf1;
    i = number;
    if (!i)
        *dest++ = '0';
    while (i)
    {
        if (!((digits) % 3) && digits)
            *dest++ = L' ';
        *dest++ = (wchar_t)(i % 10 + 0x30);
        digits++;
        i /= 10;
    }
    dest2 = buffer;
    dest--;
    while (dest >= buf1)
        *dest2++ = *dest--;
    *dest2++ = L' ';
    lstrcpyW(dest2, text);
    return lstrlenW(buffer);
}
