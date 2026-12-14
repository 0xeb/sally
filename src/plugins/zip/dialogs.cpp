// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include <cmath>
#include "plugindarkmode.h"
#include <vector>
#include <crtdbg.h>
#include <ostream>
#include <stdio.h>
#include <commctrl.h>
#include <tchar.h>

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
#include "lang\lang.rh"
#include "chicon.h"
#include "common.h"
#include "add_del.h"
#include "dialogs.h"


TIndirectArray2<CSfxLang>* SfxLanguages = NULL;
CSfxLang* DefLanguage = NULL;

LRESULT CALLBACK TextControlProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR subclass, DWORD_PTR)
try
{
    CALL_STACK_MESSAGE4("TextControlProc(, 0x%X, 0x%IX, 0x%IX)", uMsg, wParam,
                        lParam);
    switch (uMsg)
    {
    case WM_PAINT:
    {
        RECT r;
        PAINTSTRUCT ps;
        std::vector<wchar_t> txt(4096);

        GetClientRect(hWnd, &r);
        BeginPaint(hWnd, &ps);
        HBRUSH DialogBrush = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        if (DialogBrush)
        {
            FillRect(ps.hdc, &r, DialogBrush);
            DeleteObject(DialogBrush);
        }
        UINT format = DT_SINGLELINE | DT_BOTTOM | DT_NOPREFIX;
        DWORD color = GetSysColor(COLOR_BTNTEXT);
        HFONT hCurrentFont = (HFONT)SendMessage(hWnd, WM_GETFONT, 0, 0);
        int ID = GetDlgCtrlID(hWnd);
        format |= DT_PATH_ELLIPSIS;
        HFONT hOldFont = (HFONT)SelectObject(ps.hdc, hCurrentFont);
        SetTextColor(ps.hdc, color);
        int prevBkMode = SetBkMode(ps.hdc, TRANSPARENT);
        int len = GetWindowTextW(hWnd, txt.data(), (int)txt.size());
        DrawTextW(ps.hdc, txt.data(), len, &r, format);
        SetBkMode(ps.hdc, prevBkMode);
        SelectObject(ps.hdc, hOldFont);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursor(NULL, IDC_HAND));
        return FALSE;
    }
    if (uMsg == WM_NCDESTROY) RemoveWindowSubclass(hWnd, TextControlProc, subclass);
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}
catch (...)
{
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

LRESULT CALLBACK SmallIconProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR subclass, DWORD_PTR)
try
{
    CALL_STACK_MESSAGE4("SmallIconProc(, 0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_PAINT:
    {
        HICON icon = (HICON)SendMessage(GetParent(hWnd), WM_USER_GETICON, (WPARAM)hWnd, 0);

        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT r;
        GetClientRect(hWnd, &r);

        HBRUSH DialogBrush = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        if (DialogBrush)
        {
            FillRect(ps.hdc, &r, DialogBrush);
            DeleteObject(DialogBrush);
        }
        HRGN region = CreateRectRgn(r.left, r.top, r.right, r.bottom);
        if (region != NULL)
        {
            SelectClipRgn(ps.hdc, region);
            DeleteObject(region);
        }
        if (icon)
            DrawIconEx(hdc, (r.right - 16) / 2, (r.bottom - 16) / 2, icon, 0, 0, 0, NULL, DI_NORMAL);
        EndPaint(hWnd, &ps);
        return 0;
    }
    }
    if (uMsg == WM_NCDESTROY) RemoveWindowSubclass(hWnd, SmallIconProc, subclass);
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}
catch (...)
{
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

//CDlgRoot

void CDlgRoot::CenterDlgToParent()
{
    CALL_STACK_MESSAGE1("CDlgRoot::CenterDlgToParent()");
    HWND hParent = GetParent(Dlg);
    if (hParent != NULL)
        SalamanderGeneral->MultiMonCenterWindow(Dlg, hParent, TRUE);
}

void CDlgRoot::SubClassStatic(DWORD wID, bool subclass)
{
    CALL_STACK_MESSAGE3("CDlgRoot::SubClassStatic(0x%X, %d)", wID, subclass);
    if (subclass)
        SetWindowSubclass(GetDlgItem(Dlg, wID), TextControlProc, 1, 0);
    else
        RemoveWindowSubclass(GetDlgItem(Dlg, wID), TextControlProc, 1);
}

void CDlgRoot::SubClassSmallIcon(DWORD wID, bool subclass)
{
    CALL_STACK_MESSAGE3("CDlgRoot::SubClassSmallIcon(0x%X, %d)", wID, subclass);
    if (subclass)
        SetWindowSubclass(GetDlgItem(Dlg, wID), SmallIconProc, 1, 0);
    else
        RemoveWindowSubclass(GetDlgItem(Dlg, wID), SmallIconProc, 1);
}

//CPackDialog

LRESULT CALLBACK CBEditCtrlProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR subclass, DWORD_PTR)
try
{
    CALL_STACK_MESSAGE4("CBEditCtrlProc(, 0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_SETTEXT:
    {
        if (lParam)
        {
            std::wstring text(reinterpret_cast<const wchar_t*>(lParam));
            const auto space = text.find(L' ');
            if (space != std::wstring::npos) text.resize(space);
            return DefSubclassProc(hWnd, uMsg, wParam, reinterpret_cast<LPARAM>(text.c_str()));
        }
    }
    }
    if (uMsg == WM_NCDESTROY) RemoveWindowSubclass(hWnd, CBEditCtrlProc, subclass);
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}
catch (...)
{
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

BOOL CALLBACK EnumChildProc(HWND hwnd, LPARAM lParam)
{
    CALL_STACK_MESSAGE_NONE
    *(HWND*)lParam = hwnd;
    return FALSE;
}

void CPackDialog::SubClassComboBox(DWORD wID, bool subclass)
{
    CALL_STACK_MESSAGE3("CPackDialog::SubClassComboBox(0x%X, %d)", wID, subclass);
    //CBEditCtrl = GetDlgItem(GetDlgItem(Dlg, wID), 0x03E9);
    if (subclass)
    {
        HWND cb = GetDlgItem(Dlg, wID);
        if (cb)
            EnumChildWindows(cb, EnumChildProc, (LPARAM)&CBEditCtrl);
        if (CBEditCtrl)
        {
            SetWindowSubclass(CBEditCtrl, CBEditCtrlProc, 1, 0);
        }
        //SetWindowPos(Dlg, 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    else
    {
        if (CBEditCtrl)
        {
            RemoveWindowSubclass(CBEditCtrl, CBEditCtrlProc, 1);
        }
    }
}

INT_PTR WINAPI PackDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CPackDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CPackDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_EXPACKOPTIONS, [dlg](unsigned command) {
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

INT_PTR CPackDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CPackDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_EXPACKOPTIONS),
                          Parent, PackDlgProc, (LPARAM)this);
}

