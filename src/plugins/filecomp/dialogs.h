// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "dialog_actions.h"

// ****************************************************************************
//
// CCompareFilesDialog
//

#define MAX_HISTORY_ENTRIES 20
extern std::vector<std::wstring> CBHistory;

void AddToHistory(const wchar_t* path);

class CCompareFilesDialog : public CCommonDialog
{
protected:
    std::wstring& Path1;
    std::wstring& Path2;
    BOOL& Succes;
    CCompareOptions* Options;
    CFilecompPathContext PathContext;
    WNDPROC OldEditProc1, OldEditProc2;
    sally::filecomp::DialogActions NamedActions;

public:
    CCompareFilesDialog(HWND parent, std::wstring& path1, std::wstring& path2,
                        BOOL& succes, CCompareOptions* options,
                        const CFilecompPathContext* pathContext = nullptr);
    virtual ~CCompareFilesDialog()
    {
        CompareDialogHistoryQueue.Remove(HWindow);
        MainWindowQueue.Remove(HWindow);
    }
    virtual void Validate(CTransferInfo& ti);
    virtual void Transfer(CTransferInfo& ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    static LRESULT CALLBACK DragDropEditProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
};

// ****************************************************************************
//
// CCommonPropSheetPage
//

class CCommonPropSheetPage : public CPropSheetPage
{
public:
    CCommonPropSheetPage(const wchar_t* title, HINSTANCE modul, int resID,
                         DWORD flags /* = PSP_USETITLE*/, HICON icon,
                         CObjectOrigin origin = ooStatic)
        : CPropSheetPage(title, modul, resID, flags, icon, origin) {}
    CCommonPropSheetPage(const wchar_t* title, HINSTANCE modul, int resID, UINT helpID,
                         DWORD flags /* = PSP_USETITLE*/, HICON icon,
                         CObjectOrigin origin = ooStatic)
        : CPropSheetPage(title, modul, resID, helpID, flags, icon, origin) {}

protected:
    virtual void NotifDlgJustCreated();
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
    virtual const wchar_t* ActionContext() const = 0;
    virtual sally::plugin_actions::ActionState::Fields ActionFields() const;
    virtual bool ActionAvailable(unsigned command) const { return true; }
    std::unique_ptr<sally::filecomp::DialogActions> NamedActions;
};

// ****************************************************************************
//
// CPropPageColors
//

struct CColorsCfgButton
{
    int TextID;         // button label identifier
    int ColorLineNumFG; // index of the FG color for the first button or -1 (FG cannot be configured)
    int ColorLineNumBK; // index of the BG color for the first button or -1 (the button will not be visible)
    int ColorTextFG;    // index of the FG color for the second button or -1 (FG cannot be configured)
    int ColorTextBK;    // index of the BG color for the second button or -1 (the button will not be visible)
};

struct CColorsCfgItem
{
    int TextID;       // item label identifier
    int ButtonsCount; // number of buttons used
    CColorsCfgButton* Buttons;
};

#define CD_NUMBER_OF_ITEMS 3

#define LINENUM_COLOR_BTN 0
#define TEXT_COLOR_BTN 1

// class CColorArrowButton;
class CPreviewWindow;
class CPropPageGeneral;

class CPropPageColors : public CCommonPropSheetPage
{
protected:
    SALCOLOR* Colors;
    SALCOLOR TempColors[NUMBER_OF_COLORS];
    CGUIColorArrowButtonAbstract* ColorButtons[4][2];
    CPreviewWindow* Preview1;
    CPreviewWindow* Preview2;
    HPALETTE HPalette;
    DWORD* ChangeFlag;
    CPropPageGeneral* PageGeneral;

public:
    CPropPageColors(SALCOLOR* colors, DWORD* changeFlag, CPropPageGeneral* pageGeneral);
    virtual ~CPropPageColors();
    void ItemChanged(int i);
    void UpdateColors(int i);
    void ChooseColor(int item, int colorFG, int colorBK, const RECT* btnRect);
    void Transfer(CTransferInfo& ti);

protected:
    const wchar_t* ActionContext() const override { return L"configuration.colors"; }
    sally::plugin_actions::ActionState::Fields ActionFields() const override;
    bool ActionAvailable(unsigned command) const override;
    void ApplyColor(unsigned command);
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

// ****************************************************************************
//
// CPreviewWindow
//

class CPreviewWindow : public CWindow
{
protected:
    SALCOLOR* Colors;
    HFONT HFont;
    LONG FontHeight;
    LONG FontWidth;
    int Side; // 0 ... left, 1 ... right
    HPEN HLineNumBorderPen;
    HPEN HBorderPen;
    HPALETTE& HPalette;

public:
    CPreviewWindow(HWND hDlg, int ctrlID, SALCOLOR* colors, int side, HPALETTE& hPalette,
                   CObjectOrigin origin = ooAllocated);
    ~CPreviewWindow();
    void ColorsChanged();
    void RePaint();
    void SetFont(LOGFONT* font);

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

//****************************************************************************
//
// CButton
//

// class CButton : public CWindow
// {
//   protected:
//     BOOL         CheckBox;
//     BOOL         Checked;
//     BOOL         Highlighted;
//     BOOL         DefPushButton;
//     BOOL         Captured;
//     BOOL         Space;
//     RECT         ClientRect;
//     HBITMAP      HBitmap;
//     HBITMAP      HCopyBitmap;
//     int          CopyWidth;
//     int          CopyHeight;
//     HPEN         WndFramePen;
//     HPEN         BtnHilightPen;
//     HPEN         Btn3DLightPen;
//     HPEN         BtnShadowPen;
//
//   public:
//     CButton(HWND hDlg, int ctrlID, CObjectOrigin origin = ooAllocated, BOOL checkBox = FALSE);
//     ~CButton();
//     void ColorsChanged();
//     void RePaint();
//
//   protected:
//     void AllocateBitmap();
//     BOOL CreateCopyBitmap(HDC hMemoryDC, HBITMAP oldBitmap);
//     void NotifyParent(WORD notify);
//     virtual void PaintFace(HDC hdc, const RECT *rect) {}
//     virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
// };

//****************************************************************************
//
// CTextArrowButton
//
// plain text followed by an arrow - used to expand a menu
//

// class CTextArrowButton : public CButton
// {
//   public:
//     CTextArrowButton(HWND hDlg, int ctrlID, CObjectOrigin origin = ooAllocated);
//
//   protected:
//     virtual void PaintFace(HDC hdc, const RECT *rect);
// };

//****************************************************************************
//
// CColorArrowButton
//
// background with text followed by an arrow - used to expand a menu
//

// class CColorArrowButton : public CButton
// {
//   protected:
//     COLORREF TextColor;
//     COLORREF BkgndColor;
//     HPALETTE &HPalette;
//
//   public:
//     CColorArrowButton(HWND hDlg, int ctrlID, HPALETTE &hPalette, CObjectOrigin origin = ooAllocated);
//
//     void     SetColor(COLORREF textColor, COLORREF bkgndColor);
//     void     SetColor(COLORREF color);
//
//     void     SetTextColor(COLORREF textColor);
//     void     SetBkgndColor(COLORREF bkgndColor);
//
//     COLORREF GetTextColor() {return TextColor;}
//     COLORREF GetBkgndColor() {return BkgndColor;}
//
//   protected:
//     virtual void PaintFace(HDC hdc, const RECT *rect);
// };

// ****************************************************************************
//
// CAdvancedOptionsDialog
//

class CAdvancedOptionsDialog : public CCommonDialog
{
protected:
    CCompareOptions* InOutOptions;
    BOOL* SetDefault;
    CCompareOptions Options;
    sally::filecomp::DialogActions NamedActions;

public:
    CAdvancedOptionsDialog(HWND parent, CCompareOptions* options, BOOL* setDefault);
    virtual void Transfer(CTransferInfo& ti);

protected:
    void UpdateEncodingInfo();
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

// ****************************************************************************
//
// CPropPageDefaultOptions
//

class CPropPageDefaultOptions : public CCommonPropSheetPage
{
protected:
    CCompareOptions* InOutOptions;
    DWORD* ChangeFlag;
    CCompareOptions oldOptions; // Original values as when the dlg was created
    CCompareOptions Options;    // Encoding part gets changed while the dlg is open

public:
    CPropPageDefaultOptions(CCompareOptions* options, DWORD* changeFlag);
    virtual void Transfer(CTransferInfo& ti);

protected:
    void UpdateEncodingInfo();
    const wchar_t* ActionContext() const override { return L"configuration.defaults"; }
    sally::plugin_actions::ActionState::Fields ActionFields() const override;
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

// ****************************************************************************
//
// CPropPageGeneral
//

class CPropPageGeneral : public CCommonPropSheetPage
{
protected:
    CConfiguration* Configuration;
    LOGFONT LogFont;
    BOOL UseViewerFont;
    HFONT HFont;
    DWORD* ChangeFlag;

public:
    CPropPageGeneral(CConfiguration* configuration, DWORD* changeFlag);
    ~CPropPageGeneral();
    virtual void Transfer(CTransferInfo& ti);
    virtual void Validate(CTransferInfo& ti);
    void LoadControls(BOOL initCombo);
    LOGFONT* GetCurrentFont() { return &LogFont; }

protected:
    const wchar_t* ActionContext() const override { return L"configuration.general"; }
    sally::plugin_actions::ActionState::Fields ActionFields() const override;
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

// ****************************************************************************
//
// CConfigurationDialog
//

extern DWORD LastCfgPage;

class CConfigurationDialog : public CPropertyDialog
{
public:
    CConfigurationDialog(HWND parent, CConfiguration* configuration, SALCOLOR* colors,
                         CCompareOptions* options, DWORD* changeFlag);

public:
    CPropPageGeneral Page1;
    CPropPageColors Page2;
    CPropPageDefaultOptions Page3;

protected:
};

UINT_PTR CALLBACK ComDlgHookProc(HWND hdlg, UINT uiMsg, WPARAM wParam, LPARAM lParam);
