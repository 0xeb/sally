// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "common/SalLanguageUi.h"
#include <crtdbg.h>
#include <ostream>
#include <commctrl.h>
#include <stdio.h>

#include "spl_com.h"
#include "spl_base.h"
#include "spl_gen.h"
#include "spl_arc.h"
#include "spl_menu.h"
#include "dbg.h"

#include "array2.h"

#include "selfextr/comdefs.h"
#include "config.h"
#include "typecons.h"
#include "zip.rh"
#include "zip.rh2"
#include "lang/lang.rh"
#include "chicon.h"
#include "common.h"
#include "add_del.h"
#include "dialogs.h"
#include "prevsfx.h"

#include "iosfxset.h"
#include <algorithm>


//******************************************************************************
//
// CAdvancedSEDialog
//

INT_PTR WINAPI AdvancedSEDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CAdvancedSEDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CAdvancedSEDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_ADVANCEDSE, [dlg](unsigned command) {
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

int CAdvancedSEDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::Proceed()");

    EnableWindow(Parent, FALSE);

    const auto owner = SalCreateDialogParam(HLanguage, IDD_ADVANCEDSE,
                      Parent, AdvancedSEDlgProc, (LPARAM)this);
    if (!owner) { EnableWindow(Parent, TRUE); return -1; }
    MSG msg{}; bool quit = false;
    while (IsWindow(owner))
    {
        const auto result = GetMessageW(&msg, NULL, 0, 0);
        if (result <= 0) { quit = result == 0; break; }
        if (!NamedActions.HandleKey(msg) &&
            (sally::plugin_actions::GetConnection() || !TranslateAccelerator(owner, Accel, &msg)) &&
            !IsDialogMessage(Dlg, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (IsWindow(owner)) DestroyWindow(owner);
    EnableWindow(Parent, TRUE);
    if (quit) PostQuitMessage(static_cast<int>(msg.wParam));
    return Result;
}

INT_PTR
CAdvancedSEDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CAdvancedSEDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_ENTERMENULOOP:
        if (!NamedActions.Busy()) CreateFavoritesMenu();
        break;
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        //controls
        /*
        case IDC_CURRENT:
          return OnCurrent(HIWORD(wParam), LOWORD(wParam), (HWND) lParam);
        case IDC_TEMP:
          return OnTemp(HIWORD(wParam), LOWORD(wParam), (HWND) lParam);
        */
        case IDC_REMOVE:
            return OnRemove(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDC_WAITFOR:
            return OnWaitFor(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDC_TEXTS:
            return OnTexts(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDC_TARGETDIR:
            return OnTargetDir(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDC_SPECDIR:
            return OnSpecDir(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDC_AUTO:
            return OnAuto(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDC_CHANGEICON:
            return OnChangeIcon(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDC_LANGUAGE:
            return OnChangeLanguage(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDCANCEL:
            EndDialog(IDCANCEL);
            return TRUE;
        case IDHELP:
            SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_ADVANCEDSE, FALSE);
            return TRUE;

        //spec dir menu
        case CM_TEMP:
        case CM_PROGFILES:
        case CM_WINDIR:
        case CM_SYSDIR:
        case CM_ENVVAR:
        case CM_REGENTRY:
            return OnSpecDirMenu(LOWORD(wParam));
        //menu
        case CM_SFX_EXPORT:
            return OnExport();
        case CM_SFX_IMPORT:
            return OnImport();
        case CM_SFX_PREVIEW:
            return OnPreview();
        case CM_SFX_RESETALL:
            return OnResetAll();
        case CM_SFX_RESETVALUES:
            return OnResetValues();
        case CM_SFX_RESETTEXTS:
            return OnResetTexts();
        case CM_SFX_ADD:
            return OnAddFavorite();
        case CM_SFX_FAVORITIES:
            return OnFavorities();
        case CM_SFX_MANAGE:
            return OnManageFavorities();
        case CM_SFX_LASTUSED:
            return OnLastUsed();

        default:
        {
            if (LOWORD(wParam) >= sally::zip_actions::FavoriteCommandFirst &&
                LOWORD(wParam) < sally::zip_actions::FavoriteCommandFirst + FavoriteMenuSnapshot.size())
                return OnFavoriteOption(LOWORD(wParam));
        }
        }
        break;

    case WM_HELP:
        SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_ADVANCEDSE, FALSE);
        return TRUE;
        /*
    case WM_CONTEXTMENU:
    {
      HMENU  menu = LoadMenu(HLanguage, MAKEINTRESOURCE(IDM_FAVMANMENU));
      if (menu)
      {
        HMENU subMenu = GetSubMenu(menu, 0);
        if (subMenu)
        {
          int ret = TrackPopupMenuEx(subMenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY | TPM_RETURNCMD,
                           LOWORD(lParam), HIWORD(lParam), NULL, NULL);
          ret = GetLastError();
        }
        DestroyMenu(menu);
      }
      break;
    }
    */

    case WM_DESTROY:
        if (DraftIcons) { DestroyIcons(DraftIcons, DraftIconsCount); DraftIcons = nullptr; DraftIconsCount = 0; }
        if (SpecDirMenu)
            DestroyMenu(SpecDirMenu);
        if (LargeIcon)
            DestroyIcon(LargeIcon);
        if (SmallIcon)
            DestroyIcon(SmallIcon);
        SubClassSmallIcon(IDC_EXEICON, false);

        break;

    case WM_USER_GETICON:
        SetWindowLongPtr(Dlg, DWLP_MSGRESULT, (LONG_PTR)SmallIcon);
        return TRUE;
    }
    return FALSE;
}

BOOL CAdvancedSEDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CAdvancedSEDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    ExtractIconExW(ZipTextToWide(TmpSfxSettings.IconFile).c_str(), TmpSfxSettings.IconIndex,
                  &LargeIcon, &SmallIcon, 1);
    SubClassSmallIcon(IDC_EXEICON, true);

    ResetValueControls();

    const std::wstring selectedSfxFile = ZipTextToWide(TmpSfxSettings.SfxFile);
    if (!LoadSfxLangs(Dlg, selectedSfxFile.c_str(), false))
    {
        EndDialog(IDCANCEL);
        return TRUE;
    }

    if (!InitMenu())
    {
        EndDialog(IDCANCEL);
        return TRUE;
    }

    LRESULT i = SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
    if (i != CB_ERR)
    {
        CurrentSfxLang = (CSfxLang*)SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETITEMDATA, i, 0);
        if ((LRESULT)CurrentSfxLang == CB_ERR)
        {
            TRACE_E("nepodarilo se ziskat aktualni jazyk z comboboxu");
            CurrentSfxLang = NULL;
        }
    }
    else
    {
        TRACE_E("nepodarilo se ziskat aktualni jazyk z comboboxu");
        CurrentSfxLang = NULL;
    }

    CenterDlgToParent();
    return TRUE;
}

void CAdvancedSEDialog::ResetValueControls()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::ResetValueControls()");
    HWND wnd = GetFocus();
    SetFocus(GetDlgItem(Dlg, IDC_TARGETDIR));
    if (wnd)
    {
        int id = GetDlgCtrlID(wnd);
        if (id == IDC_SPECDIR || id == IDC_WAITFOR || id == IDC_TEXTS || id == IDC_CHANGEICON ||
            id == IDCANCEL || id == IDHELP)
        {
            LONG style = GetWindowLong(wnd, GWL_STYLE);
            SetWindowLong(wnd, GWL_STYLE, (style & ~BS_DEFPUSHBUTTON) | BS_PUSHBUTTON);
            wnd = GetDlgItem(Dlg, IDOK);
            style = GetWindowLong(wnd, GWL_STYLE);
            if (style)
                SetWindowLong(wnd, GWL_STYLE, (style & ~BS_PUSHBUTTON) | BS_DEFPUSHBUTTON);
        }
    }
    SendDlgItemMessageW(Dlg, IDC_TARGETDIR, EM_SETLIMITTEXT, 0, 0);
    const std::wstring targetDirectory = ZipTextToWide(TmpSfxSettings.TargetDir);
    SetDlgItemTextW(Dlg, IDC_TARGETDIR, targetDirectory.c_str());
    if (SalStrCmpI(TmpSfxSettings.TargetDir, SFX_TDTEMP))
        EnableWindow(GetDlgItem(Dlg, IDC_REMOVE), FALSE);
    if (!(TmpSfxSettings.Flags & SE_NOTALLOWCHANGE))
        SendDlgItemMessage(Dlg, IDC_ALLOWUSER, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_ALLOWUSER, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
    if (TmpSfxSettings.Flags & SE_REMOVEAFTER)
    {
        EnableWindow(GetDlgItem(Dlg, IDC_WAITFOR), TRUE);
        SendDlgItemMessage(Dlg, IDC_REMOVE, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    }
    else
    {
        EnableWindow(GetDlgItem(Dlg, IDC_WAITFOR), FALSE);
        SendDlgItemMessage(Dlg, IDC_REMOVE, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
    }
    if (TmpSfxSettings.Flags & SE_AUTO)
    {
        SendDlgItemMessage(Dlg, IDC_AUTO, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
        EnableWindow(GetDlgItem(Dlg, IDC_HIDEMAINDLG), TRUE);
    }
    else
    {
        SendDlgItemMessage(Dlg, IDC_AUTO, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
        EnableWindow(GetDlgItem(Dlg, IDC_HIDEMAINDLG), FALSE);
    }
    if (TmpSfxSettings.Flags & SE_HIDEMAINDLG)
        SendDlgItemMessage(Dlg, IDC_HIDEMAINDLG, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_HIDEMAINDLG, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
    if (TmpSfxSettings.Flags & SE_SHOWSUMARY)
        SendDlgItemMessage(Dlg, IDC_SUMDLG, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_SUMDLG, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
    if (TmpSfxSettings.Flags & SE_OVEWRITEALL)
        SendDlgItemMessage(Dlg, IDC_OVEWRITE, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_OVEWRITE, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
    if (TmpSfxSettings.Flags & SE_AUTODIR)
        SendDlgItemMessage(Dlg, IDC_AUTODIR, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_AUTODIR, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
    if (TmpSfxSettings.Flags & SE_REQUIRESADMIN)
        SendDlgItemMessage(Dlg, IDC_REQSADMIN, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_REQSADMIN, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
    SendDlgItemMessageW(Dlg, IDC_EXECUTE, EM_SETLIMITTEXT, 0, 0);
    const std::wstring command = ZipTextToWide(TmpSfxSettings.Command);
    SetDlgItemTextW(Dlg, IDC_EXECUTE, command.c_str());
}

void CAdvancedSEDialog::EndDialog(int result)
{
    CALL_STACK_MESSAGE2("CAdvancedSEDialog::EndDialog(%d)", result);
    EnableWindow(Parent, TRUE);
    DestroyWindow(Dlg);
    Result = result;
}

/*
BOOL CAdvancedSEDialog::OnCurrent(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
  if (SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED)
  {
    //PackOptions->Flags = (PackOptions->Flags & ~SE_DIRFLAGSMASK) | SE_CURRENTDIR;
    SendDlgItemMessage(Dlg, IDC_REMOVE, BM_SETCHECK, (WPARAM) BST_UNCHECKED, 0);
    EnableWindow(GetDlgItem(Dlg, IDC_REMOVE), FALSE);
  }
  return TRUE;
}

BOOL CAdvancedSEDialog::OnTemp(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
  if (SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED)
  {
    //PackOptions->Flags = (PackOptions->Flags & ~SE_DIRFLAGSMASK) | SE_TEMPDIR;
    EnableWindow(GetDlgItem(Dlg, IDC_REMOVE), TRUE);
  }
  return TRUE;
}
*/

BOOL CAdvancedSEDialog::OnTargetDir(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CAdvancedSEDialog::OnTargetDir(0x%X, 0x%X, )",
                        wNotifyCode, wID);
    if (wNotifyCode == EN_UPDATE)
    {
        std::wstring targetDirectory = SPLGetDlgItemTextOwned(Dlg, IDC_TARGETDIR);
        while (!targetDirectory.empty() && targetDirectory.back() == L' ')
            targetDirectory.pop_back();
        const std::wstring tempDirectory = ZipTextToWide(SFX_TDTEMP);
        if (SalCompareStringOrdinal(targetDirectory.c_str(), -1, tempDirectory.c_str(), -1, TRUE) == CSTR_EQUAL)
        {
            EnableWindow(GetDlgItem(Dlg, IDC_REMOVE), TRUE);
        }
        else
        {
            SendDlgItemMessage(Dlg, IDC_REMOVE, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
            EnableWindow(GetDlgItem(Dlg, IDC_REMOVE), FALSE);
            EnableWindow(GetDlgItem(Dlg, IDC_WAITFOR), FALSE);
        }
        return TRUE;
    }
    return FALSE;
}

BOOL CAdvancedSEDialog::OnSpecDir(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnSpecDir()");

    if (!SpecDirMenu)
        SpecDirMenu = SalLoadMenu(HLanguage, IDM_SPECDIR);
    if (!SpecDirMenu)
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_ERRLOADMENU).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    if (!SpecDirMenuPopup)
        SpecDirMenuPopup = GetSubMenu(SpecDirMenu, 0);
    if (SpecDirMenuPopup)
    {
        RECT r;
        GetWindowRect(hwndCtl, &r);
        const auto command = NamedActions.TrackMenu(SpecDirMenuPopup, TPM_LEFTALIGN | TPM_TOPALIGN, r.right, r.top);
        if (command) OnSpecDirMenu(static_cast<WORD>(command));
    }
    return TRUE;
}

BOOL CAdvancedSEDialog::OnSpecDirMenu(WORD itemID)
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnSpecDirMenu()");

    const char* string;
    switch (itemID)
    {
    case CM_TEMP:
        string = SFX_TDTEMP;
        break;
    case CM_PROGFILES:
        string = SFX_TDPROGFILES;
        break;
    case CM_WINDIR:
        string = SFX_TDWINDIR;
        break;
    case CM_SYSDIR:
        string = SFX_TDSYSDIR;
        break;
    case CM_ENVVAR:
        string = SFX_TDENVVAR;
        break;
    case CM_REGENTRY:
        string = SFX_TDREGVAL;
        break;
    }
    // The tokens stay protocol ASCII - they are matched with StrNICmp against the
    // narrow SFX target path - but the edit control is wide (SetDlgItemTextW /
    // SPLGetDlgItemTextOwned), and EM_REPLACESEL resolves to the W message, which
    // would read these bytes as UTF-16.
    const std::wstring insertText = ZipTextToWide(string);
    SendDlgItemMessageW(Dlg, IDC_TARGETDIR, EM_REPLACESEL, TRUE,
                        reinterpret_cast<LPARAM>(insertText.c_str()));
    if (itemID == CM_ENVVAR || itemID == CM_REGENTRY)
    {
        DWORD start, end;
        SendDlgItemMessage(Dlg, IDC_TARGETDIR, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
        SendDlgItemMessage(Dlg, IDC_TARGETDIR, EM_SETSEL, (WPARAM)end - 1, (LPARAM)end - 1);
    }
    SetFocus(GetDlgItem(Dlg, IDC_TARGETDIR));
    HWND button = GetDlgItem(Dlg, IDC_SPECDIR);
    LONG style = GetWindowLong(button, GWL_STYLE);
    if (style)
        SetWindowLong(button, GWL_STYLE, (style & ~BS_DEFPUSHBUTTON) | BS_PUSHBUTTON);
    button = GetDlgItem(Dlg, IDOK);
    style = GetWindowLong(button, GWL_STYLE);
    if (style)
        SetWindowLong(button, GWL_STYLE, (style & ~BS_PUSHBUTTON) | BS_DEFPUSHBUTTON);
    return TRUE;
}

BOOL CAdvancedSEDialog::OnRemove(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CAdvancedSEDialog::OnRemove(0x%X, 0x%X, )", wNotifyCode,
                        wID);
    if (SendMessage(hwndCtl, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        //PackOptions->Flags = (PackOptions->Flags & ~SE_DIRFLAGSMASK) | SE_TEMPDIR;
        EnableWindow(GetDlgItem(Dlg, IDC_WAITFOR), TRUE);
    }
    else
    {
        EnableWindow(GetDlgItem(Dlg, IDC_WAITFOR), FALSE);
    }
    return TRUE;
}

BOOL CAdvancedSEDialog::OnWaitFor(WORD, WORD, HWND)
{
    char staged[sizeof(TmpSfxSettings.WaitFor)]; // frozen SFX byte-field adapter
    memcpy(staged, TmpSfxSettings.WaitFor, sizeof(staged));
    const auto result = WaitForDialog(Dlg, staged, sizeof(staged));
    if (!NamedActions.Continuation()) return TRUE;
    if (result == IDOK) memcpy(TmpSfxSettings.WaitFor, staged, sizeof(staged));
    return TRUE;
}
BOOL CAdvancedSEDialog::OnTexts(WORD, WORD, HWND)
{
    const auto index = SendDlgItemMessageW(Dlg, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
    if (index == CB_ERR) return TRUE;
    const auto language = reinterpret_cast<CSfxLang*>(SendDlgItemMessageW(Dlg, IDC_LANGUAGE, CB_GETITEMDATA, index, 0));
    if (!language || reinterpret_cast<LRESULT>(language) == CB_ERR) return TRUE;
    auto staged = TmpSfxSettings;
    CSfxTextsDialog dialog(Dlg, &staged, language);
    const auto result = dialog.Proceed();
    if (!NamedActions.Continuation()) return TRUE;
    if (result == IDOK) TmpSfxSettings = std::move(staged);
    return TRUE;
}

BOOL CAdvancedSEDialog::OnAuto(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CAdvancedSEDialog::OnAuto(0x%X, 0x%X, )", wNotifyCode,
                        wID);
    if (SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        //PackOptions->Flags = (PackOptions->Flags & ~SE_DIRFLAGSMASK) | SE_TEMPDIR;
        EnableWindow(GetDlgItem(Dlg, IDC_HIDEMAINDLG), TRUE);
    }
    else
    {
        SendDlgItemMessage(Dlg, IDC_HIDEMAINDLG, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);
        EnableWindow(GetDlgItem(Dlg, IDC_HIDEMAINDLG), FALSE);
    }

    return TRUE;
}

typedef BOOL(WINAPI* FPickIconDlg)(HWND hwndOwner, LPWSTR lpstrFile,
                                   DWORD nMaxFile, LPDWORD lpdwIconIndex);

static constexpr size_t PICK_ICON_INITIAL_CHARS = 260; // undocumented shell adapter contract

// PickIconDlg is an undocumented shell ordinal with a caller-buffer ABI and no
// required-size result. Keep its mandatory MAX_PATH-compatible scratch storage
// confined to this adapter; ordinary icon-path ownership remains dynamic.
static BOOL PickIconPathOwned(FPickIconDlg picker, HWND owner, std::wstring& path,
                              DWORD& index)
{
    const size_t capacity = (std::max)(path.size() + 1, PICK_ICON_INITIAL_CHARS);
    std::vector<wchar_t> buffer(capacity, L'\0');
    memcpy(buffer.data(), path.c_str(), (path.size() + 1) * sizeof(wchar_t));
    if (!picker(owner, buffer.data(), static_cast<DWORD>(buffer.size()), &index))
        return FALSE;
    path.assign(buffer.data());
    return TRUE;
}

BOOL CAdvancedSEDialog::OnChangeIcon(WORD, WORD, HWND)
{
    HINSTANCE shell = gModuleLoader->Load(L"shell32.dll");
    if (!shell) return TRUE;
    struct Library { HINSTANCE Value; ~Library() { gModuleLoader->Free(Value); } } library{shell};
    const auto picker = reinterpret_cast<FPickIconDlg>(gModuleLoader->GetSymbol(shell, reinterpret_cast<LPCSTR>(62)));
    if (!picker) return TRUE;
    auto candidate = TmpSfxSettings;
    std::wstring file = ZipTextToWide(candidate.IconFile);
    DWORD index = candidate.IconIndex;
    const bool selected = PickIconPathOwned(picker, Dlg, file, index);
    if (!selected) { NamedActions.Continuation(); return TRUE; }
    std::wstring expanded;
    if (SPLExpandEnvironmentStringsOwned(file.c_str(), expanded)) file = std::move(expanded);
    if (!CopyWideToZipText(file.c_str(), candidate.IconFile, _countof(candidate.IconFile)))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_TOOLONGNAME).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    candidate.IconIndex = index;
    LoadFavSettings(&candidate);
    return TRUE;
}

BOOL CAdvancedSEDialog::OnChangeLanguage(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CAdvancedSEDialog::OnChangeLanguage(0x%X, 0x%X, )",
                        wNotifyCode, wID);

    if (wNotifyCode == CBN_SELENDOK)
    {
        LRESULT i = SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
        if (i != CB_ERR)
        {
            CSfxLang* lang = (CSfxLang*)SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETITEMDATA, i, 0);
            if ((LRESULT)lang != CB_ERR)
            {
                if (CurrentSfxLang && CurrentSfxLang != lang)
                {
                    if (SalStrCmpI(CurrentSfxLang->DlgTitle, TmpSfxSettings.Title) == 0 &&
                        SalStrCmpI(CurrentSfxLang->DlgText, TmpSfxSettings.Text) == 0 &&
                        SalStrCmpI(CurrentSfxLang->ButtonText, TmpSfxSettings.ExtractBtnText) == 0 &&
                        SalStrCmpI(CurrentSfxLang->Vendor, TmpSfxSettings.Vendor) == 0 &&
                        SalStrCmpI(CurrentSfxLang->WWW, TmpSfxSettings.WWW) == 0 &&
                        (TmpSfxSettings.MBoxText.empty()) &&
                        *TmpSfxSettings.MBoxTitle == 0)
                    {
                        goto REPLACE;
                    }
                    else
                    {
                        switch (*ChangeLangReaction)
                        {
                        case CLR_ASK:
                            if (ChangeTextsDialog(Dlg, ChangeLangReaction) != IDOK)
                                break;
                        case CLR_REPLACE:
                        {
                        REPLACE:
                            strcpy(TmpSfxSettings.Title, lang->DlgTitle);
                            strcpy(TmpSfxSettings.Text, lang->DlgText);
                            strcpy(TmpSfxSettings.ExtractBtnText, lang->ButtonText);
                            strcpy(TmpSfxSettings.Vendor, lang->Vendor);
                            strcpy(TmpSfxSettings.WWW, lang->WWW);
                            break;
                        }
                        }
                    }
                }
                CurrentSfxLang = lang;
            }
        }
    }

    return TRUE;
}

BOOL CAdvancedSEDialog::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CAdvancedSEDialog::OnOK(0x%X, 0x%X, )", wNotifyCode, wID);
    if (GetSettings(&TmpSfxSettings))
    {
        LRESULT i = SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
        if (i != CB_ERR)
        {
            CSfxLang* lang = (CSfxLang*)SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETITEMDATA, i, 0);
            if ((LRESULT)lang != CB_ERR)
            {
                // Stays narrow: this composes PackOptions->About, which
                // iosfxset.cpp serializes into the SFX script as bytes.
                char buffer[2048];
                buffer[0] = 0;
                if (strcmp(TmpSfxSettings.Vendor, lang->Vendor) != 0 || strcmp(TmpSfxSettings.WWW, lang->WWW) != 0)
                    sprintf(buffer, "%s\r\n%s\r\n\r\n", lang->Vendor, lang->WWW);
                strcat_s(buffer, lang->AboutLicenced);
                SalStrCopyN(PackOptions->About, buffer, SE_MAX_ABOUT);
            }
        }

        PackOptions->SfxSettings = TmpSfxSettings;
        if (DraftIcons)
        {
            if (PackOptions->Icons) DestroyIcons(PackOptions->Icons, PackOptions->IconsCount);
            PackOptions->Icons = DraftIcons; PackOptions->IconsCount = DraftIconsCount;
            DraftIcons = nullptr; DraftIconsCount = 0;
        }
        EndDialog(IDOK);
    }

    return TRUE;
}

BOOL CAdvancedSEDialog::GetSettings(CSfxSettings* sfxSettings)
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::GetSettings()");
    CSfxSettings settings = TmpSfxSettings; // so that the name gets copied
    //settings = *sfxSettings;// to avoid overwriting IconFile and IconIndex
    settings.Flags = 0;
    std::wstring targetDirectory = SPLGetDlgItemTextOwned(Dlg, IDC_TARGETDIR);
    while (!targetDirectory.empty() && targetDirectory.back() == L' ')
        targetDirectory.pop_back();
    if (!CopyWideToZipText(targetDirectory.c_str(), settings.TargetDir,
                           _countof(settings.TargetDir)))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_TOOLONGNAME).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        SetFocus(GetDlgItem(Dlg, IDC_TARGETDIR));
        return FALSE;
    }
    // verify the syntax
    DWORD ret = ParseTargetDir(settings.TargetDir, NULL, NULL, NULL, NULL, NULL);
    if (ret)
    {
        switch (LOWORD(ret))
        {
        case 1:
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_BADTEMP).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            break;

        case 2:
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_MISBAR).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            break;

        case 3:
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_BADVAR).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            break;

        case 4:
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_BADKEY).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            break;
        }
        const size_t byteOffset = HIWORD(ret);
        const std::wstring validPrefix = ZipTextToWide(
            std::string(settings.TargetDir, min(byteOffset, strlen(settings.TargetDir))).c_str());
        SendDlgItemMessageW(Dlg, IDC_TARGETDIR, EM_SETSEL, validPrefix.size(), validPrefix.size());
        SetFocus(GetDlgItem(Dlg, IDC_TARGETDIR));
        return FALSE;
    }
    if (SendDlgItemMessage(Dlg, IDC_ALLOWUSER, BM_GETCHECK, 0, 0) != BST_CHECKED)
    {
        settings.Flags |= SE_NOTALLOWCHANGE;
    }
    const std::wstring command = SPLGetDlgItemTextOwned(Dlg, IDC_EXECUTE);
    if (!CopyWideToZipText(command.c_str(), settings.Command, _countof(settings.Command)))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_TOOLONGNAME).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        SetFocus(GetDlgItem(Dlg, IDC_EXECUTE));
        return FALSE;
    }
    if (SendDlgItemMessage(Dlg, IDC_REMOVE, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        settings.Flags |= SE_REMOVEAFTER;
    }
    LRESULT i = SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
    if (i != CB_ERR)
    {
        CSfxLang* lang = (CSfxLang*)SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETITEMDATA, i, 0);
        if ((LRESULT)lang != CB_ERR)
        {
            SalStrCopy(settings.SfxFile, lang->FileName.c_str());
        }
    }
    if (SendDlgItemMessage(Dlg, IDC_HIDEMAINDLG, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        settings.Flags |= SE_HIDEMAINDLG;
    }
    if (SendDlgItemMessage(Dlg, IDC_AUTO, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        settings.Flags |= SE_AUTO;
    }
    if (SendDlgItemMessage(Dlg, IDC_SUMDLG, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        settings.Flags |= SE_SHOWSUMARY;
    }
    if (SendDlgItemMessage(Dlg, IDC_OVEWRITE, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        settings.Flags |= SE_OVEWRITEALL;
    }
    if (SendDlgItemMessage(Dlg, IDC_AUTODIR, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        settings.Flags |= SE_AUTODIR;
    }
    if (SendDlgItemMessage(Dlg, IDC_REQSADMIN, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        settings.Flags |= SE_REQUIRESADMIN;
    }
    *sfxSettings = settings;
    return TRUE;
}

// compares two strings and ignores single '&'
int CompareMenuItems(char* name1, char* name2)
{
    CALL_STACK_MESSAGE1("CompareMenuItems(, )");
    char buf1[MAX_FAVNAME];
    char buf2[MAX_FAVNAME];

    // remove single '&'
    char* sour = name1;
    char* dest = buf1;

    while (*(*sour == '&' ? sour++ : sour))
    {
        *dest++ = *sour++;
    }
    *dest = 0;

    sour = name2;
    dest = buf2;
    while (*(*sour == '&' ? sour++ : sour))
    {
        *dest++ = *sour++;
    }
    *dest = 0;

    return SalamanderGeneral->StrICmp(ZipTextToWide(buf1).c_str(), ZipTextToWide(buf2).c_str());

    /* this was case sensitive, otherwise OK
  int ret = 0 ;

  while (!(ret = *(unsigned char *)(*name1 == '&' ? name1++ : name1) -
                 *(unsigned char *)(*name2 == '&' ? name2++ : name2)) && *name2)
      ++name1, ++name2;

  if (ret < 0)
    ret = -1;
  else
  {
    if (ret > 0)
      ret = 1;
  }

  return ret;
*/
}


BOOL CAdvancedSEDialog::InitMenu()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::InitMenu()");
    Accel = SalLoadAccelerators(DLLInstance, IDA_SFXACCELS);
    if (!Accel)
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_ERRLOADACCELS).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    Menu = SalLoadMenu(HLanguage, IDM_SFXMENU);
    if (!Menu)
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_ERRLOADMENU).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }

    CreateFavoritesMenu();

    MENUITEMINFOW mi;
    if (!sally::zip_actions::LastUsed().Read()->Value)
    {
        memset(&mi, 0, sizeof(mi));
        mi.cbSize = sizeof(mi);
        mi.fMask = MIIM_STATE;
        mi.fState = MFS_DISABLED;
        SetMenuItemInfoW(Menu, CM_SFX_LASTUSED, FALSE, &mi);
    }

    // ensure the window keeps the correct size even after adding the menu
    RECT wr, cr1, cr2;
    GetClientRect(Dlg, &cr1);

    SetMenu(Dlg, Menu);

    GetClientRect(Dlg, &cr2);
    GetWindowRect(Dlg, &wr);
    LONG w = wr.right - wr.left;
    LONG h = wr.bottom - wr.top + cr1.bottom - cr2.bottom;
    SetWindowPos(Dlg, 0, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER);

    return TRUE;
}

BOOL CAdvancedSEDialog::CreateFavoritesMenu()
{
    const auto snapshot = sally::zip_actions::SortedFavorites();
    FavoriteMenuSnapshot = snapshot.Values;
    NamedActions.SetFavorites(snapshot);
    MENUITEMINFOW info{}; info.cbSize = sizeof(info); info.fMask = MIIM_SUBMENU;
    if (FavoritiesMenu)
    {
        SetMenuItemInfoW(Menu, CM_SFX_FAVORITIES, FALSE, &info);
        DestroyMenu(FavoritiesMenu);
    }
    FavoritiesMenu = CreatePopupMenu();
    if (!FavoritiesMenu) return FALSE;
    for (std::size_t i = 0; i < FavoriteMenuSnapshot.size(); ++i)
    {
        auto label = ZipTextToWide(FavoriteMenuSnapshot[i].Value.Name);
        AppendMenuW(FavoritiesMenu, MF_STRING, sally::zip_actions::FavoriteCommandFirst + i, label.c_str());
    }
    if (FavoriteMenuSnapshot.empty()) AppendMenuW(FavoritiesMenu, MF_STRING | MF_GRAYED, sally::zip_actions::FavoriteCommandFirst, LangStr(IDS_EMPTY).c_str());
    else
    {
        AppendMenuW(FavoritiesMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(FavoritiesMenu, MF_STRING, CM_SFX_MANAGE, LangStr(IDS_MANAGE).c_str());
    }
    info.hSubMenu = FavoritiesMenu;
    SetMenuItemInfoW(Menu, CM_SFX_FAVORITIES, FALSE, &info);
    return TRUE;
}

#define SFX_SET_SIGNATURE 0x53584653
#define SFX_SET_CURRENTVERSION 1

struct CSettingsHeader
{
    DWORD Signature;
    DWORD Version;
    DWORD DataSize;
};

BOOL CAdvancedSEDialog::OnImport()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnImport()");
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = Dlg;
    std::wstring filter = LangStr(IDS_SETTINGSFILE).c_str();
    filter.push_back(L'\0');
    filter += L"*.set";
    filter.push_back(L'\0');
    filter += LangStr(IDS_ALLFILES).c_str();
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    filter.push_back(L'\0');
    ofn.lpstrFilter = filter.c_str();
    ofn.nFilterIndex = 1;
    if (!PackObject->Config.LastExportPath.empty())
    {
        ofn.lpstrInitialDir = PackObject->Config.LastExportPath.c_str();
    }
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    ofn.lpstrDefExt = L"set";

    std::vector<std::wstring> selectedFiles;
    const bool selected = SPLSafeGetOpenFileNamesOwned(SalamanderGeneral, &ofn, selectedFiles) && !selectedFiles.empty();
    if (!NamedActions.Continuation(true)) return TRUE;
    if (selected)
    {
        const std::wstring& selectedFile = selectedFiles[0];
        CFile* file;
        int ret = PackObject->CreateCFile(&file, selectedFile.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, PE_NOSKIP, NULL,
                                          false, false);
        if (ret)
        {
            if (ret == ERR_LOWMEM)
            {
                SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_LOWMEM).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            }
            return TRUE;
        }

        char* buffer = (char*)malloc((unsigned)file->Size + 1);
        if (!buffer)
        {
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_LOWMEM).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        }
        else
        {
            if (!PackObject->Read(file, buffer, (unsigned)file->Size, NULL, NULL))
            {
                buffer[file->Size] = 0;
                CSfxSettings settings;

                settings.Flags = SE_SHOWSUMARY;
                if (DefLanguage)
                    SalStrCopy(settings.SfxFile, DefLanguage->FileName.c_str());
                else
                {
                    TRACE_E("CAdvancedSEDialog::OnImport(), neni naloadena DefLanguage");
                    settings.SfxFile[0] = 0;
                }

                std::wstring zip2sfxDirW;
                std::string zip2sfxDir;
                if (SPLGetModuleFileNameOwned(DLLInstance, zip2sfxDirW))
                {
                    SPLCutDirectoryOwned(SalamanderGeneral, zip2sfxDirW);
                    SPLSalPathAppendOwned(zip2sfxDirW, L"zip2sfx");
                    SPLSalPathAddBackslashOwned(zip2sfxDirW);
                    TryWideToZipText(zip2sfxDirW.c_str(), zip2sfxDir);
                }

                const auto stripSfxFilePath = [&settings]()
                {
                    const char* slash = strrchr(settings.SfxFile, '\\');
                    const char* forwardSlash = strrchr(settings.SfxFile, '/');
                    if (forwardSlash != NULL && (slash == NULL || forwardSlash > slash))
                        slash = forwardSlash;
                    if (slash != NULL)
                        memmove(settings.SfxFile, slash + 1, strlen(slash + 1) + 1);
                };

                // load them the first time to obtain the SFX package name (not a mandatory parameter)
                ret = ImportSFXSettings(buffer, &settings, zip2sfxDir.c_str());
                if (ret == 0)
                {
                    stripSfxFilePath();
                    CSfxLang* lang = NULL;
                    int i;
                    for (i = 0; i < SfxLanguages->Count; i++)
                    {
                        lang = (*SfxLanguages)[i];
                        if (SalStrCmpI(lang->FileName.c_str(), settings.SfxFile) == 0)
                            break;
                        lang = NULL;
                    }
                    if (!lang)
                    {
                        const std::wstring message = SPLFormatStringOwned(
                            LangStr(IDS_NOLANGFILE).c_str(), ZipTextToWide(settings.SfxFile).c_str());
                        SalamanderGeneral->SalMessageBox(Dlg, message.c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
                    }
                    else
                    {
                        settings.Flags = SE_SHOWSUMARY;
                        SalStrCopy(settings.Text, lang->DlgText);
                        SalStrCopy(settings.Title, lang->DlgTitle);
                        SalStrCopy(settings.ExtractBtnText, lang->ButtonText);
                        SalStrCopy(settings.Vendor, lang->Vendor);
                        SalStrCopy(settings.WWW, lang->WWW);
                        std::wstring moduleFileW;
                        if (SPLGetModuleFileNameOwned(DLLInstance, moduleFileW))
                            CopyWideToZipText(moduleFileW.c_str(), settings.IconFile,
                                              _countof(settings.IconFile));
                        settings.IconIndex = -IDI_SFXICON;
                        // load them a second time to get the texts (these parameters are optional)
                        // if they are not provided, use the texts from the SFX package, either the specified
                        // or the default one
                        ImportSFXSettings(buffer, &settings, zip2sfxDir.c_str());

                        stripSfxFilePath();

                        std::wstring iconFileW = ZipTextToWide(settings.IconFile);
                        std::wstring rootPathW;
                        size_t rootLen = 0;
                        if (SPLGetRootPathOwned(SalamanderGeneral, iconFileW.c_str(), rootPathW))
                            rootLen = (std::min)(rootPathW.size(), iconFileW.size());
                        SPLSalRemovePointsFromPathOwned(SalamanderGeneral, iconFileW, rootLen);
                        CopyWideToZipText(iconFileW.c_str(), settings.IconFile,
                                          _countof(settings.IconFile));

                        if (LoadFavSettings(&settings))
                        {
                            ResetValueControls();
                            PackObject->Config.LastExportPath = selectedFile;
                            SPLCutDirectoryOwned(SalamanderGeneral,
                                                 PackObject->Config.LastExportPath);
                        }
                    }
                }
                else
                {
                    int errID;
                    switch (ret)
                    {
                    case 1:
                        errID = IDS_BADTEMP2;
                        break;
                    case 2:
                        errID = IDS_MISBAR2;
                        break;
                    case 3:
                        errID = IDS_BADVAR2;
                        break;
                    case 4:
                        errID = IDS_BADKEY2;
                        break;
                    case 5:
                        errID = IDS_MISSINGVERSION;
                        break;
                    case 6:
                        errID = IDS_BADVERSION;
                        break;
                    case 8:
                        errID = IDS_BADMSGBOXTYPE;
                        break;
                    case 7:
                    default:
                        errID = IDS_ERRFORMAT;
                        break;
                    }

                    SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(errID).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                                     MB_OK | MB_ICONEXCLAMATION);
                }
            }
            free(buffer);
        }
        PackObject->CloseCFile(file);
    }

    return TRUE;
}