INT_PTR CPackDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CPackDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return FALSE;

        case IDC_MULTIVOL:
            return OnMultiVol(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDC_SEQNAME:
            return OnSeqName(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDC_SELFEXTR:
            return OnSelfExtr(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDC_ENCRYPT:
            return OnEncrypt(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDC_VOLSIZE:
            return OnVolSize(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDC_ADVANCED:
            return OnAdvanced(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDC_CONFIG:
            return OnConfig(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDHELP:
            SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_EXPACKOPTIONS, FALSE);
            return TRUE;
        }
        break;

    case WM_HELP:
        SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_EXPACKOPTIONS, FALSE);
        return TRUE;

    case WM_DESTROY:
        SubClassStatic(IDC_ARCHIVE, false);
        SubClassComboBox(IDC_VOLSIZE, false);
        break;

    case WM_USER_SETVOLSIZE:
        return SetVolSize(wParam, lParam);
    }
    return FALSE;
}

BOOL CPackDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CPackDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    int i;
    wchar_t bufW[MAX_VOL_STR + 4];

    SubClassStatic(IDC_ARCHIVE, true);
    SubClassComboBox(IDC_VOLSIZE, true);

    if ((DecimalSeparatorLen = GetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_SDECIMAL, DecimalSeparator, 5)) == 0 ||
        DecimalSeparatorLen > 5)
    {
        strcpy(DecimalSeparator, ".");
        DecimalSeparatorLen = 1;
    }
    else
    {
        DecimalSeparatorLen--;
        DecimalSeparator[DecimalSeparatorLen] = 0; // make sure there is a zero terminator at the end
    }

    SendDlgItemMessage(Dlg, IDC_UNITS, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_SIZE_KB).c_str());
    SendDlgItemMessage(Dlg, IDC_UNITS, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_SIZE_MB).c_str());
    for (i = 0; i < 5 && Config->VolSizeCache[i][0] != 0; i++)
    {
        const std::wstring size = ZipTextToWide(Config->VolSizeCache[i]);
        swprintf_s(bufW, L"%ls %ls", size.c_str(), LangStr(Config->VolSizeUnits[i] == 0 ? IDS_SIZE_KB : IDS_SIZE_MB).c_str());
        SendDlgItemMessage(Dlg, IDC_VOLSIZE, CB_ADDSTRING, 0, (LPARAM)bufW);
    }
    SendDlgItemMessage(Dlg, IDC_VOLSIZE, CB_ADDSTRING, 0, (LPARAM)LangStr(IDS_AUTO).c_str());

    SendDlgItemMessage(Dlg, IDC_VOLSIZE, CB_LIMITTEXT, MAX_VOL_STR - 1, 0);
    SendDlgItemMessage(Dlg, IDC_PASSWORD1, EM_SETLIMITTEXT, MAX_PASSWORD - 1, 0);
    SendDlgItemMessage(Dlg, IDC_PASSWORD2, EM_SETLIMITTEXT, MAX_PASSWORD - 1, 0);

    if (Config->EncryptMethod == EM_ZIP20)
        SendDlgItemMessage(Dlg, IDC_ENC_ZIP20, BM_SETCHECK, BST_CHECKED, 0);
    else if (Config->EncryptMethod == EM_AES128)
        SendDlgItemMessage(Dlg, IDC_ENC_AES128, BM_SETCHECK, BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_ENC_AES256, BM_SETCHECK, BST_CHECKED, 0);

    if (Config->DefSfxFile.empty())
        EnableWindow(GetDlgItem(Dlg, IDC_SELFEXTR), FALSE);

    if (Config->LastUsedAuto)
    {
        SendDlgItemMessage(Dlg, IDC_VOLSIZE, CB_SELECTSTRING, -1, (LPARAM)LangStr(IDS_AUTO).c_str());
        SendDlgItemMessage(Dlg, IDC_UNITS, CB_SETCURSEL, 0, 0);
    }
    else
    {
        SendDlgItemMessage(Dlg, IDC_VOLSIZE, CB_SETCURSEL, 0, 0);
        SendDlgItemMessage(Dlg, IDC_UNITS, CB_SETCURSEL, Config->VolSizeUnits[0] == 0 ? 0 : 1, 0);
    }

    ResetControls();

    CenterDlgToParent();
    return TRUE;
}

BOOL CPackDialog::OnMultiVol(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CPackDialog::OnMultiVol(0x%X, 0x%X, )", wNotifyCode, wID);

    switch (wNotifyCode)
    {
    case BN_CLICKED:
        if (SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED)
        {
            EnableWindow(GetDlgItem(Dlg, IDC_VOLSIZE), TRUE);
            EnableWindow(GetDlgItem(Dlg, IDC_UNITS), TRUE);
            if ((Flags & PD_REMOVALBE))
                EnableWindow(GetDlgItem(Dlg, IDC_SEQNAME), TRUE);
            if (SendDlgItemMessage(Dlg, IDC_SELFEXTR, BM_GETCHECK, 0, 0) == BST_UNCHECKED)
            {
                const std::wstring name = MakeZipVolumeFileName(
                    1, SendDlgItemMessage(Dlg, IDC_SEQNAME, BM_GETCHECK, 0, 0) == BST_CHECKED,
                    ZipFile.c_str(), Config->WinZipNames &&
                                         SendDlgItemMessage(Dlg, IDC_SELFEXTR, BM_GETCHECK, 0, 0) == BST_UNCHECKED);
                SetDlgItemTextW(Dlg, IDC_ARCHIVE, name.c_str());
                InvalidateRect(GetDlgItem(Dlg, IDC_ARCHIVE), NULL, TRUE);
                UpdateWindow(GetDlgItem(Dlg, IDC_ARCHIVE));
            }
            SetWindowTextW(Dlg, LangStr(IDS_CREAETARCH).c_str());
        }
        else
        {
            EnableWindow(GetDlgItem(Dlg, IDC_VOLSIZE), FALSE);
            EnableWindow(GetDlgItem(Dlg, IDC_UNITS), FALSE);
            EnableWindow(GetDlgItem(Dlg, IDC_SEQNAME), FALSE);
            if (SendDlgItemMessage(Dlg, IDC_SELFEXTR, BM_GETCHECK, 0, 0) == BST_UNCHECKED)
            {
                SetDlgItemTextW(Dlg, IDC_ARCHIVE, ZipFile.c_str());
                InvalidateRect(GetDlgItem(Dlg, IDC_ARCHIVE), NULL, TRUE);
                UpdateWindow(GetDlgItem(Dlg, IDC_ARCHIVE));
            }
            if ((Flags & PD_NEWARCHIVE) == 0 &&
                SendDlgItemMessage(Dlg, IDC_SELFEXTR, BM_GETCHECK, 0, 0) == BST_UNCHECKED)
            {
                SetWindowTextW(Dlg, LangStr(IDS_ADDTOARCHIVE).c_str());
            }
        }
        return TRUE;
    }
    return FALSE;
}

BOOL CPackDialog::OnSeqName(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CPackDialog::OnSeqName(0x%X, 0x%X, )", wNotifyCode, wID);

    switch (wNotifyCode)
    {
    case BN_CLICKED:
        if (SendDlgItemMessage(Dlg, IDC_SELFEXTR, BM_GETCHECK, 0, 0) == BST_UNCHECKED)
        {
            const std::wstring name = MakeZipVolumeFileName(
                1, SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED,
                ZipFile.c_str(), Config->WinZipNames &&
                                     SendDlgItemMessage(Dlg, IDC_SELFEXTR, BM_GETCHECK, 0, 0) == BST_UNCHECKED);
            SetDlgItemTextW(Dlg, IDC_ARCHIVE, name.c_str());
            InvalidateRect(GetDlgItem(Dlg, IDC_ARCHIVE), NULL, TRUE);
            UpdateWindow(GetDlgItem(Dlg, IDC_ARCHIVE));
        }
        return TRUE;
    }
    return FALSE;
}

BOOL CPackDialog::OnSelfExtr(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CPackDialog::OnSelfExtr(0x%X, 0x%X, )", wNotifyCode, wID);
    switch (wNotifyCode)
    {
    case BN_CLICKED:
        if (SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED)
        {
            EnableWindow(GetDlgItem(Dlg, IDC_ADVANCED), TRUE);
            const std::wstring path = ReplaceZipPathExtension(ZipFile, L".exe");
            SetDlgItemTextW(Dlg, IDC_ARCHIVE, path.c_str());
            InvalidateRect(GetDlgItem(Dlg, IDC_ARCHIVE), NULL, TRUE);
            UpdateWindow(GetDlgItem(Dlg, IDC_ARCHIVE));
            SetWindowTextW(Dlg, LangStr(IDS_CREAETARCH).c_str());
        }
        else
        {
            EnableWindow(GetDlgItem(Dlg, IDC_ADVANCED), FALSE);
            if (SendDlgItemMessage(Dlg, IDC_MULTIVOL, BM_GETCHECK, 0, 0) == BST_CHECKED)
            {
                const std::wstring name = MakeZipVolumeFileName(
                    1, SendDlgItemMessage(Dlg, IDC_SEQNAME, BM_GETCHECK, 0, 0) == BST_CHECKED,
                    ZipFile.c_str(), Config->WinZipNames);
                SetDlgItemTextW(Dlg, IDC_ARCHIVE, name.c_str());
            }
            else
            {
                SetDlgItemTextW(Dlg, IDC_ARCHIVE, ZipFile.c_str());
            }
            InvalidateRect(GetDlgItem(Dlg, IDC_ARCHIVE), NULL, TRUE);
            UpdateWindow(GetDlgItem(Dlg, IDC_ARCHIVE));
            if ((Flags & PD_NEWARCHIVE) == 0 &&
                SendDlgItemMessage(Dlg, IDC_MULTIVOL, BM_GETCHECK, 0, 0) == BST_UNCHECKED)
            {
                SetWindowTextW(Dlg, LangStr(IDS_ADDTOARCHIVE).c_str());
            }
        }
        return TRUE;
    }
    return FALSE;
}

