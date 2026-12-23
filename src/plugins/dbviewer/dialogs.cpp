// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "plugindarkmode.h"

#include "data.h"
#include "renderer.h"
#include "dialogs.h"
#include "dbviewer.h"
#include "dbviewer.rh"
#include "dbviewer.rh2"
#include "lang\lang.rh"
#include "display_text.h"
#include "command_actions.h"

// from windowsx.h
#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))

#define ListView_SetItemTextW(hwndLV, i, iSubItem_, pszText_) \
    { \
        LV_ITEMW _ms_lvi; \
        _ms_lvi.iSubItem = iSubItem_; \
        _ms_lvi.pszText = pszText_; \
        SNDMSG((hwndLV), LVM_SETITEMTEXTW, (WPARAM)(i), (LPARAM)(LV_ITEM*)&_ms_lvi); \
    }

sally::dbviewer::FindHistoryEntries FindHistory;

namespace
{
std::atomic<std::uint64_t> PreferenceGeneration{1};
void AdvancePreferences() noexcept
{
    auto value = PreferenceGeneration.load();
    while (value != UINT64_MAX && !PreferenceGeneration.compare_exchange_weak(value, value + 1)) {}
}
}


//****************************************************************************
//
// HistoryComboBox
//

void HistoryComboBox(CTransferInfo& ti, int ctrlID, std::wstring& text,
                     sally::dbviewer::FindHistoryEntries& history)
{
    CALL_STACK_MESSAGE2("HistoryComboBox(, , %d, , )", ctrlID);
    HWND hwnd;
    if (ti.GetControl(hwnd, ctrlID))
    {
        if (ti.Type == ttDataToWindow)
        {
            SendMessageW(hwnd, CB_RESETCONTENT, 0, 0);
            SetWindowTextW(hwnd, text.c_str());
        }
        else
        {
            text = SPLGetWindowTextOwned(hwnd);
            SendMessageW(hwnd, CB_RESETCONTENT, 0, 0);
            SetWindowTextW(hwnd, text.c_str());

            // everything is OK, add it to the history
            if (ti.IsGood() && !text.empty())
            {
                if (!sally::dbviewer::RememberFindText(history, text))
                    TRACE_E("Low memory");
            }
        }

        for (const std::wstring& entry : history) // fill the combo box list
            if (!entry.empty())
                SendMessageW(hwnd, CB_ADDSTRING, 0, (LPARAM)entry.c_str());
            else
                break;
    }
}

//****************************************************************************
//
// CCommonDialog
//

CCommonDialog::CCommonDialog(HINSTANCE hInstance, int resID, HWND hParent)
    : CDialog(hInstance, resID, hParent)
{
}

CCommonDialog::CCommonDialog(HINSTANCE hInstance, int resID, int helpID, HWND hParent)
    : CDialog(hInstance, resID, helpID, hParent)
{
}

INT_PTR
CCommonDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    // Retire real draft input even for A -> B -> A. List-view focus notifications
    // are observed by value instead: dismissing a system menu restores focus.
    if (uMsg == WM_COMMAND)
    {
        const unsigned control = LOWORD(wParam), notification = HIWORD(wParam);
        if ((notification == BN_CLICKED && (control == IDC_CFG_SAVEPOSONCLOSE || control == IDC_CFG_SETBYMAINWINDOW)) ||
            (notification == EN_CHANGE && control == IDE_CFG_FONT)) NamedDialog.Invalidate();
    }
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // horizontally and vertically center the dialog relative to the parent
        if (Parent != NULL)
            SalGeneral->MultiMonCenterWindow(HWindow, Parent, TRUE);
        if (const auto context = ActionContext())
        {
            using Identity = sally::plugin_actions::DialogActionIdentity;
            NamedDialog.Initialize(sally::plugin_actions::GetConnection(), HWindow, context, LangStr(IDS_COMMAND_PALETTE).c_str(),
                CM_COMMAND_PALETTE,
                [](const wchar_t* scope, unsigned command) -> std::optional<Identity> {
                    const auto action = sally::dbviewer::DialogActionForCommand(scope, command);
                    return action ? std::optional<Identity>{{action->Id, action->Adapter, action->Command}} : std::nullopt;
                },
                [](const wchar_t* scope, std::uint64_t adapter) -> std::optional<Identity> {
                    const auto action = sally::dbviewer::DialogActionForAdapter(scope, adapter);
                    return action ? std::optional<Identity>{{action->Id, action->Adapter, action->Command}} : std::nullopt;
                },
                [this] { auto fields = ActionFields(); fields.push_back({0, PreferenceGeneration.load(), {}}); return fields; },
                [this](unsigned command) { return PreferenceGeneration.load() != UINT64_MAX && ActionAvailable(command); },
                [this](unsigned command) { return ExecuteAction(command); }, false,
                [this](HWND window, unsigned key, bool control, bool shift, bool alt) { return ExtraActionKey(window, key, control, shift, alt); });
        }
        break; // let DefDlgProc handle focus
    }
    case WM_DESTROY:
        NamedDialog.Close();
        break;
    }
    return CDialog::DialogProc(uMsg, wParam, lParam);
}