BOOL CAdvancedSEDialog::OnExport()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnExport()");
    CSfxSettings settings;
    if (!GetSettings(&settings))
        return TRUE;
    std::wstring fullPathW;
    if (!SPLGetModuleFileNameOwned(DLLInstance, fullPathW))
        return TRUE;
    SPLCutDirectoryOwned(SalamanderGeneral, fullPathW);
    SPLSalPathAppendOwned(fullPathW, L"sfx");
    const std::wstring sfxFileW = ZipTextToWide(settings.SfxFile);
    SPLSalPathAppendOwned(fullPathW, sfxFileW.c_str());
    if (!CopyWideToZipText(fullPathW.c_str(), settings.SfxFile,
                           _countof(settings.SfxFile)))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_TOOLONGNAME).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    //lstrcpyA(settings.IconFile, TmpSfxSettings.IconFile);
    //settings.IconIndex = TmpSfxSettings.IconIndex;

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = Dlg;
    ofn.nFilterIndex = 1;
    ofn.Flags = OFN_EXPLORER | /*OFN_FILEMUSTEXIST | */ OFN_HIDEREADONLY | OFN_NOCHANGEDIR;

    std::wstring filterW = LangStr(IDS_SETTINGSFILE).c_str();
    filterW.push_back(L'\0');
    filterW += L"*.set";
    filterW.push_back(L'\0');
    filterW.push_back(L'\0');
    ofn.lpstrFilter = filterW.c_str();
    if (!PackObject->Config.LastExportPath.empty())
        ofn.lpstrInitialDir = PackObject->Config.LastExportPath.c_str();
    ofn.lpstrDefExt = L"set";

    std::wstring fileNameW;
    const bool selected = SPLSafeGetSaveFileNameOwned(SalamanderGeneral, &ofn, fileNameW);
    if (!NamedActions.Continuation(true)) return TRUE;
    if (selected)
    {
        // test whether it already exists
        if (SalamanderGeneral->SalGetFileAttributes(fileNameW.c_str()) == 0xFFFFFFFF ||
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_EXPORTOVEWRITE).c_str(), LoadStrW(IDS_PLUGINNAME).c_str(),
                                              MB_YESNO | MB_ICONQUESTION) == IDYES)
        {
            if (!NamedActions.Continuation()) return TRUE;
            CFile* file;
            int ret = PackObject->CreateCFile(&file, fileNameW.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, PE_NOSKIP, NULL,
                                              false, false);
            if (ret)
            {
                if (ret == ERR_LOWMEM)
                {
                    SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_LOWMEM).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                                     MB_OK | MB_ICONEXCLAMATION);
                }
                return TRUE;
            }

            if (PackObject->ExportSFXSettings(file, &settings))
            {
                PackObject->CloseCFile(file);
                PackObject->Config.LastExportPath = fileNameW;
                SPLCutDirectoryOwned(SalamanderGeneral,
                                     PackObject->Config.LastExportPath);
                // notify the change on the path
                SalamanderGeneral->PostChangeOnPathNotification(
                    PackObject->Config.LastExportPath.c_str(), FALSE);
            }
            else
            {
                PackObject->CloseCFile(file);
                gFileSystem->DeleteFile(fileNameW.c_str());
            }
        }
    }

    return TRUE;
}