BOOL CPackDialog::OnEncrypt(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CPackDialog::OnEncrypt(0x%X, 0x%X, )", wNotifyCode, wID);
    switch (wNotifyCode)
    {
    case BN_CLICKED:
    {
        BOOL bChecked = SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED;

        EnableWindow(GetDlgItem(Dlg, IDC_PASSWORD1), bChecked);
        EnableWindow(GetDlgItem(Dlg, IDC_PASSWORD2), bChecked);
        EnableWindow(GetDlgItem(Dlg, IDC_ENC_ZIP20), bChecked);
        EnableWindow(GetDlgItem(Dlg, IDC_ENC_AES128), bChecked);
        EnableWindow(GetDlgItem(Dlg, IDC_ENC_AES256), bChecked);
        if (bChecked)
            SetFocus(GetDlgItem(Dlg, IDC_PASSWORD1));
        return TRUE;
    }
    }
    return FALSE;
}

BOOL CPackDialog::SetVolSize(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CPackDialog::SetVolSize(0x%IX, 0x%IX)", wParam, lParam);
    wchar_t buf[32];
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%Iu", wParam);
    SendDlgItemMessage(Dlg, IDC_VOLSIZE, WM_SETTEXT, 0, (LPARAM)buf);
    SendDlgItemMessage(Dlg, IDC_VOLSIZE, CB_SETEDITSEL, 0, MAKELPARAM((0), (-1)));
    return FALSE;
}

BOOL CPackDialog::OnVolSize(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CPackDialog::OnVolSize(0x%X, 0x%X, )", wNotifyCode, wID);
    switch (wNotifyCode)
    {
    case CBN_SELCHANGE:
    {
        LRESULT curSel = SendDlgItemMessage(Dlg, wID, CB_GETCURSEL, 0, 0);
        if (curSel != CB_ERR)
        {
            if (curSel < 5 && Config->VolSizeCache[curSel][0] != 0)
            {
                SendDlgItemMessage(Dlg, IDC_UNITS, CB_SETCURSEL,
                                   Config->VolSizeUnits[curSel] == 0 ? 0 : 1, 0);
            }
        }
        return TRUE;
    }
    }
    return FALSE;
}

namespace
{
void PublishPackOptions(CExtendedOptions& target, CExtendedOptions& staged)
{
    auto previous = target.Icons;
    const auto previousCount = target.IconsCount;
    target = staged;
    if (staged.Icons)
    {
        if (previous) DestroyIcons(previous, previousCount);
        staged.Icons = nullptr; staged.IconsCount = 0;
    }
    else { target.Icons = previous; target.IconsCount = previousCount; }
}
}
BOOL CPackDialog::OnAdvanced(WORD, WORD, HWND)
{
    auto staged = *PackOptions;
    staged.Icons = nullptr; staged.IconsCount = 0;
    auto reaction = Config->ChangeLangReaction;
    CAdvancedSEDialog dialog(Dlg, PackObject, &staged, &reaction);
    const auto result = dialog.Proceed();
    const bool current = NamedActions.Continuation();
    if (current && result == IDOK) { PublishPackOptions(*PackOptions, staged); Config->ChangeLangReaction = reaction; }
    if (staged.Icons) DestroyIcons(staged.Icons, staged.IconsCount);
    return TRUE;
}
BOOL CPackDialog::OnConfig(WORD, WORD, HWND)
{
    auto staged = *Config;
    staged.ShowExOptions = IsDlgButtonChecked(Dlg, IDC_DONTSHOW) != BST_CHECKED;
    CConfigDialog dialog(Dlg, &staged);
    const auto result = dialog.Proceed();
    if (!NamedActions.Continuation()) return TRUE;
    if (result == IDOK)
    {
        *Config = std::move(staged);
        CheckDlgButton(Dlg, IDC_DONTSHOW, Config->ShowExOptions ? BST_UNCHECKED : BST_CHECKED);
        if (SalamanderGeneral->GetPanelPluginData(PANEL_LEFT)) SalamanderGeneral->PostRefreshPanelPath(PANEL_LEFT);
        if (SalamanderGeneral->GetPanelPluginData(PANEL_RIGHT)) SalamanderGeneral->PostRefreshPanelPath(PANEL_RIGHT);
    }
    return TRUE;
}

BOOL CPackDialog::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CPackDialog::OnOK(0x%X, 0x%X, )", wNotifyCode, wID);
    PackOptions->Action = PA_NORMAL;
    if (SendDlgItemMessage(Dlg, IDC_MULTIVOL, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        if (Config->Level < 1)
        {
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_MULTISTORED).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            return TRUE;
        }

        bool mb = SendDlgItemMessage(Dlg, IDC_UNITS, CB_GETCURSEL, 0, 0) == 1;
        bool ok = false;
        wchar_t volSize[MAX_VOL_STR];

        PackOptions->Action |= PA_MULTIVOL;

        *volSize = 0;
        SendDlgItemMessage(Dlg, IDC_VOLSIZE, WM_GETTEXT, MAX_VOL_STR, (LPARAM)volSize);
        // WM_GETTEXT above is wchar_t-generic too, so this buffer was receiving
        // UTF-16 into narrow storage - the read side of the same bug as the WM_SETTEXT calls.
        wchar_t* sour = volSize;
        while (*sour && *sour == L' ')
            sour++;
        const std::wstring automatic = LangStr(IDS_AUTO);
        if (!_wcsnicmp(sour, automatic.c_str(), automatic.size()))
        {
            PackOptions->VolumeSize = -1;
            ok = true;
        }
        else
        {
            if (lstrlenW(sour) < 12)
            {
                double aux;
                // Atod parses a NUMBER, so its input is ASCII by construction
                // and narrowing here cannot lose anything. Config->VolSizeCache below is a
                // narrow registry field, so the same bridge serves both.
                if (Atod(ZipLegacyFormatBytes(sour).c_str(), DecimalSeparator, &aux))
                {
                    const double bytes = aux * (mb ? 1024.0 * 1024.0 : 1024.0);
                    // The existing input bound also keeps the byte conversion
                    // well below QWORD's limit. Floor only after unit scaling.
                    if (std::isfinite(aux) && aux > 0 && bytes < 4294967296.0 && bytes >= 1024.0)
                    {
                        const QWORD u = static_cast<QWORD>(bytes);

                        if (u >= 1024)
                        {
                            PackOptions->VolumeSize = u;
                            ok = 1;
                        }
                    }
                }
            }
        }
        if (!ok)
        {
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_BADVOLSIZE).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            return TRUE;
        }
        //update volume size cache
        if (PackOptions->VolumeSize == -1)
            Config->LastUsedAuto = true;
        else
        {
            //LRESULT cs = SendDlgItemMessage(Dlg, IDC_VOLSIZE, CB_GETCURSEL, 0, 0);
            LRESULT i;
            /*
      if (cs == CB_ERR || cs < 5 && Config->VolSizeUnits[cs] != (mb ? 1 : 0))
      {*/
            double d1, d2;
            Atod(ZipLegacyFormatBytes(volSize).c_str(), DecimalSeparator, &d1);
            if (mb)
                d1 *= 1024;
            for (i = 0; i < 4 && Config->VolSizeCache[i][0] != 0; i++)
            {
                Atod(Config->VolSizeCache[i], DecimalSeparator, &d2);
                d2 *= Config->VolSizeUnits[i] == 1 ? 1024 : 1;
                if (d1 == d2)
                    break;
            }
            for (; i > 0; i--)
            {
                lstrcpyA(Config->VolSizeCache[i], Config->VolSizeCache[i - 1]);
                //Config->VolSizeCache[i] = Config->VolSizeCache[i - 1];
                Config->VolSizeUnits[i] = Config->VolSizeUnits[i - 1];
            }
            lstrcpyA(Config->VolSizeCache[0], ZipLegacyFormatBytes(volSize).c_str());
            Config->VolSizeUnits[0] = mb ? 1 : 0;
            Config->LastUsedAuto = false;
            /*
      }
      else
      {
        if (cs < 5 )//&& Config->VolSizeCache[cs])
        {
          for (i = cs; i > 0; i--)
          {
            lstrcpyA(Config->VolSizeCache[i], Config->VolSizeCache[i - 1]);
            Config->VolSizeUnits[i] = Config->VolSizeUnits[i - 1];
          }
          lstrcpyA(Config->VolSizeCache[0], volSize);
          Config->VolSizeUnits[0] = mb ? 1 : 0;
          Config->LastUsedAuto = false;
        }
      }
      */
        }

        PackOptions->SeqNames = SendDlgItemMessage(Dlg, IDC_SEQNAME, BM_GETCHECK, 0, 0) == BST_CHECKED;
    }

    if (SendDlgItemMessage(Dlg, IDC_SELFEXTR, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        PackOptions->Action |= PA_SELFEXTRACT;
    }

    if (SendDlgItemMessage(Dlg, IDC_ENCRYPT, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        if (Config->Level < 1)
        {
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_ECRYPTSTORED).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            return TRUE;
        }

        if ((PackOptions->Action & PA_SELFEXTRACT) && (SendDlgItemMessage(Dlg, IDC_ENC_ZIP20, BM_GETCHECK, 0, 0) != BST_CHECKED))
        {
            // SFX doesn't support AES...
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_ECRYPTSFX).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            return TRUE;
        }

        std::string pwd1;
        std::string pwd2;

        const auto firstRead = ReadDlgItemZipLegacyTextResult(Dlg, IDC_PASSWORD1, pwd1);
        if (!firstRead.Succeeded())
        {
            ShowZipTextInputError(Dlg, firstRead, sizeof(PackOptions->Password) - 1);
            return TRUE;
        }
        const auto secondRead = ReadDlgItemZipLegacyTextResult(Dlg, IDC_PASSWORD2, pwd2);
        if (!secondRead.Succeeded())
        {
            ShowZipTextInputError(Dlg, secondRead, sizeof(PackOptions->Password) - 1);
            return TRUE;
        }
        if (!pwd1.empty() && !pwd2.empty())
        {
            if (pwd1 == pwd2)
            {
                if (pwd1.size() + 1 > sizeof(PackOptions->Password))
                {
                    SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_PWDTOOLONG).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
                    return TRUE;
                }
                std::memcpy(PackOptions->Password, pwd1.c_str(), pwd1.size() + 1);
            }
            else
            {
                SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_PWDDONTMATCH).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
                return TRUE;
            }
        }
        else
        {
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_PWDTOOSHORT).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            return TRUE;
        }
        PackOptions->Encrypt = true;
        if (SendDlgItemMessage(Dlg, IDC_ENC_ZIP20, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->EncryptMethod = EM_ZIP20;
        else if (SendDlgItemMessage(Dlg, IDC_ENC_AES128, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->EncryptMethod = EM_AES128;
        else
            Config->EncryptMethod = EM_AES256;
    }
    else
        PackOptions->Encrypt = false;

    if (SendDlgItemMessage(Dlg, IDC_DONTSHOW, BM_GETCHECK, 0, 0) == BST_CHECKED)
        Config->ShowExOptions = false;
    else
        Config->ShowExOptions = true;

    EndDialog(Dlg, IDOK);
    return TRUE;
}

void CPackDialog::ResetControls()
{
    CALL_STACK_MESSAGE1("CPackDialog::ResetControls()");

    if (PackOptions->Action & PA_MULTIVOL)
        SendDlgItemMessage(Dlg, IDC_MULTIVOL, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    if (PackOptions->SeqNames || !(Flags & PD_REMOVALBE))
        SendDlgItemMessage(Dlg, IDC_SEQNAME, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    if (PackOptions->Action & PA_SELFEXTRACT)
        SendDlgItemMessage(Dlg, IDC_SELFEXTR, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    if (PackOptions->Encrypt)
        SendDlgItemMessage(Dlg, IDC_ENCRYPT, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);

    SetWindowTextW(Dlg, Flags & PD_NEWARCHIVE || PackOptions->Action & (PA_MULTIVOL | PA_SELFEXTRACT)
                           ? LangStr(IDS_CREAETARCH).c_str()
                           : LangStr(IDS_ADDTOARCHIVE).c_str());
    std::wstring archive = ZipFile;
    if (PackOptions->Action & PA_MULTIVOL)
    {
        archive = MakeZipVolumeFileName(
            1, PackOptions->SeqNames, ZipFile.c_str(),
            Config->WinZipNames && !(PackOptions->Action & PA_SELFEXTRACT));
    }
    if (PackOptions->Action & PA_SELFEXTRACT)
        archive = ReplaceZipPathExtension(ZipFile, L".exe");
    SetDlgItemTextW(Dlg, IDC_ARCHIVE, archive.c_str());
}

INT_PTR PackDialog(HWND parent, CZipPack* packObject, CConfiguration* config,
                   CExtendedOptions* packOptions, const wchar_t* zipFile, unsigned flags)
{
    CALL_STACK_MESSAGE3("PackDialog(, , , , %ls, 0x%X)", zipFile, flags);
    CPackDialog dlg(parent, packObject, config, packOptions, zipFile, flags);
    return dlg.Proceed();
}

// CConfigDialog

INT_PTR WINAPI ConfigDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CConfigDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CConfigDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        PluginDarkMode_ApplyDialogTheme(hDlg);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_CONFIG, [dlg](unsigned command) {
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

INT_PTR CConfigDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CConfigDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_CONFIG),
                          Parent, ConfigDlgProc, (LPARAM)this);
}

INT_PTR CConfigDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CConfigDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;

        case IDC_DEFAULT:
            return OnDefault(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDHELP:
            SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_CONFIG, FALSE);
            return TRUE;
        }
        break;

    case WM_HELP:
        SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_CONFIG, FALSE);
        return TRUE;
    }
    return FALSE;
}

