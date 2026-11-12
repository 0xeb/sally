// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

#define MNTS_ALL (MNTS_B | MNTS_I | MNTS_A)

#define MAX_HISTORY_ENTRIES 20

// for the FTP Search window
// notifies that one search thread has finished
#define WM_USER_SEARCH_FINISHED (WM_APP + 2)

// notifies the main window that it should refresh the list view
#define WM_USER_ADDFILE (WM_APP + 3)

#define WM_USER_BUTTONS (WM_APP + 4)

extern CSalamanderGeneralAbstract* SG;
extern HINSTANCE DLLInstance; //dll instance handle

extern BOOL MinBeepWhenDone;

extern std::vector<std::wstring> CopyOrMoveHistory;

extern int DialogWidth;
extern int DialogHeight;
extern BOOL Maximized;
extern int TypeDateColFW; // LO/HI-WORD: left/right panel: Type/Date column: FixedWidth
extern int TypeDateColW;  // LO/HI-WORD: left/right panel: Type/Date column: Width
extern int DataTimeColFW; // LO/HI-WORD: left/right panel: Data/Time column: FixedWidth
extern int DataTimeColW;  // LO/HI-WORD: left/right panel: Data/Time column: Width
extern int SizeColFW;     // LO/HI-WORD: left/right panel: Size column: FixedWidth
extern int SizeColW;      // LO/HI-WORD: left/right panel: Size column: Width

extern HFONT EnvFont;     // environment font (edit, toolbar, header, status)
extern int EnvFontHeight; // font height

BOOL InitDialogs();
void ReleaseDialogs();

void DialogStackPush(HWND hWindow);
void DialogStackPop();
HWND DialogStackPeek();
inline HWND GetParent()
{
    HWND ret = DialogStackPeek();
    return ret == (HWND)-1 ? SG->GetMsgBoxParent() : ret;
}

class CDialogStackAutoObject
{
public:
    CDialogStackAutoObject(HWND hWindow) { DialogStackPush(hWindow); }
    ~CDialogStackAutoObject() { DialogStackPop(); }
};

#define PARENT(wnd) CDialogStackAutoObject dsao(wnd);

class CTransferInfoEx;

void HistoryComboBox(CTransferInfoEx& ti, int id, std::wstring& text,
                     std::vector<std::wstring>& history);

class CTransferInfoEx : public CTransferInfo
{
public:
    CTransferInfoEx(HWND hDialog, CTransferType type) : CTransferInfo(hDialog, type) { ; }

    void EditLineW(int ctrlID, LPWSTR buffer, DWORD bufferSize, BOOL select = TRUE);
};

#include "command_actions.h"

class CDialogEx : public CDialog
{
protected:
    HWND CenterToHWnd;
    sally::plugin_actions::ActionCallGate::Lease ActionCall{sally::regedt_actions::Calls()};
    sally::plugin_actions::DialogActionWindow Commands;
    unsigned ForwardedAction = 0;
    virtual const wchar_t* ActionContext() const;
    void AppendEditSelections(sally::plugin_actions::ActionState::Fields& fields, std::initializer_list<unsigned> ids);
    virtual sally::plugin_actions::ActionState::Fields ActionSnapshot();
    virtual bool ActionAvailable(unsigned command);
    virtual SallyActionStatusV1 ExecuteAction(unsigned command);
    bool RouteAction(UINT message, WPARAM command);
    virtual void OnActionInput();
    static LRESULT CALLBACK ActionBoundaryInput(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    void InitializeActions();

public:
    CDialogEx(int resID, HWND parent, HWND centerToHWnd, CObjectOrigin origin = ooStandard) : CDialog(HLanguage, resID, parent, origin = ooStandard) { CenterToHWnd = centerToHWnd; }

    CDialogEx(int resID, int helpID, HWND parent, HWND centerToHWnd, CObjectOrigin origin = ooStandard) : CDialog(HLanguage, resID, helpID, parent, origin = ooStandard) { CenterToHWnd = centerToHWnd; }

    virtual BOOL ValidateData();
    virtual void Validate(CTransferInfoEx& /*ti*/) {}
    virtual BOOL TransferData(CTransferType type);
    virtual void Transfer(CTransferInfoEx& /*ti*/) {}

    INT_PTR Execute(); // modal dialog
    HWND Create();     // modeless dialog

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    virtual void NotifDlgJustCreated();
};

class CNewKeyDialog : public CDialogEx
{
protected:
    std::wstring& KeyName;
    const WCHAR* Text;
    const WCHAR* Title;
    BOOL* Direct;

public:
    CNewKeyDialog(HWND parent, std::wstring& keyName, BOOL* direct = NULL, const WCHAR* text = NULL, const WCHAR* title = NULL,
                  int resID = IDD_CREATEKEY)
        : CDialogEx(resID, parent, SG->GetMainWindowHWND()), KeyName(keyName)
    {
        Text = text;
        Title = title;
        Direct = direct;
    }