BOOL CAdvancedSEDialog::OnPreview()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnPreview()");
    CSfxSettings settings;
    char about[SE_MAX_ABOUT]{};

    if (!GetSettings(&settings))
        return TRUE;

    LRESULT retL = SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
    if (retL != CB_ERR)
    {
        CSfxLang* lang = (CSfxLang*)SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETITEMDATA, retL, 0);
        if ((LRESULT)lang != CB_ERR)
        {
            // Stays narrow - see above: this is SFX script content.
            char buffer[2048];
            buffer[0] = 0;
            if (strcmp(TmpSfxSettings.Vendor, lang->Vendor) != 0 || strcmp(TmpSfxSettings.WWW, lang->WWW) != 0)
                sprintf(buffer, "%s\r\n%s\r\n\r\n", lang->Vendor, lang->WWW);
            strcat_s(buffer, lang->AboutLicenced);
            lstrcpynA(about, buffer, SE_MAX_ABOUT);
        }
    }

    DWORD e;
    std::wstring tmpNameW;
    if (!SPLSalGetTempFileNameOwned(SalamanderGeneral, NULL, L"Sal", tmpNameW,
                                    TRUE, &e))
    {
        const std::wstring message = FormatZipErrorMessage(IDS_ERRGETTEMP, e);
        SalamanderGeneral->SalMessageBox(Dlg, message.c_str(),
                                         LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    int ret = PackObject->CreateCFile(&PackObject->TempFile, tmpNameW.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                      CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, PE_NOSKIP, NULL,
                                      false, false);
    if (ret)
    {
        if (ret == ERR_LOWMEM)
        {
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_LOWMEM).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        }
        gFileSystem->DeleteFile(tmpNameW.c_str());
        return TRUE;
    }

    ret = PackObject->WriteSfxExecutable(tmpNameW.c_str(), settings.SfxFile, TRUE, 0);
    PackObject->CloseCFile(PackObject->TempFile);
    PackObject->TempFile = NULL;
    if (ret)
    {
        if (ret != IDS_NODISPLAY)
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(ret).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        gFileSystem->DeleteFile(tmpNameW.c_str());
        return TRUE;
    }

    HINSTANCE sfxHInstance = gModuleLoader->Load(tmpNameW.c_str(), LOAD_LIBRARY_AS_DATAFILE);
    if (sfxHInstance)
    {
        CALL_STACK_MESSAGE1("Preview SFX Dialog");
        CPreviewInitData data;
        const std::wstring aboutButton1 = LangStr(IDS_SFXABOUTBTN1);
        const std::wstring aboutButton2 = LangStr(IDS_SFXABOUTBTN2);
        data.Settings = &settings;
        data.About = about;
        data.AboutButton1 = aboutButton1.c_str();
        data.AboutButton2 = aboutButton2.c_str();
        data.LargeIcon = LargeIcon;
        data.SmallIcon = SmallIcon;
        data.SfxHInstance = sfxHInstance;
        const void* dialogTemplate = NULL;
        DWORD dialogTemplateSize = 0;
        if (gModuleLoader->GetResourceData(sfxHInstance, MAKEINTRESOURCE(SE_IDD_SFXDIALOG), RT_DIALOG,
                                           dialogTemplate, dialogTemplateSize))
        {
            HGLOBAL hGlobal = (HGLOBAL)dialogTemplate;
            if (hGlobal != NULL)
            {
                INT_PTR ret2 = IDCANCEL;
                if (data.Admission && NamedActions.Continuation()) ret2 = DialogBoxIndirectParam(gModuleLoader->ResourceInstance(HLanguage), (LPCDLGTEMPLATE)hGlobal, Dlg, SfxPreviewDlgProc,
                                                      (LPARAM)&data);
                if (ret2 == 0 || ret2 == -1)
                    TRACE_E("DialogBoxIndirectParam failed");
            }
            else
                TRACE_E("LoadResource failed");
        }
        else
            TRACE_E("Dialog template SE_IDD_SFXDIALOG was not found.");

        gModuleLoader->Free(sfxHInstance);
    }
    else
        TRACE_E("LoadLibraryEx failed");

    gFileSystem->DeleteFile(tmpNameW.c_str());

    return TRUE;
}