BOOL CConfigDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CConfigDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    if (Config->AutoExpandMV)
        SendDlgItemMessage(Dlg, IDC_AUTOEXPANDMV, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_AUTOEXPANDMV, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    if (Config->BackupZip)
        SendDlgItemMessage(Dlg, IDC_BACKUP, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_BACKUP, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    if (Config->NoEmptyDirs)
        SendDlgItemMessage(Dlg, IDC_NOEMPTYDIRS, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_NOEMPTYDIRS, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    if (Config->WinZipNames)
        SendDlgItemMessage(Dlg, IDC_WINZIPNAMES, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_WINZIPNAMES, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    SendDlgItemMessage(Dlg, IDC_LEVEL, EM_LIMITTEXT, 1, 0);
    SetDlgItemInt(Dlg, IDC_LEVEL, Config->Level, TRUE);

    if (Config->TimeToNewestFile)
        SendDlgItemMessage(Dlg, IDC_SETFILETIME, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_SETFILETIME, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    if (Config->ShowExOptions)
        SendDlgItemMessage(Dlg, IDC_SHOWEXOPTIONS, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_SHOWEXOPTIONS, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    if (Config->DefSfxFile.empty() || !LoadSfxLangs(Dlg, Config->DefSfxFile.c_str(), false))
        EnableWindow(GetDlgItem(Dlg, IDC_LANGUAGE), FALSE);

    if (Config->ChangeLangReaction == CLR_ASK)
        SendDlgItemMessage(Dlg, IDC_ASK, BM_SETCHECK, BST_CHECKED, 0);
    if (Config->ChangeLangReaction == CLR_REPLACE)
        SendDlgItemMessage(Dlg, IDC_REPLACE, BM_SETCHECK, BST_CHECKED, 0);
    if (Config->ChangeLangReaction == CLR_PRESERVE)
        SendDlgItemMessage(Dlg, IDC_LEAVE, BM_SETCHECK, BST_CHECKED, 0);

    SendDlgItemMessage(Dlg, IDC_CFG_LISTINFOPACKEDSIZE, BM_SETCHECK, Config->ListInfoPackedSize ? BST_CHECKED : BST_UNCHECKED, 0);

    CenterDlgToParent();
    return TRUE;
}

BOOL CConfigDialog::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CConfigDialog::OnOK(0x%X, 0x%X, )", wNotifyCode, wID);
    BOOL sucess;

    int i = (int)GetDlgItemInt(Dlg, IDC_LEVEL, &sucess, FALSE);

    if (!sucess || i < 0 || i > 9)
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_BADLEVEL).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
    else
    {
        Config->Level = i;
        if (SendDlgItemMessage(Dlg, IDC_AUTOEXPANDMV, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->AutoExpandMV = true;
        else
            Config->AutoExpandMV = false;

        if (SendDlgItemMessage(Dlg, IDC_BACKUP, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->BackupZip = true;
        else
            Config->BackupZip = false;

        if (SendDlgItemMessage(Dlg, IDC_NOEMPTYDIRS, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->NoEmptyDirs = true;
        else
            Config->NoEmptyDirs = false;

        if (SendDlgItemMessage(Dlg, IDC_SETFILETIME, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->TimeToNewestFile = true;
        else
            Config->TimeToNewestFile = false;

        if (SendDlgItemMessage(Dlg, IDC_WINZIPNAMES, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->WinZipNames = TRUE;
        else
            Config->WinZipNames = FALSE;

        if (SendDlgItemMessage(Dlg, IDC_SHOWEXOPTIONS, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->ShowExOptions = true;
        else
            Config->ShowExOptions = false;

        LRESULT j = SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
        if (j != CB_ERR)
        {
            CSfxLang* lang = (CSfxLang*)SendDlgItemMessage(Dlg, IDC_LANGUAGE, CB_GETITEMDATA, j, 0);
            if ((LRESULT)lang != CB_ERR)
            {
                Config->DefSfxFile = ZipTextToWide(lang->FileName.c_str());
            }
        }

        if (SendDlgItemMessage(Dlg, IDC_ASK, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->ChangeLangReaction = CLR_ASK;
        if (SendDlgItemMessage(Dlg, IDC_REPLACE, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->ChangeLangReaction = CLR_REPLACE;
        if (SendDlgItemMessage(Dlg, IDC_LEAVE, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->ChangeLangReaction = CLR_PRESERVE;

        if (SendDlgItemMessage(Dlg, IDC_CFG_LISTINFOPACKEDSIZE, BM_GETCHECK, 0, 0) == BST_CHECKED)
            Config->ListInfoPackedSize = true;
        else
            Config->ListInfoPackedSize = false;

        EndDialog(Dlg, IDOK);
    }
    return TRUE;
}

BOOL CConfigDialog::OnDefault(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CConfigDialog::OnDefault(0x%X, 0x%X, )", wNotifyCode, wID);
    //Config->Level = DefConfig.Level;
    //Config->NoEmptyDirs = DefConfig.NoEmptyDirs;
    //Config->BackupZip = DefConfig.BackupZip;
    //Config->ShowExOptions = DefConfig.ShowExOptions;
    //Config->LastUsedAuto = DefConfig.LastUsedAuto;
    //Config->AutoExpandMV = DefConfig.AutoExpandMV;

    if (DefConfig.AutoExpandMV)
        SendDlgItemMessage(Dlg, IDC_AUTOEXPANDMV, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_AUTOEXPANDMV, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    if (DefConfig.BackupZip)
        SendDlgItemMessage(Dlg, IDC_BACKUP, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_BACKUP, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    if (DefConfig.NoEmptyDirs)
        SendDlgItemMessage(Dlg, IDC_NOEMPTYDIRS, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_NOEMPTYDIRS, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    if (DefConfig.TimeToNewestFile)
        SendDlgItemMessage(Dlg, IDC_SETFILETIME, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_SETFILETIME, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    //SendDlgItemMessage(Dlg, IDC_LEVEL, CB_LIMITTEXT, 1, 0);
    SetDlgItemInt(Dlg, IDC_LEVEL, DefConfig.Level, FALSE);

    if (DefConfig.ShowExOptions)
        SendDlgItemMessage(Dlg, IDC_SHOWEXOPTIONS, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    else
        SendDlgItemMessage(Dlg, IDC_SHOWEXOPTIONS, BM_SETCHECK, (WPARAM)BST_UNCHECKED, 0);

    // also select the correct SFX package
    if (IsWindowEnabled(GetDlgItem(Dlg, IDC_LANGUAGE)))
    {
        CSfxLang* lang;
        BOOL ok = FALSE;
        int i;
        for (i = 0; i < SfxLanguages->Count; i++)
        {
            lang = (*SfxLanguages)[i];
            const std::wstring fileName = ZipTextToWide(lang->FileName.c_str());
            if (CompareStringOrdinal(fileName.c_str(), -1, DefConfig.DefSfxFile.c_str(), -1, TRUE) == CSTR_EQUAL)
            {
                wchar_t langName[128];
                if (GetLocaleInfoW(MAKELCID(MAKELANGID(lang->LangID, SUBLANG_NEUTRAL), SORT_DEFAULT), LOCALE_SLANGUAGE, langName, 128))
                {
                    wchar_t* c = wcschr(langName, L' ');
                    if (c)
                        *c = 0;
                    if (SendDlgItemMessageW(Dlg, IDC_LANGUAGE, CB_SELECTSTRING, -1, reinterpret_cast<LPARAM>(langName)) != CB_ERR)
                        ok = TRUE;
                }
                break;
            }
        }
        if (!ok)
            SendDlgItemMessageW(Dlg, IDC_LANGUAGE, CB_SETCURSEL, 0, 0);
    }

    return TRUE;
}

// CPasswordDialog

INT_PTR WINAPI PasswordDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CPasswordDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CPasswordDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_PASSWORD, [dlg](unsigned command) {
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

INT_PTR CPasswordDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CPasswordDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_PASSWORD),
                          Parent, PasswordDlgProc, (LPARAM)this);
}

INT_PTR CPasswordDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CPasswordDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;
        case IDC_SKIP:
            EndDialog(Dlg, IDC_SKIP);
            return TRUE;
        case IDC_SKIPALL:
            EndDialog(Dlg, IDC_SKIPALL);
            return TRUE;
        }
        break;

    case WM_DESTROY:
        SubClassStatic(IDC_FILE, false);
        return TRUE;
    }
    return FALSE;
}

BOOL CPasswordDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CPasswordDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    Lock = LoadIcon(DLLInstance, MAKEINTRESOURCE(IDI_LOCK));
    if (Lock)
        SendDlgItemMessage(Dlg, IDC_LOCK, STM_SETIMAGE, (WPARAM)IMAGE_ICON, (LPARAM)Lock);
    SubClassStatic(IDC_FILE, true);
    SetDlgItemTextW(Dlg, IDC_FILE, File);
    SendDlgItemMessage(Dlg, IDC_PASSWORD, EM_SETLIMITTEXT, MAX_PASSWORD - 1, 0);
    CenterDlgToParent();
    return TRUE;
}

BOOL CPasswordDialog::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CPasswordDialog::OnOK(0x%X, 0x%X, )", wNotifyCode, wID);
    std::string staged;
    if (!ReadDlgItemZipLegacyTextExact(Dlg, IDC_PASSWORD, staged) ||
        staged.size() + 1 > MAX_PASSWORD)
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_PWDTOOLONG).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    std::memcpy(Password, staged.c_str(), staged.size() + 1);
    EndDialog(Dlg, IDOK);
    return TRUE;
}

INT_PTR PasswordDialog(HWND parent, const wchar_t* file, char* password)
{
    CALL_STACK_MESSAGE2("PasswordDialog(, %ls, )", file);
    CPasswordDialog dlg(parent, file, password);
    HWND mainWnd = SalamanderGeneral->GetWndToFlash(parent);
    INT_PTR ret = dlg.Proceed();
    if (mainWnd != NULL)
        FlashWindow(mainWnd, FALSE);
    return ret;
}

//CLowDiskSpaceDialog

INT_PTR WINAPI LowDiskSpaceDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CLowDiskSpaceDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CLowDiskSpaceDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_LOWFREESPACE, [dlg](unsigned command) {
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

INT_PTR CLowDiskSpaceDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CLowDiskSpaceDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_LOWFREESPACE),
                          Parent, LowDiskSpaceDlgProc, (LPARAM)this);
}

INT_PTR CLowDiskSpaceDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CLowDiskSpaceDialog::DialogProc(0x%X, 0x%IX, 0x%IX)",
                        uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_IGNORE:
            EndDialog(Dlg, IDC_IGNORE);
            return TRUE;

        case IDC_ALL:
            EndDialog(Dlg, IDC_ALL);
            return TRUE;

        case IDC_RETRY:
            EndDialog(Dlg, IDC_RETRY);
            return TRUE;

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;
        }
        break;

    case WM_DESTROY:
        SubClassStatic(IDC_FILE, false);
        return TRUE;
    }
    return FALSE;
}

BOOL CLowDiskSpaceDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CLowDiskSpaceDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    wchar_t buf[32];

    if (Flags & LSD_NOIGNORE)
    {
        EnableWindow(GetDlgItem(Dlg, IDC_IGNORE), FALSE);
        EnableWindow(GetDlgItem(Dlg, IDC_ALL), FALSE);
    }
    SubClassStatic(IDC_PATH, true);
    SendDlgItemMessage(Dlg, IDC_TEXT, WM_SETTEXT, 0, (LPARAM)Text);
    SendDlgItemMessage(Dlg, IDC_PATH, WM_SETTEXT, 0, (LPARAM)Path);
    FormatNumber(FreeSpace, buf, LangStr(IDS_BYTES).c_str());
    SendDlgItemMessage(Dlg, IDC_FREESPACE, WM_SETTEXT, 0, (LPARAM)buf);
    if (VolumeSize != -1)
    {
        FormatNumber(VolumeSize, buf, LangStr(IDS_BYTES).c_str());
    }
    else
    {
        lstrcpyW(buf, LangStr(IDS_AUTO).c_str());
    }
    SendDlgItemMessage(Dlg, IDC_VOLUMESIZE, WM_SETTEXT, 0, (LPARAM)buf);
    CenterDlgToParent();
    return TRUE;
}

INT_PTR LowDiskSpaceDialog(HWND parent, const wchar_t* text, const wchar_t* path,
                           __INT64 freeSpace, __INT64 volumeSize, int flags)
{
    CALL_STACK_MESSAGE6("LowDiskSpaceDialog(, %ls, %ls, 0x%I64X, 0x%I64X, %d)", text,
                        path, freeSpace, volumeSize, flags);
    CLowDiskSpaceDialog dlg(parent, text, path, freeSpace, volumeSize, flags);
    HWND mainWnd = SalamanderGeneral->GetWndToFlash(parent);
    INT_PTR ret = dlg.Proceed();
    if (mainWnd != NULL)
        FlashWindow(mainWnd, FALSE);
    return ret;
}

//CChangeDiskDialog

INT_PTR WINAPI ChangeDiskDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CChangeDiskDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CChangeDiskDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_CHANGEDISK, [dlg](unsigned command) {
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

INT_PTR CChangeDiskDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CChangeDiskDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_CHANGEDISK),
                          Parent, ChangeDiskDlgProc, (LPARAM)this);
}

INT_PTR CChangeDiskDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CChangeDiskDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            EndDialog(Dlg, IDOK);
            return TRUE;

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

BOOL CChangeDiskDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    SendDlgItemMessage(Dlg, IDC_CHDISKTEXT, WM_SETTEXT, 0, (LPARAM)Text);
    CenterDlgToParent();
    return TRUE;
}

INT_PTR ChangeDiskDialog(HWND parent, const wchar_t* text)
{
    CALL_STACK_MESSAGE2("ChangeDiskDialog(, %ls)", text);
    CChangeDiskDialog dlg(parent, text);
    HWND mainWnd = SalamanderGeneral->GetWndToFlash(parent);
    INT_PTR ret = dlg.Proceed();
    if (mainWnd != NULL)
        FlashWindow(mainWnd, FALSE);
    return ret;
}

//CChangeDiskDialog2

INT_PTR WINAPI ChangeDiskDlgProc2(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CChangeDiskDialog2*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CChangeDiskDialog2*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_CHANGEDISK2, [dlg](unsigned command) {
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

INT_PTR CChangeDiskDialog2::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CChangeDiskDialog2::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_CHANGEDISK2),
                          Parent, ChangeDiskDlgProc2, (LPARAM)this);
}

INT_PTR CChangeDiskDialog2::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CChangeDiskDialog2::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_BROWSE:
            return OnBrowse(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

BOOL CChangeDiskDialog2::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog2::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    //char buf[128];

    //sprintf(buf, LangStr(IDS_CHDISKTEXT2), VolumeNumber);
    //SendDlgItemMessage(Dlg, IDC_CHDISKTEXT, WM_SETTEXT, 0, (LPARAM) Text);
    SendDlgItemMessage(Dlg, IDC_FILENAME, EM_SETLIMITTEXT, 0, 0);
    SetDlgItemTextW(Dlg, IDC_FILENAME, FileName.c_str());

    CenterDlgToParent();
    return TRUE;
}

BOOL CChangeDiskDialog2::OnBrowse(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog2::OnBrowse(0x%X, 0x%X, )",
                        wNotifyCode, wID);
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));

    ofn.lStructSize = sizeof(OPENFILENAME);
    ofn.hwndOwner = Dlg;
    ofn.hInstance = 0;
    ofn.lpstrCustomFilter = NULL;
    ofn.nMaxCustFilter = 0;
    ofn.nFilterIndex = 1;
    ofn.lpstrFileTitle = NULL;
    ofn.nMaxFileTitle = 0;
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    ofn.nFileOffset = 0;
    ofn.nFileExtension = 0;
    ofn.lCustData = 0;
    ofn.lpfnHook = NULL;
    ofn.lpTemplateName = NULL;

    std::wstring filterW = LangStr(IDS_ZIPARCHIVES).c_str();
    filterW.push_back(L'\0');
    filterW += LangStr(IDS_ZIPARCHIVESEXTS).c_str();
    filterW.push_back(L'\0');
    filterW += LangStr(IDS_ALLFILES).c_str();
    filterW.push_back(L'\0');
    filterW += L"*.*";
    filterW.push_back(L'\0');
    filterW.push_back(L'\0');
    ofn.lpstrFilter = filterW.c_str();
    ofn.lpstrFile = NULL;
    ofn.nMaxFile = 0;
    ofn.lpstrInitialDir = NULL;
    const std::wstring titleW = LangStr(IDS_BROWSEARCHIVETITLE).c_str();
    ofn.lpstrTitle = titleW.c_str();
    const std::wstring defExtW = L"zip";
    ofn.lpstrDefExt = defExtW.c_str();

    std::vector<std::wstring> selectedFiles{SPLGetDlgItemTextOwned(Dlg, IDC_FILENAME)};
    const bool selected = SPLSafeGetOpenFileNamesOwned(SalamanderGeneral, &ofn, selectedFiles) && !selectedFiles.empty();
    if (!NamedActions.Continuation()) return TRUE;
    if (selected)
    {
        SetDlgItemTextW(Dlg, IDC_FILENAME, selectedFiles[0].c_str());
    }
    /*
  else
  {
    DWORD err = CommDlgExtendedError();
  }
  */
    return TRUE;
}

BOOL CChangeDiskDialog2::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog2::OnOK(0x%X, 0x%X, )", wNotifyCode, wID);
    SalamanderGeneral->SalUpdateDefaultDir(TRUE);
    int err;
    std::wstring fileNameW = SPLGetDlgItemTextOwned(Dlg, IDC_FILENAME);
    BOOL gotFullName = SPLSalGetFullNameOwned(SalamanderGeneral, fileNameW, &err,
                                              CurrentPath.c_str());
    if (gotFullName)
        FileName = std::move(fileNameW);
    if (!gotFullName)
    {
        std::wstring errorText;
        SPLGetGFNErrorTextOwned(SalamanderGeneral, err, errorText);
        SalamanderGeneral->SalMessageBox(Dlg, errorText.c_str(),
                                         LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONERROR);
        return TRUE;
    }

    DWORD attr = SalamanderGeneral->SalGetFileAttributes(FileName.c_str());
    if (attr == 0xFFFFFFFF || (attr & FILE_ATTRIBUTE_DIRECTORY))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_NOTFOUND).c_str(),
                                         LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONERROR);
        SetDlgItemTextW(Dlg, IDC_FILENAME, FileName.c_str());
        return TRUE;
    }

    EndDialog(Dlg, IDOK);
    return TRUE;
}

INT_PTR ChangeDiskDialog2(HWND parent, std::wstring& fileName)
{
    CALL_STACK_MESSAGE1("ChangeDiskDialog2(, )");
    CChangeDiskDialog2 dlg(parent, fileName);
    HWND mainWnd = SalamanderGeneral->GetWndToFlash(parent);
    INT_PTR ret = dlg.Proceed();
    if (mainWnd != NULL)
        FlashWindow(mainWnd, FALSE);
    return ret;
}

//CChangeDiskDialog3

INT_PTR WINAPI ChangeDiskDlgProc3(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CChangeDiskDialog3*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CChangeDiskDialog3*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_CHANGEDISK3, [dlg](unsigned command) {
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

INT_PTR CChangeDiskDialog3::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CChangeDiskDialog3::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_CHANGEDISK3),
                          Parent, ChangeDiskDlgProc3, (LPARAM)this);
}