bool CCommonDialog::RouteDialogCommand(unsigned command)
{
    if (NamedDialog.Connected()) return NamedDialog.Route(command);
    // Older hosts retain the original native WM_COMMAND adapters. They do not
    // inherit another provider's visibility policy or the new binding service.
    const auto action = sally::dbviewer::DialogActionForCommand(ActionContext(), command);
    if (!action) return false;
    if (!NamedDialog.Busy() && command != CM_COMMAND_PALETTE && ActionAvailable(command)) ExecuteAction(command);
    return true;
}

void CCommonDialog::NotifDlgJustCreated()
{
    SalamanderGUI->ArrangeHorizontalLines(HWindow);
}

//****************************************************************************
//
// CGoToDialog
//

CGoToDialog::CGoToDialog(HWND hParent, int* record, int recordCount)
    : CCommonDialog(HLanguage, IDD_GOTO, hParent)
{
    pRecord = record;
    RecordCount = recordCount;
}

void CGoToDialog::Validate(CTransferInfo& ti)
{
    if (RecordCount <= 0)
        ti.ErrorOn(IDC_GOTO_RECORD);
}

void CGoToDialog::Transfer(CTransferInfo& ti)
{
    if (ti.Type == ttDataFromWindow)
    {
        Validate(ti);
        if (!ti.IsGood())
            return;
    }
    HWND hWnd;
    if (ti.GetControl(hWnd, IDC_GOTO_RECORD))
    {
        wchar_t buff[20];
        if (ti.Type == ttDataToWindow)
        {
            swprintf(buff, _countof(buff), L"%d", (*pRecord) + 1);
            SendMessage(hWnd, WM_SETTEXT, 0, (LPARAM)buff);
        }
        else
        {
            GetWindowText(hWnd, buff, SizeOf(buff));
            int val = _ttoi(buff) - 1;
            if (val < 0)
                val = 0;
            if (val >= RecordCount)
                val = RecordCount - 1;
            *pRecord = val;
        }
    }
}

INT_PTR
CGoToDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CGoToDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        EnableWindow(GetDlgItem(HWindow, IDOK), RecordCount > 0);
        SendDlgItemMessage(HWindow, IDC_GOTO_RECORD, EM_SETLIMITTEXT, 10, 0);
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//****************************************************************************
//
// CCSVOptionsDialog
//

// used to repeatedly overwrite a single allowed character
class COneCharEditLine : public CWindow
{
public:
    COneCharEditLine(HWND hDlg, int ctrlID) : CWindow(hDlg, ctrlID) {}

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        /*
      if (uMsg == WM_CHAR)
      {
        char buff[2];
        buff[0] = wParam;
        buff[1] = 0;
        SetWindowText(HWindow, buff);
        SendMessage(HWindow, EM_SETSEL, 0, 1);
        return 0;
      }
      */
        return CWindow::WindowProc(uMsg, wParam, lParam);
    }
};

CCSVOptionsDialog::CCSVOptionsDialog(HWND hParent, CCSVConfig* cfgCSV, CCSVConfig* defaultCfgCSV, CViewerWindow* sourceViewer)
    : CCommonDialog(HLanguage, IDD_CSV_CONFIG, IDD_CSV_CONFIG, hParent)
{
    CfgCSV = cfgCSV;
    DefaultCfgCSV = defaultCfgCSV;
    SourceViewer = sourceViewer;
    if (SourceViewer)
    {
        SourceViewer->ObserveActions();
        SourceOrigin = SourceViewer->NamedState.Capture();
    }
}

void CCSVOptionsDialog::MyTransfer(CTransferInfo& ti, CCSVConfig* cfg)
{
    CCSVConfig draft = *cfg;
    ti.RadioButton(IDC_CSV_AS_SEP, 0, draft.ValueSeparator);
    ti.RadioButton(IDC_CSV_TABULATOR, 1, draft.ValueSeparator);
    ti.RadioButton(IDC_CSV_SEMICOLON, 2, draft.ValueSeparator);
    ti.RadioButton(IDC_CSV_COMMA, 3, draft.ValueSeparator);
    ti.RadioButton(IDC_CSV_SPACE, 4, draft.ValueSeparator);
    ti.RadioButton(IDC_CSV_OTHER, 5, draft.ValueSeparator);

    ti.RadioButton(IDC_CSV_AS_TQ, 0, draft.TextQualifier);
    ti.RadioButton(IDC_CSV_DOUBLE, 1, draft.TextQualifier);
    ti.RadioButton(IDC_CSV_QUOTES, 2, draft.TextQualifier);
    ti.RadioButton(IDC_CSV_NONE, 3, draft.TextQualifier);
    char buff[2];
    buff[0] = ' ';
    if (ti.Type == ttDataToWindow)
    {
        buff[0] = draft.ValueSeparatorChar;
        buff[1] = 0;
    }
    ti.EditLine(IDE_CSV_OTHER, buff, 2);
    if (ti.Type == ttDataFromWindow)
        draft.ValueSeparatorChar = buff[0]; // if the string is empty, this becomes '\0'

    ti.RadioButton(IDC_CSV_AS_FR, 0, draft.FirstRowAsName);
    ti.RadioButton(IDC_CSV_ASHEADER, 1, draft.FirstRowAsName);
    ti.RadioButton(IDC_CSV_ASDATA, 2, draft.FirstRowAsName);
    if (ti.Type == ttDataFromWindow && ti.IsGood())
    {
        if (!IsCsvSeparatorValid(draft))
        {
            SalGeneral->SalMessageBox(HWindow, LangStr(IDS_CSV_SEPARATOR_REQUIRED).c_str(),
                                      LangStr(IDS_PLUGINNAME).c_str(), MB_OK | MB_ICONEXCLAMATION);
            ti.ErrorOn(IDE_CSV_OTHER);
        }
        else
            *cfg = draft;
    }
}