BOOL CAdvancedSEDialog::ResetSettings(bool values, bool texts)
{
    auto candidate = TmpSfxSettings;
    if (!values && !GetSettings(&candidate)) return TRUE;
    auto language = values ? DefLanguage : CurrentSfxLang;
    if (!language) return TRUE;
    if (values)
    {
        candidate.Flags = DefOptions.SfxSettings.Flags;
        *candidate.Command = 0;
        lstrcpyA(candidate.TargetDir, DefOptions.SfxSettings.TargetDir);
        candidate.MBoxStyle = DefOptions.SfxSettings.MBoxStyle;
        *candidate.MBoxTitle = 0;
        candidate.SetMBoxText("");
        *candidate.WaitFor = 0;
        lstrcpyA(candidate.SfxFile, language->FileName.c_str());
        std::wstring module;
        if (!SPLGetModuleFileNameOwned(DLLInstance, module) ||
            !CopyWideToZipText(module.c_str(), candidate.IconFile, _countof(candidate.IconFile))) return TRUE;
        candidate.IconIndex = -IDI_SFXICON;
    }
    if (texts)
    {
        candidate.MBoxStyle = MB_OK;
        candidate.SetMBoxText("");
        *candidate.MBoxTitle = 0;
        lstrcpyA(candidate.Text, language->DlgText);
        lstrcpyA(candidate.Title, language->DlgTitle);
        lstrcpyA(candidate.ExtractBtnText, language->ButtonText);
        lstrcpyA(candidate.Vendor, language->Vendor);
        lstrcpyA(candidate.WWW, language->WWW);
    }
    if (LoadFavSettings(&candidate)) ResetValueControls();
    return TRUE;
}
BOOL CAdvancedSEDialog::OnResetAll() { return ResetSettings(true, true); }
BOOL CAdvancedSEDialog::OnResetValues() { return ResetSettings(true, false); }
BOOL CAdvancedSEDialog::OnResetTexts() { return ResetSettings(false, true); }