INT_PTR CChangeDiskDialog3::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CChangeDiskDialog3::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_SEQNAME:
            return OnSeqNames(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDC_WINZIP:
            return OnWinZip(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDC_BROWSE:
            return OnBrowse(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

BOOL CChangeDiskDialog3::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog3::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    // W buffer. Note WM_SETTEXT below: SendDlgItemMessage is wchar_t-generic,
    // so under UNICODE it was already SendDlgItemMessageW and this narrow buffer was being
    // read as UTF-16 - a live mojibake bug, not just a width mismatch.
    wchar_t buf[128];
    swprintf_s(buf, LangStr(IDS_CHDISKTEXT2).c_str(), VolumeNumber);
    SendDlgItemMessage(Dlg, IDC_CHDISKTEXT, WM_SETTEXT, 0, (LPARAM)buf);
    SendDlgItemMessage(Dlg, IDC_FILENAME, EM_SETLIMITTEXT, 0, 0);
    if (*Flags & CHD_SEQNAMES)
    {
        SendDlgItemMessage(Dlg, IDC_SEQNAME, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
        const std::wstring numbered = RenumberZipVolumeName(VolumeNumber, OldName.c_str(), Last,
                                                            (*Flags & CHD_WINZIP) != 0);
        SetDlgItemTextW(Dlg, IDC_FILENAME, numbered.c_str());
    }
    else
    {
        SetDlgItemTextW(Dlg, IDC_FILENAME, OldName.c_str());
        EnableWindow(GetDlgItem(Dlg, IDC_WINZIP), FALSE);
    }
    if (*Flags & CHD_WINZIP)
        SendDlgItemMessage(Dlg, IDC_WINZIP, BM_SETCHECK, (WPARAM)BST_CHECKED, 0);
    if (!(*Flags & CHD_FIRST))
    {
        EnableWindow(GetDlgItem(Dlg, IDC_SEQNAME), FALSE);
    }
    CenterDlgToParent();
    return TRUE;
}

BOOL CChangeDiskDialog3::OnSeqNames(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog3::OnSeqNames(0x%X, 0x%X, )",
                        wNotifyCode, wID);
    if (SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        const std::wstring currentName = SPLGetDlgItemTextOwned(Dlg, IDC_FILENAME);
        *Flags |= CHD_SEQNAMES;
        const std::wstring numbered = RenumberZipVolumeName(VolumeNumber, currentName.c_str(), Last,
                                                            (*Flags & CHD_WINZIP) != 0);
        SetDlgItemTextW(Dlg, IDC_FILENAME, numbered.c_str());
        EnableWindow(GetDlgItem(Dlg, IDC_WINZIP), TRUE);
    }
    else
    {
        *Flags &= ~CHD_SEQNAMES;
        SetDlgItemTextW(Dlg, IDC_FILENAME, OldName.c_str());
        EnableWindow(GetDlgItem(Dlg, IDC_WINZIP), FALSE);
    }
    return TRUE;
}

BOOL CChangeDiskDialog3::OnWinZip(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog3::OnWinZip(0x%X, 0x%X, )",
                        wNotifyCode, wID);
    if (SendDlgItemMessage(Dlg, IDC_SEQNAME, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        if (SendDlgItemMessage(Dlg, wID, BM_GETCHECK, 0, 0) == BST_CHECKED)
            *Flags |= CHD_WINZIP;
        else
            *Flags &= ~CHD_WINZIP;
        const std::wstring numbered = RenumberZipVolumeName(VolumeNumber, OldName.c_str(), Last,
                                                            (*Flags & CHD_WINZIP) != 0);
        SetDlgItemTextW(Dlg, IDC_FILENAME, numbered.c_str());
    }
    return TRUE;
}

BOOL CChangeDiskDialog3::OnBrowse(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog3::OnBrowse(0x%X, 0x%X, )",
                        wNotifyCode, wID);
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));

    ofn.lStructSize = sizeof(OPENFILENAME);
    ofn.hwndOwner = Dlg;
    ofn.hInstance = 0;
    ofn.lpstrCustomFilter = NULL;
    ofn.nMaxCustFilter = 0;
    ofn.nFilterIndex = 1;
    ofn.lpstrFileTitle = NULL;
    ofn.nMaxFileTitle = 0;
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    ofn.nFileOffset = 0;
    ofn.nFileExtension = 0;
    ofn.lCustData = 0;
    ofn.lpfnHook = NULL;
    ofn.lpTemplateName = NULL;

    std::wstring filterW = LangStr(IDS_ZIPARCHIVES).c_str();
    filterW.push_back(L'\0');
    filterW += LangStr(IDS_ZIPARCHIVESEXTS).c_str();
    filterW.push_back(L'\0');
    filterW += LangStr(IDS_ALLFILES).c_str();
    filterW.push_back(L'\0');
    filterW += L"*.*";
    filterW.push_back(L'\0');
    filterW.push_back(L'\0');
    ofn.lpstrFilter = filterW.c_str();
    ofn.lpstrFile = NULL;
    ofn.nMaxFile = 0;
    ofn.lpstrInitialDir = NULL;
    const std::wstring titleW = LangStr(IDS_BROWSEARCHIVETITLE).c_str();
    ofn.lpstrTitle = titleW.c_str();
    const std::wstring defExtW = L"zip";
    ofn.lpstrDefExt = defExtW.c_str();

    std::vector<std::wstring> selectedFiles{SPLGetDlgItemTextOwned(Dlg, IDC_FILENAME)};
    const bool selected = SPLSafeGetOpenFileNamesOwned(SalamanderGeneral, &ofn, selectedFiles) && !selectedFiles.empty();
    if (!NamedActions.Continuation()) return TRUE;
    if (selected)
    {
        SetDlgItemTextW(Dlg, IDC_FILENAME, selectedFiles[0].c_str());
    }
    /*
  else
  {
    DWORD err = CommDlgExtendedError();
  }
  */
    return TRUE;
}