void CCSVOptionsDialog::EnableControls()
{
    BOOL other = IsDlgButtonChecked(HWindow, IDC_CSV_OTHER) == BST_CHECKED;
    EnableWindow(GetDlgItem(HWindow, IDE_CSV_OTHER), other);
}

void CCSVOptionsDialog::Transfer(CTransferInfo& ti)
{
    if (ti.Type == ttDataFromWindow && !SourceCurrent()) { ti.ErrorOn(IDE_CSV_OTHER); return; }
    MyTransfer(ti, CfgCSV);
    if (ti.Type == ttDataToWindow)
        EnableControls();
}

INT_PTR
CCSVOptionsDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_COMMAND && RouteDialogCommand(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        COneCharEditLine* edit = new COneCharEditLine(HWindow, IDE_CSV_OTHER);
        if (!DefaultCfgCSV)
        {
            ShowWindow(GetDlgItem(HWindow, IDC_CSV_SETDEF), SW_HIDE);
        }
        break;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDC_CSV_AS_SEP:
        case IDC_CSV_TABULATOR:
        case IDC_CSV_SEMICOLON:
        case IDC_CSV_COMMA:
        case IDC_CSV_SPACE:
        case IDC_CSV_OTHER:
        {
            EnableControls();
            return 0;
        }
        }
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//****************************************************************************
//
// CPropertiesDialog
//

CPropertiesDialog::CPropertiesDialog(HWND hParent, CRendererWindow* renderer)
    : CCommonDialog(HLanguage, IDD_PROPERTIES, hParent)
{
    Renderer = renderer;
}

void CPropertiesDialog::Transfer(CTransferInfo& ti)
{
    if (ti.Type == ttDataToWindow && Renderer != NULL && Renderer->Database.IsOpened())
    {
        Renderer->Database.GetFileInfo(GetDlgItem(HWindow, IDC_PROP_INFO));
    }
}

//****************************************************************************
//
// CConfigurationDialog
//

CConfigurationDialog::CConfigurationDialog(HWND hParent, BOOL enableCSVOptions)
    : CCommonDialog(HLanguage, IDD_CONFIGURATION, IDD_CONFIGURATION, hParent), CSVConfig(CfgDefaultCSV)
{
    bEnableCSVOptions = enableCSVOptions;
    HFont = NULL;
    UseCustomFont = CfgUseCustomFont;
    memcpy(&LogFont, &CfgLogFont, sizeof(LOGFONT));
}

CConfigurationDialog::~CConfigurationDialog()
{
    if (HFont != NULL)
        DeleteObject(HFont);
}

void CConfigurationDialog::Transfer(CTransferInfo& ti)
{
    const BOOL oldSavePosition = CfgSavePosition;
    BOOL savePosition = CfgSavePosition;
    ti.RadioButton(IDC_CFG_SAVEPOSONCLOSE, 1, savePosition);
    ti.RadioButton(IDC_CFG_SETBYMAINWINDOW, 0, savePosition);
    if (ti.Type == ttDataToWindow)
    {
        SetFontText();
    }
    else if (ti.IsGood())
    {
        AdvancePreferences();
        CfgSavePosition = savePosition;
        CfgUseCustomFont = UseCustomFont;
        memcpy(&CfgLogFont, &LogFont, sizeof(LOGFONT));
        CfgDefaultCSV = CSVConfig;
        if (CfgSavePosition && !oldSavePosition)
            CfgWindowPlacement.length = 0;
    }
}

void CConfigurationDialog::SetFontText()
{
    LOGFONT logFont;
    if (UseCustomFont)
        logFont = LogFont;
    else
        GetDefaultLogFont(&logFont);

    HWND hEdit = GetDlgItem(HWindow, IDE_CFG_FONT);
    int oldHeight = logFont.lfHeight;
    logFont.lfHeight = SalamanderGUI->GetWindowFontHeight(hEdit); // for presenting the font in the edit line use its font size
    if (HFont != NULL)
        DeleteObject(HFont);
    HFont = CreateFontIndirect(&logFont);

    HDC hDC = GetDC(HWindow);
    SendMessage(hEdit, WM_SETFONT, (WPARAM)HFont, MAKELPARAM(TRUE, 0));
    const std::wstring description = SPLFormatStringOwned(
        LangStr(IDS_FONTDESCRIPTION).c_str(),
        SalMulDiv(-oldHeight, 72, GetDeviceCaps(hDC, LOGPIXELSY)),
        logFont.lfFaceName,
        LangStr(UseCustomFont ? IDS_CUSTOMFONT : IDS_DEFAULTFONT).c_str());
    SetWindowTextW(hEdit, description.c_str());
    ReleaseDC(HWindow, hDC);
}