BOOL CAdvancedSEDialog::OnAddFavorite()
{
    const auto before = sally::zip_actions::Favorites().Read();
    auto values = before->Values;
    sally::zip_actions::Favorite candidate;
    if (!GetSettings(&candidate.Value.Settings)) return TRUE;
    CRenFavDialog dialog(Dlg, candidate.Value.Name, false);
    const auto result = dialog.Proceed();
    if (!NamedActions.Continuation()) return TRUE;
    if (result != IDOK) return TRUE;
    candidate.Identity = sally::zip_actions::FavoriteSettings::NewIdentity();
    if (candidate.Identity.empty()) return TRUE;
    values.push_back(std::move(candidate));
    if (sally::zip_actions::Favorites().Commit(before->Generation, std::move(values))) CreateFavoritesMenu();
    return TRUE;
}

BOOL CAdvancedSEDialog::OnRenameFavorite()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnRenameFavorite()");
    SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_UNDERCOSTRUCT).c_str(), LoadStrW(IDS_PLUGINNAME).c_str(), MB_OK | MB_ICONINFORMATION);
    return TRUE;
}

BOOL CAdvancedSEDialog::OnDeleteteFavorite()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnDeleteteFavorite()");
    SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_UNDERCOSTRUCT).c_str(), LoadStrW(IDS_PLUGINNAME).c_str(), MB_OK | MB_ICONINFORMATION);
    return TRUE;
}