BOOL CChangeDiskDialog3::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CChangeDiskDialog3::OnOK(0x%X, 0x%X, )", wNotifyCode, wID);
    SalamanderGeneral->SalUpdateDefaultDir(TRUE);
    int err;
    std::wstring oldNameW = SPLGetDlgItemTextOwned(Dlg, IDC_FILENAME);
    BOOL gotFullName = SPLSalGetFullNameOwned(SalamanderGeneral, oldNameW, &err,
                                              CurrentPath.c_str());
    if (gotFullName)
        OldName = std::move(oldNameW);
    if (!gotFullName)
    {
        std::wstring errorText;
        SPLGetGFNErrorTextOwned(SalamanderGeneral, err, errorText);
        SalamanderGeneral->SalMessageBox(Dlg, errorText.c_str(),
                                         LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONERROR);
        return TRUE;
    }

    DWORD attr = SalamanderGeneral->SalGetFileAttributes(OldName.c_str());
    if (attr == 0xFFFFFFFF || (attr & FILE_ATTRIBUTE_DIRECTORY))
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_NOTFOUND).c_str(),
                                         LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONERROR);
        SetDlgItemTextW(Dlg, IDC_FILENAME, OldName.c_str());
        return TRUE;
    }

    if (SendDlgItemMessage(Dlg, IDC_PROCEEDALL, BM_GETCHECK, 0, 0) == BST_CHECKED)
    {
        *Flags |= CHD_ALL;
    }
    else
    {
        *Flags &= ~CHD_ALL;
    }

    EndDialog(Dlg, IDOK);
    return TRUE;
}