INT_PTR
CConfigurationDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_COMMAND && RouteDialogCommand(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_INITDIALOG:
        SalamanderGUI->AttachButton(HWindow, IDB_CFG_FONT, BTF_RIGHTARROW);
        if (!bEnableCSVOptions)
        {
            ShowWindow(GetDlgItem(HWindow, IDB_CFG_CSVOPTIONS), SW_HIDE);
        }
        break;

    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//****************************************************************************
//
// CColumnsDialog
//

CColumnsDialog::CColumnsDialog(HWND hParent, CRendererWindow* renderer)
    : CCommonDialog(HLanguage, IDD_COLUMNS, IDD_COLUMNS, hParent), MyColumns(50, 50)
{
    Renderer = renderer;
    if (Renderer->Viewer)
    {
        Renderer->Viewer->ObserveActions();
        SourceOrigin = Renderer->Viewer->NamedState.Capture();
    }
    HListView = NULL;
    DisableNotification = FALSE;
    // pull the columns locally so that we can configure them
    int i;
    for (i = 0; i < Renderer->Database.GetColumnCount(); i++)
    {
        const auto column = Renderer->Database.GetColumn(i);
        RememberColumnLabels(*column);
        MyColumns.Add(*column);
    }
}

void CColumnsDialog::SetLVTexts(int index)
{
    CDatabaseColumn* column = &MyColumns[index];
    std::wstring sizeTextW;
    std::wstring decimalsText;

    auto label = ColumnLabels.find(column->OriginalIndex);
    if (label == ColumnLabels.end())
    {
        if (!SourceCurrent()) return;
        RememberColumnLabels(*column);
        label = ColumnLabels.find(column->OriginalIndex);
    }
    ListView_SetItemTextW(HListView, index, 0, const_cast<wchar_t*>(label->second.first.c_str()));
    ListView_SetItemTextW(HListView, index, 1, const_cast<wchar_t*>(label->second.second.c_str()));

    // len
    if (column->FieldLen != -1)
        sizeTextW = SPLPrintDiskSizeOwned(SalGeneral, CQuadWord(column->FieldLen, 0), 2);
    ListView_SetItemTextW(HListView, index, 2, const_cast<wchar_t*>(sizeTextW.c_str()));

    // digits
    if (column->Decimals != -1)
        decimalsText = std::to_wstring(column->Decimals);
    ListView_SetItemTextW(HListView, index, 3,
                          const_cast<wchar_t*>(decimalsText.c_str()));

    // visibility
    UINT state = INDEXTOSTATEIMAGEMASK((column->Visible ? 2 : 1));
    ListView_SetItemState(HListView, index, state, LVIS_STATEIMAGEMASK);
}

void CColumnsDialog::Transfer(CTransferInfo& ti)
{
    if (!SourceCurrent()) { ti.ErrorOn(IDC_COL_LV); return; }
    if (ti.Type == ttDataToWindow)
    {
        DisableNotification = TRUE;
        int i;
        for (i = 0; i < MyColumns.Count; i++)
        {
            wchar_t emptyBuff[] = L"";
            LVITEMW lvi = {};
            lvi.mask = LVIF_TEXT | LVIF_STATE;
            lvi.iItem = i;
            lvi.iSubItem = 0;
            lvi.state = 0;
            lvi.pszText = emptyBuff;
            SNDMSG(HListView, LVM_INSERTITEMW, 0, (LPARAM)&lvi);

            SetLVTexts(i);
        }
        DWORD state = LVIS_SELECTED | LVIS_FOCUSED;
        ListView_SetItemState(HListView, 0, state, state);
        DisableNotification = FALSE;
    }
    else
    {
        if (!SourceCurrent()) { ti.ErrorOn(IDC_COL_LV); return; }
        // send the modified columns back to the window
        int i;
        for (i = 0; i < MyColumns.Count; i++)
            Renderer->Database.SetColumn(i, &MyColumns[i]);
        Renderer->ColumnsWasChanged();
    }
}

void CColumnsDialog::Validate(CTransferInfo& ti)
{
    if (!SourceCurrent()) { ti.ErrorOn(IDC_COL_LV); return; }
    // at least one column must remain visible
    BOOL visible = FALSE;
    int i;
    for (i = 0; i < MyColumns.Count; i++)
    {
        if (MyColumns[i].Visible)
        {
            visible = TRUE;
            break;
        }
    }
    if (!visible)
    {
        SalGeneral->SalMessageBox(HWindow, SPLLoadStrOwned(SalGeneral, HLanguage, IDS_NOVISIBLE_FIELD).c_str(), SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGINNAME).c_str(),
                                  MB_OK | MB_ICONEXCLAMATION);
        ti.ErrorOn(IDC_COL_LV);
    }
}

void CColumnsDialog::OnMove(BOOL up)
{
    if (!SourceCurrent()) return;
    int index1 = ListView_GetNextItem(HListView, -1, LVNI_SELECTED);
    if (index1 < 0 || index1 >= MyColumns.Count)
        return;
    DisableNotification = TRUE;
    int index2 = index1;
    if (up && index1 > 0)
        index2 = index1 - 1;
    if (!up && index1 < MyColumns.Count - 1)
        index2 = index1 + 1;
    if (index2 != index1)
    {
        CDatabaseColumn tmp = MyColumns[index1];
        MyColumns[index1] = MyColumns[index2];
        MyColumns[index2] = tmp;
        SetLVTexts(index1);
        SetLVTexts(index2);
        ListView_SetItemState(HListView, index2, LVIS_FOCUSED | LVIS_SELECTED, LVIS_FOCUSED | LVIS_SELECTED);
    }
    DisableNotification = FALSE;
}