    virtual void Validate(CTransferInfoEx& ti);
    virtual void Transfer(CTransferInfoEx& ti);
};

class CNewValDialog : public CNewKeyDialog
{
protected:
    CValDlgType DlgType;
    DWORD* Type;

public:
    CNewValDialog(HWND parent, std::wstring& keyName, DWORD* type, BOOL* direct, int resID = IDD_NEWVALUE)
        : CNewKeyDialog(parent, keyName, direct, NULL, NULL, resID)
    {
        DlgType = vdtNewValDialog;
        Type = type;
    }

    virtual void Validate(CTransferInfoEx& ti);
    virtual void Transfer(CTransferInfoEx& ti);
};

class CEditValDialog : public CNewValDialog
{
protected:
    LPBYTE& Data;
    DWORD& Size;
    BOOL DefaultValue;
    DWORD Allocated;
    BOOL Hex;
    int EditWidth;
    int EditHeight;

public:
    CEditValDialog(HWND parent, std::wstring& keyName, DWORD* type, LPBYTE& data,
                   DWORD& size, BOOL defaultValue)
        : CNewValDialog(parent, keyName, type, NULL, IDD_EDITVAL), Data(data), Size(size)
    {
        DefaultValue = defaultValue;
        Allocated = Size;
        DlgType = vdtEditValDialog;
        Hex = TRUE;
    }

    virtual void Validate(CTransferInfoEx& ti);
    virtual void Transfer(CTransferInfoEx& ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

class CRawEditValDialog : public CNewValDialog
{
protected:
    LPBYTE& Data;
    DWORD& Size;
    BOOL DefaultValue;
    DWORD Allocated;
    std::wstring TempFile;
    std::wstring TempDir;
    BOOL Edit;

public:
    CRawEditValDialog(HWND parent, std::wstring& keyName, DWORD* type, LPBYTE& data,
                      DWORD& size, BOOL defaultValue)
        : CNewValDialog(parent, keyName, type, NULL, IDD_RAWEDITVAL), Data(data), Size(size)
    {
        DefaultValue = defaultValue;
        Allocated = Size;
        Edit = FALSE;
        DlgType = vdtRawEditValDialog;
    }

    BOOL ExportToTempFile();
    BOOL ImportFromTempFile();

    virtual void Transfer(CTransferInfoEx& ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

class CCopyOrMoveDialog : public CNewKeyDialog
{
protected:
public:
    CCopyOrMoveDialog(HWND parent, std::wstring& keyName, BOOL* direct, const WCHAR* text, const WCHAR* title)
        : CNewKeyDialog(parent, keyName, direct, text, title, IDD_COPY)
    {
        ;
    }

    virtual void Transfer(CTransferInfoEx& ti);
};

class CConfigDialog : public CDialogEx
{
protected:
    SallyActionStatusV1 ExecuteAction(unsigned command) override;
    void ShowActionMenu(unsigned button, unsigned base, MENU_TEMPLATE_ITEM* items);
public:
    CConfigDialog(HWND parent) : CDialogEx(IDD_CONFIG, parent, parent)
    {
        ;
    }

    virtual void Validate(CTransferInfoEx& ti);
    virtual void Transfer(CTransferInfoEx& ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

class CExportDialog : public CDialogEx
{
protected:
    SallyActionStatusV1 ExecuteAction(unsigned command) override;
    std::wstring& Path;
    std::wstring* File;
    BOOL* Direct;

public:
    CExportDialog(HWND parent, std::wstring& path, std::wstring* file, BOOL* direct)
        : CDialogEx(IDD_EXPORT, parent, SG->GetMainWindowHWND()), Path(path)
    {
        File = file;
        Direct = direct;
    }

    virtual void Validate(CTransferInfoEx& ti);
    virtual void Transfer(CTransferInfoEx& ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};