INT_PTR ChangeDiskDialog3(HWND parent, int volNum, bool last, std::wstring& fileName,
                          unsigned* flags)
{
    CALL_STACK_MESSAGE2("ChangeDiskDialog3(, %d, , )", volNum);
    CChangeDiskDialog3 dlg(parent, volNum, last, fileName, flags);
    HWND mainWnd = SalamanderGeneral->GetWndToFlash(parent);
    INT_PTR ret = dlg.Proceed();
    if (mainWnd != NULL)
        FlashWindow(mainWnd, FALSE);
    return ret;
}

//COverwriteDialog

INT_PTR WINAPI OverwriteDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<COverwriteDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<COverwriteDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_OVERWRITE, [dlg](unsigned command) {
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

INT_PTR COverwriteDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("COverwriteDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_OVERWRITE),
                          Parent, OverwriteDlgProc, (LPARAM)this);
}

INT_PTR COverwriteDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("COverwriteDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_YES:
            EndDialog(Dlg, IDC_YES);
            return TRUE;

        case IDC_ALL:
            EndDialog(Dlg, IDC_ALL);
            return TRUE;

        case IDC_RETRY:
            EndDialog(Dlg, IDC_RETRY);
            return TRUE;

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;
        }
        break;

    case WM_DESTROY:
        SubClassStatic(IDC_FILE, false);
        return TRUE;
    }
    return FALSE;
}

BOOL COverwriteDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("COverwriteDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    SubClassStatic(IDC_FILE, true);
    SetDlgItemTextW(Dlg, IDC_FILE, File);
    SetDlgItemTextW(Dlg, IDC_FILEATTR, Attr);
    CenterDlgToParent();
    return TRUE;
}

INT_PTR OverwriteDialog(HWND parent, const wchar_t* file, const wchar_t* attr)
{
    CALL_STACK_MESSAGE3("OverwriteDialog(, %ls, %ls)", file, attr);
    COverwriteDialog dlg(parent, file, attr);
    HWND mainWnd = SalamanderGeneral->GetWndToFlash(parent);
    INT_PTR ret = dlg.Proceed();
    if (mainWnd != NULL)
        FlashWindow(mainWnd, FALSE);
    return ret;
}

//COverwriteDialog2

INT_PTR WINAPI OverwriteDlgProc2(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<COverwriteDialog2*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<COverwriteDialog2*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_OVERWRITE2, [dlg](unsigned command) {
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

INT_PTR COverwriteDialog2::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("COverwriteDialog2::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_OVERWRITE2),
                          Parent, OverwriteDlgProc2, (LPARAM)this);
}

INT_PTR COverwriteDialog2::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("COverwriteDialog2::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_YES:
            EndDialog(Dlg, IDC_YES);
            return TRUE;

        case IDC_NO_:
            EndDialog(Dlg, IDC_NO_);
            return TRUE;

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;
        }
        break;
    case WM_DESTROY:
        SubClassStatic(IDC_FILE, false);
        return TRUE;
    }
    return FALSE;
}