void CColumnsDialog::RecalcLayout(DWORD NewDlgW, DWORD NewDlgH)
{
    static int moveIDs[] = {IDOK, IDCANCEL, IDHELP};
    RECT r;
    HWND hControl;
    HDWP hdwp = BeginDeferWindowPos(SizeOf(moveIDs) + 3);

    int i;
    for (i = 0; i < SizeOf(moveIDs); i++)
    {
        hControl = GetDlgItem(HWindow, moveIDs[i]);
        GetWindowRect(hControl, &r);
        ScreenToClient(HWindow, (LPPOINT)&r);
        DeferWindowPos(hdwp, hControl, NULL, r.left + NewDlgW - PrevDlgW, r.top + NewDlgH - PrevDlgH,
                       0, 0, SWP_NOZORDER | SWP_NOSIZE);
    }
    hControl = GetDlgItem(HWindow, IDC_COL_LV);
    GetWindowRect(hControl, &r);
    ScreenToClient(HWindow, (LPPOINT)&r);
    ScreenToClient(HWindow, (LPPOINT)&r.right);
    DeferWindowPos(hdwp, hControl, NULL, 0, 0, r.right - r.left + NewDlgW - PrevDlgW,
                   r.bottom - r.top + NewDlgH - PrevDlgH, SWP_NOZORDER | SWP_NOMOVE);

    hControl = GetDlgItem(HWindow, IDC_STATIC_1);
    GetWindowRect(hControl, &r);
    ScreenToClient(HWindow, (LPPOINT)&r);
    ScreenToClient(HWindow, (LPPOINT)&r.right);
    DeferWindowPos(hdwp, hControl, NULL, r.left, r.top + NewDlgH - PrevDlgH, r.right - r.left + NewDlgW - PrevDlgW,
                   r.bottom - r.top, SWP_NOZORDER);

    hControl = GetDlgItem(HWindow, IDC_COL_RESTORE);
    GetWindowRect(hControl, &r);
    ScreenToClient(HWindow, (LPPOINT)&r);
    ScreenToClient(HWindow, (LPPOINT)&r.right);
    DeferWindowPos(hdwp, hControl, NULL, r.left, r.top + NewDlgH - PrevDlgH, 0, 0, SWP_NOZORDER | SWP_NOSIZE);

    EndDeferWindowPos(hdwp);
    PrevDlgW = NewDlgW;
    PrevDlgH = NewDlgH;
}