BOOL CAdvancedSEDialog::OnRemoveAllFavorities()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnRemoveAllFavorities()");
    SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_UNDERCOSTRUCT).c_str(), LoadStrW(IDS_PLUGINNAME).c_str(), MB_OK | MB_ICONINFORMATION);
    return TRUE;
}

BOOL CAdvancedSEDialog::OnManageFavorities()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnManageFavorities()");
    ManageFavoritiesDialog(Dlg);
    CreateFavoritesMenu();
    return TRUE;
}

BOOL CAdvancedSEDialog::OnFavorities()
{
    CALL_STACK_MESSAGE1("CAdvancedSEDialog::OnFavorities()");
    if (!FavoritiesMenu)
        return TRUE;

    POINT p;

    p.x = 10;
    p.y = 10;

    ClientToScreen(Dlg, &p);
    const auto command = NamedActions.TrackMenu(FavoritiesMenu, TPM_LEFTALIGN | TPM_TOPALIGN, p.x, p.y);
    if (command == CM_SFX_MANAGE) OnManageFavorities();
    else if (command) OnFavoriteOption(static_cast<WORD>(command));

    return TRUE;
}

BOOL CAdvancedSEDialog::OnFavoriteOption(WORD itemID)
{
    const auto index = static_cast<unsigned>(itemID - sally::zip_actions::FavoriteCommandFirst);
    if (index >= FavoriteMenuSnapshot.size()) return TRUE;
    const auto selected = FavoriteMenuSnapshot[index];
    const auto current = sally::zip_actions::Favorites().Read();
    const auto found = std::find_if(current->Values.begin(), current->Values.end(), [&](const auto& row) { return row.Identity == selected.Identity; });
    if (found == current->Values.end()) return TRUE;
    // The menu owns the selected settings; no native item borrows a global object.
    auto settings = selected.Value.Settings;
    if (LoadFavSettings(&settings)) ResetValueControls();
    return TRUE;
}

