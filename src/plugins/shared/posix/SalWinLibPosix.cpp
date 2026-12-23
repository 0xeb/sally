// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "plugins/shared/arraylt.h"
#include "plugins/shared/winliblt.h"

const wchar_t* CWINDOW_CLASSNAME = L"SalWinLibPosix";
const wchar_t* CWINDOW_CLASSNAME2 = L"SalWinLibPosix2";

void SetWinLibStrings(LPCWSTR, LPCWSTR, LPCWSTR) {}
BOOL InitializeWinLib(LPCWSTR, HINSTANCE) { return TRUE; }
void ReleaseWinLib(HINSTANCE) {}
void SetupWinLibHelp(FWinLibLTHelpCallback) {}

void CTransferInfo::ReportTextNotStorable(int) {}
BOOL CTransferInfo::GetControl(HWND& ctrlHWnd, int, BOOL)
{
    ctrlHWnd = nullptr;
    return FALSE;
}
void CTransferInfo::EnsureControlIsFocused(int) {}
void CTransferInfo::EditLine(int, char*, DWORD, BOOL) {}
void CTransferInfo::EditLine(int, std::string&, BOOL) {}
void CTransferInfo::EditLine(int, std::wstring&, BOOL) {}
void CTransferInfo::EditLine(int, wchar_t*, DWORD, BOOL) {}
void CTransferInfo::RadioButton(int, int, int&) {}
void CTransferInfo::CheckBox(int, int&) {}
void CTransferInfo::EditLine(int, double&, const wchar_t*, BOOL) {}
void CTransferInfo::EditLine(int, int&, BOOL) {}

BOOL CDialog::ValidateData() { return TRUE; }
BOOL CDialog::TransferData(CTransferType) { return TRUE; }
INT_PTR CDialog::Execute() { return IDCANCEL; }
HWND CDialog::Create() { return nullptr; }
INT_PTR CALLBACK CDialog::CDialogProc(HWND, UINT, WPARAM, LPARAM) { return FALSE; }
INT_PTR CDialog::DialogProc(UINT, WPARAM, LPARAM) { return FALSE; }