INT_PTR
CColumnsDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_COMMAND && RouteDialogCommand(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        HListView = GetDlgItem(HWindow, IDC_COL_LV);

        DWORD exFlags = LVS_EX_FULLROWSELECT | LVS_EX_CHECKBOXES;
        DWORD origFlags = ListView_GetExtendedListViewStyle(HListView);
        ListView_SetExtendedListViewStyle(HListView, origFlags | exFlags); // 4.71

        // determine the list view size
        RECT r;
        GetClientRect(HListView, &r);
        int colWidth = (int)(r.right / 4);

        // populate the list view with the Name column
        // W column headers - these are localized UI strings, not file data.
        LVCOLUMNW lvc;
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        auto headerNAME = LangStr(IDS_COLUMNS_NAME);
        lvc.pszText = headerNAME.data();
        lvc.cx = r.right - 2 * colWidth - (int)(colWidth / 1.4) - GetSystemMetrics(SM_CXVSCROLL);
        lvc.fmt = LVCFMT_LEFT;
        lvc.iSubItem = 0;
        SNDMSG(HListView, LVM_INSERTCOLUMNW, 0, (LPARAM)(LVCOLUMNW*)&lvc);

        lvc.mask |= LVCF_SUBITEM;
        auto headerTYPE = LangStr(IDS_COLUMNS_TYPE);
        lvc.pszText = headerTYPE.data();
        lvc.cx = colWidth;
        lvc.iSubItem = 1;
        SNDMSG(HListView, LVM_INSERTCOLUMNW, 1, (LPARAM)(LVCOLUMNW*)&lvc);

        lvc.mask |= LVCF_SUBITEM;
        auto headerLENGTH = LangStr(IDS_COLUMNS_LENGTH);
        lvc.pszText = headerLENGTH.data();
        lvc.cx = colWidth;
        lvc.iSubItem = 2;
        SNDMSG(HListView, LVM_INSERTCOLUMNW, 2, (LPARAM)(LVCOLUMNW*)&lvc);

        lvc.mask |= LVCF_SUBITEM;
        auto headerDECIMALS = LangStr(IDS_COLUMNS_DECIMALS);
        lvc.pszText = headerDECIMALS.data();
        lvc.cx = (int)(colWidth / 1.4);
        lvc.iSubItem = 3;
        SNDMSG(HListView, LVM_INSERTCOLUMNW, 3, (LPARAM)(LVCOLUMNW*)&lvc);
        GetClientRect(HWindow, &r);
        MinDlgW = PrevDlgW = r.right;
        MinDlgH = PrevDlgH = r.bottom;

        break;
    }

    case WM_NOTIFY:
    {
        if (DisableNotification)
            break;

        if (wParam == IDC_COL_LV)
        {
            LPNMHDR nmh = (LPNMHDR)lParam;
            switch (nmh->code)
            {
            case NM_DBLCLK:
            {
                LVHITTESTINFO ht;
                DWORD pos = GetMessagePos();
                ht.pt.x = GET_X_LPARAM(pos);
                ht.pt.y = GET_Y_LPARAM(pos);
                ScreenToClient(HListView, &ht.pt);
                ListView_HitTest(HListView, &ht);
                int index = ListView_GetNextItem(HListView, -1, LVNI_SELECTED);
                if (index != -1 && ht.iItem == index && ht.flags != LVHT_ONITEMICON)
                {
                    UINT state = ListView_GetItemState(HListView, index, LVIS_STATEIMAGEMASK);
                    if (state == INDEXTOSTATEIMAGEMASK(2))
                        state = INDEXTOSTATEIMAGEMASK(1);
                    else
                        state = INDEXTOSTATEIMAGEMASK(2);
                    ListView_SetItemState(HListView, index, state, LVIS_STATEIMAGEMASK);
                }
                break;
            }

            case LVN_KEYDOWN:
            {
                LPNMLVKEYDOWN nmhk = (LPNMLVKEYDOWN)nmh;
                int index = ListView_GetNextItem(HListView, -1, LVNI_SELECTED);
                if ((GetKeyState(VK_MENU) & 0x8000) &&
                    (nmhk->wVKey == VK_UP || nmhk->wVKey == VK_DOWN))
                {
                    if (!NamedDialog.Connected()) OnMove(nmhk->wVKey == VK_UP);
                }
                break;
            }

            case LVN_ITEMCHANGED:
            {
                LPNMLISTVIEW nmhi = (LPNMLISTVIEW)nmh;
                if ((nmhi->uOldState & 0xF000) != (nmhi->uNewState & 0xF000))
                {
                    // Visibility changed
                    int index = nmhi->iItem;
                    if (index != -1)
                    {
                        DWORD state = ListView_GetItemState(HListView, index, LVIS_STATEIMAGEMASK);
                        MyColumns[index].Visible = state == INDEXTOSTATEIMAGEMASK(2);
                    }
                }
                break;
            }
            }
        }
        break;
    }

    case WM_SYSCOLORCHANGE:
        PluginDarkMode_ApplyListTreeThemeRecursive(HWindow);
        break;

    case WM_SIZE:
        RecalcLayout(LOWORD(lParam), HIWORD(lParam));
        break;

    case WM_GETMINMAXINFO:
    {
        LPMINMAXINFO mmi = (LPMINMAXINFO)lParam;

        if (mmi)
        {
            mmi->ptMinTrackSize.x = MinDlgW;
            mmi->ptMinTrackSize.y = MinDlgH;
            return 0; // processed
        }
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//****************************************************************************
//
// CFindDialog
//

void CFindDialog::Transfer(CTransferInfo& ti)
{
    ti.CheckBox(IDC_FIND_REGEXP, Regular);
    HistoryComboBox(ti, IDC_FIND_TEXT, Text, FindHistory);
    ti.RadioButton(IDC_FIND_SBACKWARD, 0, Forward);
    ti.RadioButton(IDC_FIND_SFORWARD, 1, Forward);
    ti.CheckBox(IDC_FIND_WHOLEWORDS, WholeWords);
    ti.CheckBox(IDC_FIND_CASESENSITIVE, CaseSensitive);
}

INT_PTR
CFindDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_USER_CLEARHISTORY:
    {
        HWND cb = GetDlgItem(HWindow, IDC_FIND_TEXT);
        const std::wstring text = SPLGetWindowTextOwned(cb);
        SendMessageW(cb, CB_RESETCONTENT, 0, 0);
        SendMessageW(cb, WM_SETTEXT, 0, (LPARAM)text.c_str());
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

namespace
{
using Fields = sally::plugin_actions::ActionState::Fields;
void CsvFields(Fields& fields, const CCSVConfig& config, unsigned tag)
{
    fields.push_back({tag, static_cast<unsigned>(config.ValueSeparator), {}});
    fields.push_back({tag + 1, static_cast<unsigned char>(config.ValueSeparatorChar), {}});
    fields.push_back({tag + 2, static_cast<unsigned>(config.TextQualifier), {}});
    fields.push_back({tag + 3, static_cast<unsigned>(config.FirstRowAsName), {}});
}
}
Fields CCSVOptionsDialog::ActionFields()
{
    auto fields = NamedDialog.Controls(HWindow, {IDC_CSV_AS_SEP, IDC_CSV_TABULATOR, IDC_CSV_SEMICOLON,
        IDC_CSV_COMMA, IDC_CSV_SPACE, IDC_CSV_OTHER, IDE_CSV_OTHER, IDC_CSV_AS_TQ, IDC_CSV_DOUBLE,
        IDC_CSV_QUOTES, IDC_CSV_NONE, IDC_CSV_AS_FR, IDC_CSV_ASHEADER, IDC_CSV_ASDATA, IDC_CSV_SETDEF});
    CsvFields(fields, *CfgCSV, 1);
    fields.push_back({10, DefaultCfgCSV != nullptr, {}});
    if (SourceViewer)
    {
        SourceViewer->ObserveActions();
        for (const auto value : SourceViewer->NamedState.Capture()) fields.push_back({11, value, {}});
    }
    return fields;
}
bool CCSVOptionsDialog::ActionAvailable(unsigned command)
{
    return command == IDC_CSV_SETDEF && SourceCurrent() && DefaultCfgCSV && (GetWindowLongPtrW(GetDlgItem(HWindow, command), GWL_STYLE) & WS_VISIBLE) && IsWindowEnabled(GetDlgItem(HWindow, command));
}
SallyActionStatusV1 CCSVOptionsDialog::ExecuteAction(unsigned command)
{
    if (!ActionAvailable(command)) return SALLY_ACTION_UNAVAILABLE;
    sally::plugin_actions::DialogActionWindow::ModalOperation modal(NamedDialog);
    if (!modal) return SALLY_ACTION_UNAVAILABLE;
    CCSVConfig candidate = *DefaultCfgCSV;
    CTransferInfo transfer(HWindow, ttDataFromWindow);
    MyTransfer(transfer, &candidate);
    if (!modal.Finish() || !SourceCurrent()) return SALLY_ACTION_STALE_ORIGIN;
    if (!transfer.IsGood()) return SALLY_ACTION_UNAVAILABLE;
    AdvancePreferences();
    *DefaultCfgCSV = candidate;
    NamedDialog.Invalidate();
    return SALLY_ACTION_OK;
}
Fields CConfigurationDialog::ActionFields()
{
    auto fields = NamedDialog.Controls(HWindow, {IDC_CFG_SAVEPOSONCLOSE, IDC_CFG_SETBYMAINWINDOW, IDE_CFG_FONT, IDB_CFG_FONT, IDB_CFG_CSVOPTIONS});
    fields.push_back({1, static_cast<unsigned>(UseCustomFont), {}});
    const std::wstring face(LogFont.lfFaceName, std::find(std::begin(LogFont.lfFaceName), std::end(LogFont.lfFaceName), L'\0'));
    fields.push_back({2, static_cast<unsigned>(LogFont.lfHeight), face});
    fields.push_back({3, static_cast<unsigned>(LogFont.lfWidth), {}});
    fields.push_back({4, static_cast<unsigned>(LogFont.lfEscapement), {}});
    fields.push_back({5, static_cast<unsigned>(LogFont.lfOrientation), {}});
    fields.push_back({6, static_cast<unsigned>(LogFont.lfWeight), {}});
    fields.push_back({7, LogFont.lfItalic, {}}); fields.push_back({8, LogFont.lfUnderline, {}});
    fields.push_back({9, LogFont.lfStrikeOut, {}}); fields.push_back({10, LogFont.lfCharSet, {}});
    fields.push_back({11, LogFont.lfOutPrecision, {}}); fields.push_back({12, LogFont.lfClipPrecision, {}});
    fields.push_back({13, LogFont.lfQuality, {}}); fields.push_back({14, LogFont.lfPitchAndFamily, {}});
    CsvFields(fields, CSVConfig, 20);
    return fields;
}
bool CConfigurationDialog::ActionAvailable(unsigned command)
{
    return command == IDB_CFG_FONT || command == CM_FONT_DEFAULT || command == CM_FONT_CUSTOM ||
        (command == IDB_CFG_CSVOPTIONS && bEnableCSVOptions && (GetWindowLongPtrW(GetDlgItem(HWindow, command), GWL_STYLE) & WS_VISIBLE));
}
SallyActionStatusV1 CConfigurationDialog::ExecuteAction(unsigned command)
{
    if (!ActionAvailable(command)) return SALLY_ACTION_UNAVAILABLE;
    if (command == IDB_CFG_FONT)
    {
        SallyActionOriginV1 origin{};
        if (!NamedDialog.CaptureMenu(origin)) return SALLY_ACTION_UNAVAILABLE;
        unsigned selected = 0;
        {
        struct EndPopup
        {
            sally::plugin_actions::DialogActionWindow& Owner;
            ~EndPopup() { Owner.EndMenu(); }
        } end{NamedDialog};
        struct Popup { HMENU Handle = CreatePopupMenu(); ~Popup() { if (Handle) DestroyMenu(Handle); } } popup;
        if (popup.Handle)
        {
            const auto normal = NamedDialog.MenuLabel(CM_FONT_DEFAULT, LangStr(IDS_USEDEFAULTFONT).c_str());
            const auto custom = NamedDialog.MenuLabel(CM_FONT_CUSTOM, LangStr(IDS_USECUSTOMFONT).c_str());
            AppendMenuW(popup.Handle, MF_STRING | (UseCustomFont ? 0 : MF_CHECKED), CM_FONT_DEFAULT, normal.c_str());
            AppendMenuW(popup.Handle, MF_STRING | (UseCustomFont ? MF_CHECKED : 0), CM_FONT_CUSTOM, custom.c_str());
            TPMPARAMS parameters{}; parameters.cbSize = sizeof(parameters);
            GetWindowRect(GetDlgItem(HWindow, IDB_CFG_FONT), &parameters.rcExclude);
            selected = TrackPopupMenuEx(popup.Handle, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_RIGHTBUTTON,
                parameters.rcExclude.right, parameters.rcExclude.top, HWindow, &parameters);
        }
        } // destroy the menu and end its input scope before invoking a child action
        if (selected) NamedDialog.Route(selected, &origin);
    }
    else if (command == CM_FONT_DEFAULT)
    {
        UseCustomFont = FALSE; SetFontText(); NamedDialog.Invalidate();
    }
    else
    {
        sally::plugin_actions::DialogActionWindow::ModalOperation modal(NamedDialog);
        if (!modal) return SALLY_ACTION_UNAVAILABLE;
        if (command == CM_FONT_CUSTOM)
        {
            LOGFONT candidate = LogFont;
            CHOOSEFONT font{}; font.lStructSize = sizeof(font); font.hwndOwner = HWindow;
            font.lpLogFont = &candidate; font.iPointSize = 10;
            font.Flags = CF_NOVERTFONTS | CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;
            const bool chosen = ChooseFont(&font) != 0;
            if (!modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
            if (chosen) { LogFont = candidate; UseCustomFont = TRUE; SetFontText(); }
        }
        else
        {
            CCSVConfig candidate = CSVConfig;
            const auto accepted = CCSVOptionsDialog(HWindow, &candidate, nullptr).Execute() == IDOK;
            if (!modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
            if (accepted) CSVConfig = candidate;
        }
    }
    return SALLY_ACTION_OK;
}
bool CColumnsDialog::SourceCurrent()
{
    if (!SourceOrigin) return true; // standalone recovery fixtures have no owning viewer
    if (!Renderer->Viewer) return false;
    Renderer->Viewer->ObserveActions();
    return Renderer->Viewer->NamedState.Matches(*SourceOrigin);
}
Fields CColumnsDialog::ActionFields()
{
    Fields fields{{1, static_cast<unsigned>(ListView_GetNextItem(HListView, -1, LVNI_SELECTED)), {}}};
    if (Renderer->Viewer)
    {
        Renderer->Viewer->ObserveActions();
        for (const auto value : Renderer->Viewer->NamedState.Capture()) fields.push_back({2, value, {}});
    }
    for (int i = 0; i < MyColumns.Count; ++i)
    {
        fields.push_back({3, static_cast<unsigned>(MyColumns[i].OriginalIndex), {}});
        fields.push_back({4, static_cast<unsigned>(MyColumns[i].Visible), {}});
        fields.push_back({5, static_cast<unsigned>(MyColumns[i].Width), {}});
    }
    return fields;
}
bool CColumnsDialog::ActionAvailable(unsigned command)
{
    if (!SourceCurrent()) return false;
    const int index = ListView_GetNextItem(HListView, -1, LVNI_SELECTED);
    return command == IDC_COL_RESTORE || (command == CM_COLUMNS_MOVE_UP && index > 0) ||
        (command == CM_COLUMNS_MOVE_DOWN && index >= 0 && index + 1 < MyColumns.Count);
}
bool CColumnsDialog::ExtraActionKey(HWND window, unsigned key, bool control, bool shift, bool alt)
{
    // AltGr stays with Windows. Preserve the left-Alt modifier aliases actually
    // consumed by the old list-view handler, including Ctrl/Shift combinations.
    return window == HListView && alt && GetKeyState(VK_RMENU) >= 0 && (key == VK_UP || key == VK_DOWN);
}
SallyActionStatusV1 CColumnsDialog::ExecuteAction(unsigned command)
{
    if (!ActionAvailable(command)) return SALLY_ACTION_UNAVAILABLE;
    if (command == IDC_COL_RESTORE)
    {
            // load the original values
            int i;
            for (i = 0; i < MyColumns.Count; i++)
            {
                int j;
                for (j = 0; j < MyColumns.Count; j++)
                {
                    if (Renderer->Database.GetColumn(j)->OriginalIndex == i)
                    {
                        MyColumns[i] = *Renderer->Database.GetColumn(j);
                        MyColumns[i].Visible = TRUE; // initially all columns were visible
                        break;
                    }
                }
                // reflect it in the list view
                SetLVTexts(i);
            }

    }
    else OnMove(command == CM_COLUMNS_MOVE_UP);
    NamedDialog.Invalidate();
    return SALLY_ACTION_OK;
}

bool CCSVOptionsDialog::SourceCurrent()
{
    if (!SourceOrigin) return true;
    if (!SourceViewer) return false;
    SourceViewer->ObserveActions();
    return SourceViewer->NamedState.Matches(*SourceOrigin);
}

void CColumnsDialog::RememberColumnLabels(const CDatabaseColumn& column)
{
    std::wstring name;
    if (Renderer->Database.GetIsUnicode())
        name = column.Name ? reinterpret_cast<const wchar_t*>(column.Name) : L"";
    else if (column.Name)
        sally::dbviewer::DecodeLegacyDisplayText(column.Name, strlen(column.Name),
            Renderer->UseCodeTable ? reinterpret_cast<const unsigned char*>(Renderer->CodeTable) : nullptr, name);
    ColumnLabels.insert_or_assign(column.OriginalIndex, std::make_pair(std::move(name), column.Type ? column.Type : L""));
}