BOOL CAdvancedSEDialog::OnLastUsed()
{
    const auto source = sally::zip_actions::LastUsed().Read();
    if (source->Value)
    {
        auto settings = *source->Value;
        if (LoadFavSettings(&settings)) ResetValueControls();
    }
    return TRUE;
}

BOOL CAdvancedSEDialog::LoadFavSettings(CSfxSettings* settings)
{
    const auto candidate = *settings;
    CSfxLang* language = nullptr;
    if (SfxLanguages) for (int i = 0; i < SfxLanguages->Count; ++i)
        if (!SalStrCmpI((*SfxLanguages)[i]->FileName.c_str(), candidate.SfxFile)) { language = (*SfxLanguages)[i]; break; }
    if (!language)
    {
        const auto message = SPLFormatStringOwned(LangStr(IDS_NOLANGFILE).c_str(), ZipTextToWide(candidate.SfxFile).c_str());
        SalamanderGeneral->SalMessageBox(Dlg, message.c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    CIcon* icons = nullptr;
    int count = 0;
    HICON largeIcon = nullptr, smallIcon = nullptr;
    const auto file = ZipTextToWide(candidate.IconFile);
    const auto loaded = LoadIcons(file.c_str(), candidate.IconIndex, &icons, &count);
    if (loaded || !ExtractIconExW(file.c_str(), candidate.IconIndex, &largeIcon, &smallIcon, 1))
    {
        if (icons) DestroyIcons(icons, count);
        if (largeIcon) DestroyIcon(largeIcon);
        if (smallIcon) DestroyIcon(smallIcon);
        const unsigned errors[] = {IDS_ERRLOADICON, IDS_ERROPENICO, IDS_ERRLOADLIB, IDS_ERRLOADLIB2, IDS_ERRLOADICON};
        const auto message = FormatZipErrorMessage(errors[loaded <= 4 ? loaded : 0], GetLastError());
        SalamanderGeneral->SalMessageBox(Dlg, message.c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    if (!NamedActions.Continuation())
    {
        DestroyIcons(icons, count); DestroyIcon(largeIcon); DestroyIcon(smallIcon);
        return FALSE;
    }
    TmpSfxSettings = candidate;
    CurrentSfxLang = language;
    const auto combo = GetDlgItem(Dlg, IDC_LANGUAGE);
    for (LRESULT i = 0, n = SendMessageW(combo, CB_GETCOUNT, 0, 0); i < n; ++i)
        if (reinterpret_cast<CSfxLang*>(SendMessageW(combo, CB_GETITEMDATA, i, 0)) == language)
        { SendMessageW(combo, CB_SETCURSEL, i, 0); break; }
    if (SmallIcon) DestroyIcon(SmallIcon);
    if (LargeIcon) DestroyIcon(LargeIcon);
    if (DraftIcons) DestroyIcons(DraftIcons, DraftIconsCount);
    SmallIcon = smallIcon; LargeIcon = largeIcon; DraftIcons = icons; DraftIconsCount = count;
    InvalidateRect(GetDlgItem(Dlg, IDC_EXEICON), nullptr, TRUE);
    return TRUE;
}

//******************************************************************************
//
// CSfxTextsDialog
//

INT_PTR WINAPI SfxTextsDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CSfxTextsDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CSfxTextsDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_SFXTEXTS, [dlg](unsigned command) {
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

INT_PTR CSfxTextsDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CSfxTextsDialog::Proceed()");
    return SalDialogBoxParam(HLanguage, IDD_SFXTEXTS, Parent, SfxTextsDlgProc, (LPARAM)this);
}

INT_PTR CSfxTextsDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CSfxTextsDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        //controls
        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;

        case IDC_RESET:
            return OnReset();

        case IDHELP:
            SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_SFXTEXTS, FALSE);
            return TRUE;
        }
        break;

    case WM_HELP:
        SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_SFXTEXTS, FALSE);
        return TRUE;

        //case WM_DESTROY: break;
    }
    return FALSE;
}

BOOL CSfxTextsDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE1("CSfxTextsDialog::OnInit");

    //!note: below we rely strictly on the order
    int i = 0;
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_MBOK).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_SETITEMDATA, i++, (LPARAM)MB_OK);
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_MBOKCANCEL).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_SETITEMDATA, i++, MB_OKCANCEL);
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_MBYESNO).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_SETITEMDATA, i++, MB_YESNO);
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_MBAGREEDISAGREE).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_SETITEMDATA, i++, SE_MBAGREEDISAGREE);
    i = 0;
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_MBNOICON).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_SETITEMDATA, i++, (LPARAM)0);
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_MBEXCLAMATION).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_SETITEMDATA, i++, MB_ICONEXCLAMATION);
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_MBINFORMATION).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_SETITEMDATA, i++, MB_ICONINFORMATION);
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_MBQUESTION).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_SETITEMDATA, i++, MB_ICONQUESTION);
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_LONGMESSAGE).c_str());
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_SETITEMDATA, i++, SE_LONGMESSAGE);

    ResetControls(SfxSettings->MBoxStyle, SfxSettings->MBoxTitle, SfxSettings->MBoxText.c_str(),
                  SfxSettings->Title, SfxSettings->Text, SfxSettings->ExtractBtnText,
                  SfxSettings->Vendor, SfxSettings->WWW);

    CenterDlgToParent();
    return TRUE;
}

void CSfxTextsDialog::ResetControls(UINT mboxStyle, const char* mboxTitle, const char* mboxText,
                                    const char* title, const char* text, const char* button,
                                    const char* vendor, const char* www)
{
    CALL_STACK_MESSAGE1("CSfxTextsDialog::ResetControls");
    int i = 0;
    if ((int)mboxStyle < 0)
    {
        switch (mboxStyle)
        {
        case SE_MBOK:
            i = 0;
            break;
        case SE_MBOKCANCEL:
            i = 1;
            break;
        case SE_MBYESNO:
            i = 2;
            break;
        case SE_MBAGREEDISAGREE:
            i = 3;
            break;
        }
    }
    else
    {
        switch (mboxStyle & 0x0F)
        {
        case MB_OK:
            i = 0;
            break;
        case MB_OKCANCEL:
            i = 1;
            break;
        case MB_YESNO:
            i = 2;
            break;
        }
    }
    SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_SETCURSEL, i, 0);
    if ((int)mboxStyle < 0)
        i = 4;
    else
    {
        switch (mboxStyle & 0xF0)
        {
        case 0:
            i = 0;
            break;
        case MB_ICONEXCLAMATION:
            i = 1;
            break;
        case MB_ICONINFORMATION:
            i = 2;
            break;
        case MB_ICONQUESTION:
            i = 3;
            break;
        }
    }
    SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_SETCURSEL, i, 0);
    const auto setEncodedText = [this](int item, const char* value)
    {
        const std::wstring wide = ZipTextToWide(value);
        SendDlgItemMessageW(Dlg, item, EM_SETLIMITTEXT, 0, 0);
        SetDlgItemTextW(Dlg, item, wide.c_str());
    };
    setEncodedText(IDC_MBOXTEXT, mboxText);
    setEncodedText(IDC_MBOXTITLE, mboxTitle);
    setEncodedText(IDC_TEXT, text);
    setEncodedText(IDC_TITLE, title);
    setEncodedText(IDC_BUTTONTEXT, button);
    setEncodedText(IDE_VENDOR, vendor);
    setEncodedText(IDE_WWW, www);
}