BOOL COverwriteDialog2::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("COverwriteDialog2::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    SubClassStatic(IDC_FILE, true);
    SetDlgItemTextW(Dlg, IDC_FILE, File);
    SetDlgItemTextW(Dlg, IDC_FILEATTR, Attr);
    CenterDlgToParent();
    return TRUE;
}

INT_PTR OverwriteDialog2(HWND parent, const wchar_t* file, const wchar_t* attr)
{
    CALL_STACK_MESSAGE3("OverwriteDialog2(, %ls, %ls)", file, attr);
    COverwriteDialog2 dlg(parent, file, attr);
    HWND mainWnd = SalamanderGeneral->GetWndToFlash(parent);
    INT_PTR ret = dlg.Proceed();
    if (mainWnd != NULL)
        FlashWindow(mainWnd, FALSE);
    return ret;
}

//******************************************************************************
//
// CRenFavDialog
//

INT_PTR WINAPI RenFavDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CRenFavDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CRenFavDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_RENAMEFAVSET, [dlg](unsigned command) {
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

INT_PTR CRenFavDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CRenFavDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_RENAMEFAVSET),
                          Parent, RenFavDlgProc, (LPARAM)this);
}

INT_PTR
CRenFavDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CRenFavDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

BOOL CRenFavDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CRenFavDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    SetDlgItemZipLegacyText(Dlg, IDC_NAME, Name);
    SendDlgItemMessage(Dlg, IDC_NAME, EM_SETLIMITTEXT, MAX_FAVNAME - 1, 0);
    if (Rename)
        SetWindowTextW(Dlg, LangStr(IDS_RENAMEFAVSET).c_str());
    CenterDlgToParent();
    return TRUE;
}

void ShowZipTextInputError(HWND owner, const Win32TextConversionResult& result, size_t byteLimit)
{
    const int id = result.Succeeded() ? IDS_ZIP_TEXT_LENGTH :
        result.Error == Win32TextConversionError::OutOfMemory ? IDS_LOWMEM :
        result.Error == Win32TextConversionError::UnrepresentableCharacter || result.Error == Win32TextConversionError::InvalidInput ? IDS_ZIP_TEXT_ENCODING : IDS_ZIP_TEXT_READ;
    const auto text = result.Succeeded() ? SPLFormatStringOwned(LoadStrW(id).c_str(), static_cast<unsigned>(byteLimit)) : LoadStrW(id);
    SalamanderGeneral->SalMessageBox(owner, text.c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
}

BOOL CRenFavDialog::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CRenFavDialog::OnOK(0x%X, 0x%X, )", wNotifyCode, wID);
    std::string staged;
    const auto read = ReadDlgItemZipLegacyTextResult(Dlg, IDC_NAME, staged);
    if (!read.Succeeded() ||
        staged.size() + 1 > MAX_FAVNAME)
    {
        ShowZipTextInputError(Dlg, read, MAX_FAVNAME - 1);
        return TRUE;
    }
    char* buf = TrimTralingSpaces(staged.data());
    if (lstrlenA(buf) == 0)
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_NONTEXT).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    const auto favorites = sally::zip_actions::Favorites().Read();
    for (const auto& favorite : favorites->Values)
    {
        if (!EditedIdentity.empty() && favorite.Identity == EditedIdentity)
            continue;
        if (CompareMenuItems(buf, const_cast<char*>(favorite.Value.Name)) == 0)
        {
            SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_USEDNAME).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
            return TRUE;
        }
    }
    std::memcpy(Name, buf, strlen(buf) + 1);
    EndDialog(Dlg, IDOK);
    return TRUE;
}

//******************************************************************************
//
// CCreateSFXDialog
//

INT_PTR WINAPI CreateSFXDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    auto dlg = reinterpret_cast<CCreateSFXDialog*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (uMsg == WM_INITDIALOG)
    {
        dlg = reinterpret_cast<CCreateSFXDialog*>(lParam);
        if (!dlg || !dlg->Admission) return FALSE;
        dlg->Dlg = hDlg;
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(dlg));
        SalamanderGUI->ArrangeHorizontalLines(hDlg);
        const auto result = dlg->DialogProc(uMsg, wParam, lParam);
        if (IsWindow(hDlg) && !dlg->InitializeActions(IDD_CREATESFX, [dlg](unsigned command) {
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

INT_PTR CCreateSFXDialog::Proceed()
{
    if (!Admission) return IDCANCEL;
    CALL_STACK_MESSAGE1("CCreateSFXDialog::Proceed()");
    return DialogBoxParam(HLanguage, MAKEINTRESOURCE(IDD_CREATESFX),
                          Parent, CreateSFXDlgProc, (LPARAM)this);
}

INT_PTR
CCreateSFXDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CCreateSFXDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                        wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        return OnInit(wParam, lParam);
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            return OnOK(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDCANCEL:
            EndDialog(Dlg, IDCANCEL);
            return TRUE;

        case IDC_ADVANCED:
            return OnAdvanced(HIWORD(wParam), LOWORD(wParam), (HWND)lParam);

        case IDHELP:
            SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_CREATESFX, FALSE);
            return TRUE;
        }
        break;

    case WM_HELP:
        SalamanderGeneral->OpenHtmlHelp(Dlg, HHCDisplayContext, IDD_CREATESFX, FALSE);
        return TRUE;
    }
    return FALSE;
}

BOOL CCreateSFXDialog::OnInit(WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE3("CCreateSFXDialog::OnInit(0x%IX, 0x%IX)", wParam, lParam);
    SetDlgItemTextW(Dlg, IDC_ARCHIVE, ZipName.c_str());
    SendDlgItemMessage(Dlg, IDC_ARCHIVE, EM_SETLIMITTEXT, 0, 0);
    SetDlgItemTextW(Dlg, IDC_NEWARCHIVE, ExeName.c_str());
    SendDlgItemMessage(Dlg, IDC_NEWARCHIVE, EM_SETLIMITTEXT, 0, 0);

    if (!PackObject)
    {
        EnableWindow(GetDlgItem(Dlg, IDC_ADVANCED), FALSE);
        SetWindowTextW(GetDlgItem(Dlg, IDC_SOURCE), LangStr(IDS_SOURCEHEADING).c_str());
        SetWindowTextW(GetDlgItem(Dlg, IDC_TARGET), LangStr(IDS_TARGETHEADING).c_str());
    }

    CenterDlgToParent();
    return TRUE;
}

BOOL CCreateSFXDialog::OnOK(WORD wNotifyCode, WORD wID, HWND hwndCtl)
{
    CALL_STACK_MESSAGE3("CCreateSFXDialog::OnOK(0x%X, 0x%X, )", wNotifyCode, wID);
    std::wstring archive = SPLGetDlgItemTextOwned(Dlg, IDC_ARCHIVE);
    if (archive.empty())
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(IDS_NOARCHIVETYPED).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    std::wstring newArchive = SPLGetDlgItemTextOwned(Dlg, IDC_NEWARCHIVE);
    if (newArchive.empty())
    {
        SalamanderGeneral->SalMessageBox(Dlg, LoadStrW(PackObject ? IDS_NOEXETYPED : IDS_NOARCHIVETYPED).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }

    for (auto* path : {&archive, &newArchive})
    {
        int error = GFN_INCOMLETEFILENAME;
        if (BaseDirectory.empty() || !SPLSalGetFullNameOwned(SalamanderGeneral, *path, &error, BaseDirectory.c_str()))
        {
            std::wstring text;
            SPLGetGFNErrorTextOwned(SalamanderGeneral, error, text);
            SalamanderGeneral->SalMessageBox(Dlg, text.c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK | MB_ICONERROR);
            return TRUE;
        }
    }
    ZipName = std::move(archive);
    ExeName = std::move(newArchive);
    EndDialog(Dlg, IDOK);
    return TRUE;
}

BOOL CCreateSFXDialog::OnAdvanced(WORD, WORD, HWND)
{
    auto staged = *PackOptions;
    staged.Icons = nullptr; staged.IconsCount = 0;
    auto reaction = PackObject->Config.ChangeLangReaction;
    CAdvancedSEDialog dialog(Dlg, PackObject, &staged, &reaction);
    const auto result = dialog.Proceed();
    const bool current = NamedActions.Continuation();
    if (current && result == IDOK) { PublishPackOptions(*PackOptions, staged); PackObject->Config.ChangeLangReaction = reaction; }
    if (staged.Icons) DestroyIcons(staged.Icons, staged.IconsCount);
    return TRUE;
}
