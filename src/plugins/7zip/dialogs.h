// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "command_actions.h"

//****************************************************************************
//
// CCommonDialog
//
// Dialog centered to the parent
//

class CCommonDialog : public CDialog
{
public:
    sally::archive_actions::Call ActionCall;
    INT_PTR Execute() { return ActionCall ? CDialog::Execute() : IDCANCEL; }
    CCommonDialog(HINSTANCE hInstance, int resID, HWND hParent, CObjectOrigin origin = ooStandard);
    CCommonDialog(HINSTANCE hInstance, int resID, int helpID, HWND hParent, CObjectOrigin origin = ooStandard);

protected:
    INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    virtual void NotifDlgJustCreated();
};

//****************************************************************************
//
// CCompressParamsDlg
//

class CCompressParamsDlg
{
private:
    int IDCfgCompressLevel;
    int IDCfgCompressMethod;
    int IDCfgDictSize;
    int IDCfgWordSize;
    int IDCfgSolidArchive;

public:
    CCompressParams* CompressParams;
    HWND HWindow;

    CCompressParamsDlg(CCompressParams* compressParams, int IDCfgCompressLevel, int IDCfgCompressMethod, int IDCfgDictSize,
                       int IDCfgWordSize, int IDCfgSolidArchive);
    virtual void Transfer(CTransferInfo& ti);

    INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

protected:
    void FillCompressLevelCombo();
    void FillCompressMethodCombo();
    void FillDictSizeCombo(int values[], int size);
    void FillWordSizeCombo(int values[], int size);

    void OnChangeMethod();
    void OnChangeLevel();
};

//****************************************************************************
//
// CConfigurationDialog
//

class CConfigurationDialog : public CCommonDialog
{
public:
    CCompressParamsDlg CompressParamsDlg;
    CConfig Cfg;

    CConfigurationDialog(HWND hParent);

    virtual void Transfer(CTransferInfo& ti);

protected:
    INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

//****************************************************************************
//
// CNewArchiveDialog
//

class CExtOptionsDialog : public CCommonDialog
{
private:
    sally::archive_actions::DialogActions NamedActions;
    std::wstring Archive;

    std::wstring Password;
    std::wstring ConfirmedPassword;
    BOOL NotAgain;
    BOOL Encrypt;

    // Owning, like Archive above. It was a raw non-owning pointer whose only
    // two callers fed it LangStr(...).c_str() - a temporary destroyed at the
    // end of that statement, long before Execute() ran and WM_INITDIALOG read
    // it, so the dialog caption came from freed memory.
    std::wstring Title;

    CCompressParamsDlg CompressParamsDlg;

public:
    CCompressParams CompressParams;

    CExtOptionsDialog(HWND hParent);
    virtual void Transfer(CTransferInfo& ti);
    BOOL CreateChilds();

    BOOL IsPasswordDefined() { return Encrypt; }
    const std::wstring& GetPassword() const { return Password; }
    void TakePassword(std::wstring& password) noexcept { password.swap(Password); }
    BOOL GetNotAgain() { return NotAgain; }
    void SetArchiveName(const wchar_t* archiveName) { Archive = archiveName != NULL ? archiveName : L""; }
    void SetTitle(const wchar_t* title) { Title = title != NULL ? title : L""; }

protected:
    INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

//****************************************************************************
//
// CEnterPasswordDialog
//

class CEnterPasswordDialog : public CCommonDialog
{
private:
    std::wstring Password;

public:
    CEnterPasswordDialog(HWND hParent);
    virtual void Transfer(CTransferInfo& ti);

    const std::wstring& GetPassword() const { return Password; }
    void TakePassword(std::wstring& password) noexcept { password.swap(Password); }

protected:
    INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};