BOOL CSfxTextsDialog::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE1("CSfxTextsDialog::OnOK()");
    CSfxSettings settings = *SfxSettings;

    settings.MBoxStyle = 0;
    // read the message box type
    LRESULT i = SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_GETCURSEL, 0, 0);
    if (i != CB_ERR)
    {
        UINT ui = (UINT)(SendDlgItemMessage(Dlg, IDC_MBOXICON, CB_GETITEMDATA, i, 0) & 0xffffffff); // X64 - ITEMDATA contains a DWORD
        if (ui != CB_ERR)
            settings.MBoxStyle |= ui;
    }
    // read the button configuration
    i = SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_GETCURSEL, 0, 0);
    if (i != CB_ERR)
    {
        UINT ui = (UINT)(SendDlgItemMessage(Dlg, IDC_MBOXBUTTONS, CB_GETITEMDATA, i, 0) & 0xffffffff); // X64 - ITEMDATA contains a DWORD
        if (ui != CB_ERR)
        {
            if ((int)settings.MBoxStyle < 0)
            {
                switch (i)
                {
                case 0:
                    ui = SE_MBOK;
                    break;
                case 1:
                    ui = SE_MBOKCANCEL;
                    break;
                case 2:
                    ui = SE_MBYESNO;
                    break;
                case 3:
                    ui = SE_MBAGREEDISAGREE;
                    break;
                }
            }
            else
            {
                if ((int)ui < 0)
                {
                    SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_BADMSGBOXTYPE).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
                    return TRUE;
                }
            }
            settings.MBoxStyle |= ui;
        }
    }

    const std::wstring messageText = SPLGetDlgItemTextOwned(Dlg, IDC_MBOXTEXT);
    if (!TryWideToZipText(messageText.c_str(), settings.MBoxText))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_ERRFORMAT).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    const auto readEncodedField = [this](int item, char* field, int fieldSize)
    {
        const std::wstring value = SPLGetDlgItemTextOwned(Dlg, item);
        if (CopyWideToZipText(value.c_str(), field, fieldSize))
            return true;
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_TOOLONGNAME).c_str(), LoadStrW(IDS_ERROR).c_str(),
                                         MB_OK | MB_ICONEXCLAMATION);
        SetFocus(GetDlgItem(Dlg, item));
        return false;
    };
    if (!readEncodedField(IDC_MBOXTITLE, settings.MBoxTitle, _countof(settings.MBoxTitle)))
        return TRUE;
    if (!SalStrLen(settings.MBoxTitle) && !settings.MBoxText.empty())
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_ERRBADMBOXTITLE).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }

    if (!readEncodedField(IDC_TITLE, settings.Title, _countof(settings.Title)))
        return TRUE;
    if (!SalStrLen(settings.Title))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_ERRBADTITLE).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    if (!readEncodedField(IDC_TEXT, settings.Text, _countof(settings.Text)) ||
        !readEncodedField(IDC_BUTTONTEXT, settings.ExtractBtnText,
                          _countof(settings.ExtractBtnText)))
        return TRUE;
    if (!SalStrLen(settings.ExtractBtnText))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_BADBUTTONTEXT).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    if (!readEncodedField(IDE_VENDOR, settings.Vendor, _countof(settings.Vendor)) ||
        !readEncodedField(IDE_WWW, settings.WWW, _countof(settings.WWW)))
        return TRUE;

    *SfxSettings = settings;

    EndDialog(Dlg, IDOK);
    return TRUE;
}

BOOL CSfxTextsDialog::OnReset()
{
    CALL_STACK_MESSAGE1("CSfxTextsDialog::OnReset()");
    ResetControls(MB_OK, "", "", CurrentSfxLang->DlgTitle, CurrentSfxLang->DlgText,
                  CurrentSfxLang->ButtonText, CurrentSfxLang->Vendor,
                  CurrentSfxLang->WWW);
    return TRUE;
}

//******************************************************************************
//
// CManageFavoritiesDialog
//

INT_PTR WINAPI ManageFavoritiesDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CManageFavoritiesDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CManageFavoritiesDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_MANFAVS, [dlg](unsigned command) {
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

INT_PTR CManageFavoritiesDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CManageFavoritiesDialog::Proceed()");
    return SalDialogBoxParam(HLanguage, IDD_MANFAVS, Parent, ManageFavoritiesDlgProc, (LPARAM)this);
}

INT_PTR CManageFavoritiesDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CManageFavoritiesDialog::DialogProc(0x%X, 0x%IX, 0x%IX)",
                        uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        //controls
        case IDOK:
            EndDialog(Dlg, IDOK);
            return TRUE;
        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;

        case IDC_FAVORITIES:
            return OnFavorities(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);
        case IDC_RENAME:
            return OnRenameFavorite();
        case IDC_REMOVE:
            return OnRemoveFavorite();
        case IDC_REMOVEALL:
            return OnRemoveAllFavorities();
        }
        break;

        //case WM_DESTROY: break;
    }
    return FALSE;
}

void CManageFavoritiesDialog::RefreshFavorites(const std::wstring& selected)
{
    auto snapshot = sally::zip_actions::SortedFavorites();
    FavoriteListGeneration = snapshot.Generation;
    FavoriteListSnapshot = std::move(snapshot.Values);
    if (NamedActions.Window.Connected()) NamedActions.PublishFavorites();
    const auto list = GetDlgItem(Dlg, IDC_FAVORITIES);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    unsigned index = 0;
    for (std::size_t i = 0; i < FavoriteListSnapshot.size(); ++i)
    {
        const auto& row = FavoriteListSnapshot[i];
        const auto label = ZipTextToWide(row.Value.Name);
        SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        if (row.Identity == selected) index = static_cast<unsigned>(i);
    }
    if (!FavoriteListSnapshot.empty()) SendMessageW(list, LB_SETCURSEL, index, 0);
}
BOOL CManageFavoritiesDialog::OnInit(WPARAM, LPARAM)
{
    RefreshFavorites(); CenterDlgToParent(); return TRUE;
}

BOOL CManageFavoritiesDialog::OnFavorities(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CManageFavoritiesDialog::OnFavorities(0x%X, 0x%X, )",
                        wNotifyCode, wID);
    switch (wNotifyCode)
    {
    case LBN_KILLFOCUS:
    {
        /*
      SendMessage(hwndCtl, LB_SETCURSEL, -1, 0);
      FavFocus = FALSE;
      */
        break;
    }
    case LBN_SETFOCUS:
    {
        /*
      int i = SendMessage(hwndCtl, LB_GETCARETINDEX, 0, 0);
      if (i != LB_ERR) SendMessage(hwndCtl, LB_SETCURSEL, i, 0);
      FavFocus = TRUE;
      */
        break;
    }
    }
    return FALSE;
}

BOOL CManageFavoritiesDialog::OnRenameFavorite()
{
    const auto index = SendDlgItemMessageW(Dlg, IDC_FAVORITIES, LB_GETCURSEL, 0, 0);
    if (index < 0 || static_cast<std::size_t>(index) >= FavoriteListSnapshot.size()) return TRUE;
    const auto selected = FavoriteListSnapshot[index];
    const auto before = sally::zip_actions::Favorites().Read();
    auto candidate = selected;
    CRenFavDialog dialog(Dlg, candidate.Value.Name, true, selected.Identity);
    const auto result = dialog.Proceed();
    if (!NamedActions.Continuation()) return TRUE;
    if (result != IDOK) return TRUE;
    auto values = before->Values;
    const auto found = std::find_if(values.begin(), values.end(), [&](const auto& row) { return row.Identity == selected.Identity; });
    if (found == values.end()) return TRUE;
    found->Value = candidate.Value;
    if (sally::zip_actions::Favorites().Commit(before->Generation, std::move(values))) RefreshFavorites(selected.Identity);
    return TRUE;
}
BOOL CManageFavoritiesDialog::OnRemoveFavorite()
{
    const auto index = SendDlgItemMessageW(Dlg, IDC_FAVORITIES, LB_GETCURSEL, 0, 0);
    if (index < 0 || static_cast<std::size_t>(index) >= FavoriteListSnapshot.size()) return TRUE;
    const auto selected = FavoriteListSnapshot[index];
    const auto before = sally::zip_actions::Favorites().Read();
    const auto prompt = SPLFormatStringOwned(LangStr(IDS_REMOVEWARN).c_str(), ZipTextToWide(selected.Value.Name).c_str());
    const auto choice = SalamanderGeneral->SalMessageBox(Dlg, prompt.c_str(), LoadStrW(IDS_REMOVEWARNTITLE).c_str(), MB_YESNO);
    if (!NamedActions.Continuation()) return TRUE;
    if (choice != IDYES) return TRUE;
    auto values = before->Values;
    values.erase(std::remove_if(values.begin(), values.end(), [&](const auto& row) { return row.Identity == selected.Identity; }), values.end());
    if (sally::zip_actions::Favorites().Commit(before->Generation, std::move(values))) RefreshFavorites();
    return TRUE;
}
BOOL CManageFavoritiesDialog::OnRemoveAllFavorities()
{
    const auto before = sally::zip_actions::Favorites().Read();
    if (before->Values.empty()) return TRUE;
    const auto choice = SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_REMOVEALLWARN).c_str(), LoadStrW(IDS_REMOVEWARNTITLE).c_str(), MB_YESNO);
    if (!NamedActions.Continuation()) return TRUE;
    if (choice == IDYES && sally::zip_actions::Favorites().Commit(before->Generation, {})) RefreshFavorites();
    return TRUE;
}

INT_PTR ManageFavoritiesDialog(HWND parent)
{
    CALL_STACK_MESSAGE1("ManageFavoritiesDialog()");
    CManageFavoritiesDialog dlg(parent);
    return dlg.Proceed();
}
