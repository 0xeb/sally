// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "plugindarkmode.h"
#include "regedt_find_pattern.h"
#include "regedt_number_parse.h"

int DialogWidth;
int DialogHeight;
BOOL Maximized;

//*********************************************************************************
//
// CFindDialog
//

CFindDialog::CFindDialog(const wchar_t* lookInInit)
    : CDialogEx(IDD_SEARCH, IDD_SEARCH, NULL, SG->GetMainWindowHWND()),
      LookInInit(lookInInit ? lookInInit : L"")
{
    CALL_STACK_MESSAGE1("CFindDialog::CFindDialog()");
    MinDlgW = 0;
    MinDlgH = 0;
    HMargin = 0;
    VMargin = 0;
    CombosH = 0;
    CombosX = 0;
    FindNowW = 0;
    FindNowY = 0;
    OptionsY = 0;
    OptionsW = 0;
    ResultsY = 0;
    StatusHeight = EnvFontHeight + 5;
    AddY = 0;
    FoundItemsH = 0;
    StatusBar = NULL;

    ZeroOnDestroy = NULL;

    IncludeSubkeys = TRUE;
    LookAtKeys = TRUE;
    LookAtValues = TRUE;
    LookAtData = TRUE;
    Hex = FALSE;
    CaseSensitive = FALSE;
    WholeWords = FALSE;
    RegExp = FALSE;
    UseMinTime = UseMaxTime = FALSE;

    SearchInProgress = FALSE;
    CloseWhenSearchFinishes = FALSE;
    ShowOptions = FALSE;
}

void CFindDialog::GetLayoutParams()
{
    CALL_STACK_MESSAGE1("CFindDialog::GetLayoutParams()");
    RECT wr;
    GetWindowRect(HWindow, &wr);
    MinDlgW = wr.right - wr.left;
    MinDlgH = wr.bottom - wr.top;

    RECT cr;
    GetClientRect(HWindow, &cr);

    RECT br;
    GetWindowRect(GetDlgItem(HWindow, IDC_RESULTS), &br);
    int windowMargin = ((wr.right - wr.left) - (cr.right)) / 2;
    HMargin = br.left - wr.left - windowMargin;
    int captionH = wr.bottom - wr.top - cr.bottom - windowMargin;
    ResultsY = br.top - wr.top - captionH;

    GetWindowRect(GetDlgItem(HWindow, IDC_PATTERN), &br);
    CombosX = br.left - wr.left - windowMargin;

    GetWindowRect(GetDlgItem(HWindow, IDOK), &br);
    FindNowW = br.right - br.left;
    FindNowY = br.top - wr.top - captionH;
    VMargin = br.top - wr.top - captionH;

    GetWindowRect(GetDlgItem(HWindow, IDHELP), &br);
    AddY = br.top - wr.top - captionH;

    GetWindowRect(GetDlgItem(HWindow, IDC_OPTIONS), &br);
    OptionsY = br.top - wr.top - captionH;
    OptionsH = br.bottom - br.top;
    OptionsW = br.right - br.left;

    GetWindowRect(GetDlgItem(HWindow, IDC_FOUND_FILES), &br);
    FoundItemsH = br.bottom - br.top;

    //GetWindowRect(StatusBar->HWindow, &br);
    //StatusHeight = br.bottom - br.top;
}

void CFindDialog::LayoutControls(BOOL showOrHideControls)
{
    CALL_STACK_MESSAGE2("CFindDialog::LayoutControls(%d)", showOrHideControls);
    if (showOrHideControls)
    {
        int show = ShowOptions ? SW_SHOW : SW_HIDE;
        ShowWindow(GetDlgItem(HWindow, IDC_SUBDIRS), show);
        ShowWindow(GetDlgItem(HWindow, IDS_LOOKAT), show);
        ShowWindow(GetDlgItem(HWindow, IDC_KEYS), show);
        ShowWindow(GetDlgItem(HWindow, IDC_VALUES), show);
        ShowWindow(GetDlgItem(HWindow, IDC_DATA), show);
        ShowWindow(GetDlgItem(HWindow, IDC_HEX), show);
        ShowWindow(GetDlgItem(HWindow, IDC_CASE), show);
        ShowWindow(GetDlgItem(HWindow, IDC_WHOLEWORDS), show);
        ShowWindow(GetDlgItem(HWindow, IDC_REGEXP), show);
        ShowWindow(GetDlgItem(HWindow, IDC_MINTIME), show);
        ShowWindow(GetDlgItem(HWindow, IDC_MAXTIME), show);
        ShowWindow(GetDlgItem(HWindow, IDS_OPTIONS), show);
        ShowWindow(GetDlgItem(HWindow, IDS_NEWER), show);
        ShowWindow(GetDlgItem(HWindow, IDS_OLDER), show);
        ShowWindow(GetDlgItem(HWindow, IDS_FORMAT1), show);
        ShowWindow(GetDlgItem(HWindow, IDS_FORMAT2), show);

        if (ShowOptions && !IsIconic(HWindow) && !IsZoomed(HWindow))
        {
            RECT wr;
            GetWindowRect(HWindow, &wr);
            if (wr.bottom - wr.top < GetMinDlgH())
            {
                SetWindowPos(HWindow, NULL, 0, 0, wr.right - wr.left, GetMinDlgH(),
                             SWP_NOMOVE | SWP_NOZORDER);
            }
        }
    }

    RECT clientRect;

    if (CombosH == 0)
    {
        RECT r;
        GetWindowRect(GetDlgItem(HWindow, IDC_PATTERN), &r);
        if (r.bottom - r.top != 0)
            CombosH = r.bottom - r.top;
    }

    GetClientRect(HWindow, &clientRect);
    clientRect.bottom -= StatusHeight;

    int resultsY = ShowOptions ? ResultsY : (int)(OptionsY + OptionsH * 1.1);

    HDWP hdwp = BeginDeferWindowPos(8);
    if (hdwp != NULL)
    {
        // place the status bar
        hdwp = DeferWindowPos(hdwp, StatusBar->HWindow, NULL,
                              0, clientRect.bottom, clientRect.right, StatusHeight,
                              SWP_NOZORDER);

        // stretch the Search For combo box
        hdwp = DeferWindowPos(hdwp, GetDlgItem(HWindow, IDC_PATTERN), NULL,
                              0, 0, clientRect.right - CombosX - HMargin - FindNowW - HMargin, CombosH,
                              SWP_NOZORDER | SWP_NOMOVE);

        // place the Find Now button
        hdwp = DeferWindowPos(hdwp, GetDlgItem(HWindow, IDOK), NULL, //IDC_FIND_FINDNOW
                              clientRect.right - HMargin - FindNowW, FindNowY, 0, 0,
                              SWP_NOZORDER | SWP_NOSIZE);

        // stretch the Look In combo box
        hdwp = DeferWindowPos(hdwp, GetDlgItem(HWindow, IDC_LOOKIN), NULL,
                              0, 0, clientRect.right - CombosX - HMargin - FindNowW - HMargin, CombosH,
                              SWP_NOZORDER | SWP_NOMOVE);

        // place the Add button
        hdwp = DeferWindowPos(hdwp, GetDlgItem(HWindow, IDHELP), NULL, //IDC_FIND_FINDNOW
                              clientRect.right - HMargin - FindNowW, AddY, 0, 0,
                              SWP_NOZORDER | SWP_NOSIZE);

        // place and stretch the list view
        hdwp = DeferWindowPos(hdwp, GetDlgItem(HWindow, IDC_RESULTS), NULL,
                              HMargin, resultsY, clientRect.right - 2 * HMargin,
                              clientRect.bottom - resultsY - VMargin,
                              SWP_NOZORDER);

        // place the label above the list view
        hdwp = DeferWindowPos(hdwp, GetDlgItem(HWindow, IDC_FOUND_FILES), NULL,
                              HMargin, resultsY - FoundItemsH - 2, 0, 0,
                              SWP_NOZORDER | SWP_NOSIZE);

        // place the Options checkbox
        hdwp = DeferWindowPos(hdwp, GetDlgItem(HWindow, IDC_OPTIONS), NULL,
                              clientRect.right - HMargin - OptionsW, OptionsY, 0, 0,
                              SWP_NOZORDER | SWP_NOSIZE);

        EndDeferWindowPos(hdwp);
    }
}

bool CFindDialog::HasSearchDomain() const
{
    return IsDlgButtonChecked(HWindow, IDC_KEYS) == BST_CHECKED ||
           IsDlgButtonChecked(HWindow, IDC_VALUES) == BST_CHECKED ||
           IsDlgButtonChecked(HWindow, IDC_DATA) == BST_CHECKED;
}

void CFindDialog::EnableControls(BOOL enable)
{
    CALL_STACK_MESSAGE2("CFindDialog::EnableControls(%d)", enable);
    EnableWindow(GetDlgItem(HWindow, IDC_PATTERN), enable);
    EnableWindow(GetDlgItem(HWindow, IDC_LOOKIN), enable);
    EnableWindow(GetDlgItem(HWindow, IDC_SUBDIRS), enable);
    EnableWindow(GetDlgItem(HWindow, IDC_KEYS), enable);
    EnableWindow(GetDlgItem(HWindow, IDC_VALUES), enable);
    EnableWindow(GetDlgItem(HWindow, IDC_DATA), enable);
    EnableWindow(GetDlgItem(HWindow, IDOK), SearchInProgress || HasSearchDomain());
    EnableWindow(GetDlgItem(HWindow, IDC_HEX),
                 enable && SendDlgItemMessage(HWindow, IDC_REGEXP, BM_GETCHECK, 0, 0) == BST_UNCHECKED);
    EnableWindow(GetDlgItem(HWindow, IDC_CASE), enable);
    EnableWindow(GetDlgItem(HWindow, IDC_WHOLEWORDS),
                 enable && SendDlgItemMessage(HWindow, IDC_HEX, BM_GETCHECK, 0, 0) == BST_UNCHECKED);
    EnableWindow(GetDlgItem(HWindow, IDC_REGEXP), enable);
    EnableWindow(GetDlgItem(HWindow, IDC_MINTIME), enable);
    EnableWindow(GetDlgItem(HWindow, IDC_MAXTIME), enable);

    if (enable)
        return;

    SetFocus(GetDlgItem(HWindow, IDOK));
    SendMessage(HWindow, DM_SETDEFID, IDOK, 0);
    PostMessage(GetDlgItem(HWindow, IDOK), BM_SETSTYLE, BS_DEFPUSHBUTTON, MAKELPARAM(TRUE, 0));
}

void CFindDialog::UpdateListViewItems()
{
    CALL_STACK_MESSAGE1("CFindDialog::UpdateListViewItems()");
    if (List != NULL)
    {
        int count = List->GetCount();

        // tell the list view the new item count
        ListView_SetItemCountEx(List->HWindow, count, LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
        // if this is the first added data, select the first item in the selection
        // and set the focus to the list view
        if (FoundVisibleCount == 0 && count > 0)
        {
            ListView_SetItemState(List->HWindow, 0,
                                  LVIS_FOCUSED | LVIS_SELECTED, LVIS_FOCUSED | LVIS_SELECTED) if (GetFocus() != List->HWindow)
                SendMessage(HWindow, WM_NEXTDLGCTL, (WPARAM)List->HWindow, TRUE);
        }

        // write the item count above the list view
        const std::wstring text = SPLFormatStringOwned(LangStr(IDS_FOUNDITEMS2).c_str(), count);
        SetWindowTextW(GetDlgItem(HWindow, IDC_FOUND_FILES), text.c_str());

        // used by the search thread so it knows when to notify us next
        FoundVisibleCount = count;
        NextUpdate = GetTickCount() + 500;
    }
}

void CFindDialog::UpdateStatusText(BOOL searchFinished)
{
    CALL_STACK_MESSAGE2("CFindDialog::UpdateStatusText(%d)", searchFinished);
    HWND focus = GetFocus(), lookFor = GetDlgItem(HWindow, IDC_PATTERN);

    if (focus == lookFor || GetParent(focus) == lookFor)
    {
        int id = IDS_SUBSTRINGHELP;
        if (SendDlgItemMessage(HWindow, IDC_REGEXP, BM_GETCHECK, 0, 0) == BST_CHECKED)
        {
            id = IDS_REGEXPHELP;
        }
        else
        {
            if (SendDlgItemMessage(HWindow, IDC_HEX, BM_GETCHECK, 0, 0) == BST_CHECKED)
                id = IDS_HEXHELP;
        }

        StatusBar->SetBase(LoadStrW(id).c_str());

        return;
    }

    int index = -1;
    index = ListView_GetNextItem(List->HWindow, index, LVNI_SELECTED);
    if (index != -1)
    {
        CFoundFilesData* file = List->At(index);
        std::wstring fullName = file->Path;
        SPLSalPathAppendOwned(fullName, file->Name.c_str());
        StatusBar->SetBase(fullName.c_str(), TRUE);
    }
    else
    {
        if (List->GetCount() == 0 && searchFinished)
            StatusBar->SetBase(LoadStrW(IDS_NOFILESFOUND).c_str(), TRUE);
        else
            StatusBar->SetBase(L"", TRUE);
    }
}

void CFindDialog::OnEnterIdle()
{
    CALL_STACK_MESSAGE1("CFindDialog::OnEnterIdle()");
    StatusBar->OnEnterIdle();
}

void CFindDialog::StartSearch()
{
    CALL_STACK_MESSAGE1("CFindDialog::StartSearch()");
    List->DestroyMembers();
    ListView_SetItemCountEx(List->HWindow, 0, 0);
    UpdateWindow(List->HWindow);
    SetWindowTextW(GetDlgItem(HWindow, IDC_FOUND_FILES), LangStr(IDS_FOUNDITEMS1).c_str());
    FoundVisibleCount = 0;
    NextUpdate = GetTickCount();

    // prepare the pattern for searching
    std::string patternA;
    std::vector<char> patternW;
    BOOL useNumber = FALSE;
    QWORD number = 0;
    if (Hex)
    {
        if (!DecodeRegedtHexSearchPattern(Pattern, patternW))
        {
            Error(IDS_BADHEXSTRING);
            return;
        }
        patternA.assign(patternW.begin(), patternW.end());
    }
    else
    {
        if (RegExp)
        {
            if (!EncodeRegedtSearchPattern(Pattern, patternA))
            {
                Error(GetParent(), IDS_REGEXPERR, L"The pattern contains characters that the legacy regular-expression engine cannot represent.");
                return;
            }
        }
        else
        {
            // Registry data remains bytes at the matcher boundary. Search the native UTF-16
            // representation always, and search ACP bytes only when the text is exactly representable.
            if (!EncodeRegedtSearchPattern(Pattern, patternA))
                patternA.clear();
            if (!MakeRegedtUtf16SearchBytes(Pattern, patternW))
            {
                Error(IDS_LOWMEM);
                return;
            }
            if (!patternA.empty())
                useNumber = ParseRegedtUnsignedDecimal(patternA, number) ||
                            ParseRegedtUnsignedHex(patternA, number);
        }
    }

    CancelEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!CancelEvent)
    {
        Error(IDS_LOWMEM);
        return;
    }

    BOOL ok = FALSE;

    CFindThread* t = NULL;
    try
    {
        t = new CFindThread(LookInList,
                            patternA, patternW,
                            IncludeSubkeys, LookAtKeys, LookAtValues,
                            LookAtData, CaseSensitive, WholeWords, RegExp,
                            number, useNumber,
                            UseMinTime, UseMaxTime,
                            MinTime, MaxTime,
                            this, CancelEvent);
    }
    catch (...)
    {
    }
    if (t)
    {
        if (!sally::regedt_actions::StartThread(t, SearchWorkers))
            delete t;
        else
            ok = TRUE;
    }
    else
        Error(IDS_LOWMEM);

    if (ok)
    {
        SearchInProgress = TRUE;
        Stopped = FALSE;
        SetWindowTextW(GetDlgItem(HWindow, IDOK), LangStr(IDS_STOP).c_str());
        SetTimer(HWindow, IDT_REFRESH_LISTVIEW, 500, NULL);
        //UpdateStatusText();
        EnableControls(FALSE);
    }
    else
        CloseHandle(CancelEvent);

    /*
  SearchInProgress = FALSE;
  SetWindowText( GetDlgItem(HWindow, IDOK), LangStr(IDS_START).c_str());
  UpdateListViewItems();
  //UpdateStatusText();
  //EnableControls(TRUE);
  
  if (CloseWhenSearchFinishes) DestroyWindow(HWindow);
  else
  {
    BOOL b = IsIconic(HWindow);
    if (b && MinBeepWhenDone) MessageBeep(0);
  }
  */
}

void CFindDialog::StopSearch()
{
    CALL_STACK_MESSAGE1("CFindDialog::StopSearch()");
    SetEvent(CancelEvent);
    Stopped = TRUE;
}

void CFindDialog::Validate(CTransferInfoEx& ti)
{
    CALL_STACK_MESSAGE1("CFindDialog::Validate()");
    if (!HasSearchDomain())
    {
        ti.ErrorOn(IDC_KEYS);
        return;
    }
    BOOL b;
    ti.CheckBox(IDC_HEX, b);
    if (b)
    {
        std::wstring buffer = SPLGetDlgItemTextOwned(HWindow, IDC_PATTERN);
        std::vector<char> decoded;
        if (!ValidateHexString(buffer.data()) || !DecodeRegedtHexSearchPattern(buffer, decoded))
        {
            SG->SalMessageBox(GetParent(), LoadStrW(IDS_BADHEXSTRING).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK);
            ti.ErrorOn(IDC_PATTERN);
            return;
        }
    }

    // validujeme casy
    SYSTEMTIME parsed{};
    std::wstring buffer = SPLGetDlgItemTextOwned(HWindow, IDC_MINTIME);
    if (!buffer.empty() && !ParseRegedtFindTime(buffer, false, parsed))
    {
        SG->SalMessageBox(GetParent(), LoadStrW(IDS_BADTIMEFORMAT).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK);
        ti.ErrorOn(IDC_MINTIME);
        return;
    }

    buffer = SPLGetDlgItemTextOwned(HWindow, IDC_MAXTIME);
    if (!buffer.empty() && !ParseRegedtFindTime(buffer, true, parsed))
    {
        SG->SalMessageBox(GetParent(), LoadStrW(IDS_BADTIMEFORMAT).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK);
        ti.ErrorOn(IDC_MAXTIME);
        return;
    }
}

void CFindDialog::Transfer(CTransferInfoEx& ti)
{
    CALL_STACK_MESSAGE1("CFindDialog::Transfer()");
    ti.CheckBox(IDC_OPTIONS, ShowOptions);
    std::wstring lookIn;
    HistoryComboBox(ti, IDC_PATTERN, Pattern, PatternHistory);
    HistoryComboBox(ti, IDC_LOOKIN, lookIn, LookInHistory);
    ti.CheckBox(IDC_SUBDIRS, IncludeSubkeys);
    ti.CheckBox(IDC_KEYS, LookAtKeys);
    ti.CheckBox(IDC_VALUES, LookAtValues);
    ti.CheckBox(IDC_DATA, LookAtData);
    ti.CheckBox(IDC_HEX, Hex);
    ti.CheckBox(IDC_CASE, CaseSensitive);
    ti.CheckBox(IDC_WHOLEWORDS, WholeWords);
    ti.CheckBox(IDC_REGEXP, RegExp);
    if (ti.Type == ttDataToWindow)
    {
        //SendDlgItemMessage(HWindow, IDC_PATH, CB_SETCURSEL, 0, 0);
        lookIn.clear();
        lookIn.reserve(LookInInit.size() * 2);
        for (const wchar_t value : LookInInit)
        {
            if (value == L';')
                lookIn.push_back(L';');
            lookIn.push_back(value);
        }
        SetDlgItemTextW(HWindow, IDC_LOOKIN, lookIn.c_str());
    }
    else
    {
        // read individual items from LookIn
        std::vector<std::wstring> stagedLookIn;
        std::wstring item;
        for (size_t offset = 0; offset <= lookIn.size(); ++offset)
        {
            if (offset < lookIn.size() && lookIn[offset] == L';' &&
                offset + 1 < lookIn.size() && lookIn[offset + 1] == L';')
            {
                item.push_back(L';');
                ++offset;
                continue;
            }
            if (offset == lookIn.size() || lookIn[offset] == L';')
            {
                if (!item.empty())
                    stagedLookIn.push_back(item);
                item.clear();
            }
            else
                item.push_back(lookIn[offset]);
        }
        LookInList.swap(stagedLookIn);

        // read the times
        UseMinTime = UseMaxTime = FALSE; // default values
        std::wstring buffer = SPLGetDlgItemTextOwned(HWindow, IDC_MINTIME);
        if (!buffer.empty())
        {
            if (!ParseRegedtFindTime(buffer, false, MinTime))
            {
                SG->SalMessageBox(GetParent(), LoadStrW(IDS_BADTIMEFORMAT).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK);
                ti.ErrorOn(IDC_MINTIME);
                return;
            }
            UseMinTime = TRUE;
        }

        buffer = SPLGetDlgItemTextOwned(HWindow, IDC_MAXTIME);
        if (!buffer.empty())
        {
            if (!ParseRegedtFindTime(buffer, true, MaxTime))
            {
                SG->SalMessageBox(GetParent(), LoadStrW(IDS_BADTIMEFORMAT).c_str(), LoadStrW(IDS_ERROR).c_str(), MB_OK);
                ti.ErrorOn(IDC_MAXTIME);
                return;
            }
            UseMaxTime = TRUE;
        }
    }
}

void CFindDialog::OnActionInput()
{
    CDialogEx::OnActionInput();
    Destination.Capture();
}

const wchar_t* CFindDialog::ActionContext() const
{
    const auto focus = GetFocus();
    return List && (focus == List->HWindow || IsChild(List->HWindow, focus)) ? L"find.results" : L"find";
}

sally::plugin_actions::ActionState::Fields CFindDialog::ActionSnapshot()
{
    auto fields = sally::plugin_actions::DialogActionWindow::Controls(HWindow,
        {IDC_PATTERN, IDC_LOOKIN, IDC_OPTIONS, IDC_SUBDIRS, IDC_KEYS, IDC_VALUES,
         IDC_DATA, IDC_HEX, IDC_CASE, IDC_WHOLEWORDS, IDC_REGEXP, IDC_MINTIME, IDC_MAXTIME});
    AppendEditSelections(fields, {IDC_PATTERN, IDC_LOOKIN});
    fields.push_back({0xeff5u, static_cast<std::uint64_t>(SearchInProgress), {}});
    fields.push_back({0xeff6u, Destination.Token(), {}});
    if (List)
    {
        auto rows = List->ActionSnapshot();
        fields.insert(fields.end(), rows.begin(), rows.end());
    }
    return fields;
}

bool CFindDialog::ActionAvailable(unsigned command)
{
    if (command == sally::regedt_actions::FindStart) return !SearchInProgress && HasSearchDomain();
    if (command == sally::regedt_actions::FindStop) return SearchInProgress && CancelEvent && !Stopped;
    if (command == CMD_FINDFOCUS) return List && ListView_GetSelectedCount(List->HWindow) > 0 && (!Destination.Supported() || Destination.Token());
    return CDialogEx::ActionAvailable(command);
}

SallyActionStatusV1 CFindDialog::ExecuteAction(unsigned command)
{
    if (!ActionAvailable(command)) return SALLY_ACTION_UNAVAILABLE;
    if (command == sally::regedt_actions::FindStart)
    {
        if (!ValidateData() || !TransferData(ttDataFromWindow)) return SALLY_ACTION_UNAVAILABLE;
        StartSearch();
        return SALLY_ACTION_OK;
    }
    if (command == sally::regedt_actions::FindStop)
    {
        if (IsIconic(HWindow) && MinBeepWhenDone) MessageBeep(0);
        StopSearch();
        return SALLY_ACTION_OK;
    }
    return CDialogEx::ExecuteAction(command);
}

INT_PTR
CFindDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    try
    {
    if (uMsg == WM_COMMAND && LOWORD(wParam) == IDOK && ForwardedAction != IDOK)
    {
        Commands.Route(SearchInProgress ? sally::regedt_actions::FindStop : sally::regedt_actions::FindStart);
        return TRUE;
    }
    if (RouteAction(uMsg, wParam)) return TRUE;
    SLOW_CALL_STACK_MESSAGE4("CFindDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                             wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        //DialogStackPush(HWindow);

        //InstallWordBreakProc(GetDlgItem(HWindow, IDC_PATTERN), TRUE); // install WordBreakProc into the combo box

        // assign an icon to the window
        HICON findIcon = NULL;
        HINSTANCE iconsDLL = NULL;
        if (WindowsVistaAndLater)
            iconsDLL = LoadLibraryExW(L"imageres.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
        else
            iconsDLL = LoadLibraryExW(L"shell32.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
        if (iconsDLL != NULL)
        {
            if (WindowsVistaAndLater)
                findIcon = LoadIcon(iconsDLL, MAKEINTRESOURCE(8));
            else
                findIcon = LoadIcon(iconsDLL, MAKEINTRESOURCE(134));
        }
        if (findIcon == NULL)
            findIcon = LoadIcon(DLLInstance, MAKEINTRESOURCE(IDI_FIND));
        SendMessage(HWindow, WM_SETICON, ICON_BIG, (LPARAM)findIcon);
        if (iconsDLL != NULL)
            FreeLibrary(iconsDLL);

        // construct the list view
        List = new CFoundFilesListView(this);
        if (List == NULL)
        {
            TRACE_E("Low memory");
            PostMessage(HWindow, WM_CLOSE, 0, 0);
            break;
        }

        List->AttachToControl(HWindow, IDC_RESULTS);

        // create the status bar
        //StatusBar = CStatusBar::Create(HWindow, IDC_STATUS);
        StatusBar = new CStatusBar();
        if (StatusBar == NULL)
        {
            TRACE_E("Low memory");
            PostMessage(HWindow, WM_CLOSE, 0, 0);
            break;
        }
        StatusBar->CreateEx(0,
                            CWINDOW_CLASSNAME,
                            (LPCWSTR)NULL,
                            WS_CHILD | WS_VISIBLE,
                            0, 0, 0, 0,
                            HWindow,
                            (HMENU)IDC_STATUS,
                            DLLInstance,
                            StatusBar);

        // load the parameters for laying out the window
        GetLayoutParams();

        if (DialogWidth != -1 && DialogHeight != -1)
        {
            SetWindowPos(HWindow, NULL, 0, 0, DialogWidth, DialogHeight, SWP_NOMOVE | SWP_NOZORDER);
            if (Maximized)
                ShowWindow(HWindow, SW_MAXIMIZE);
        }

        LayoutControls(TRUE);
        List->InitColumns();

        ListView_SetItemCount(List->HWindow, 0);

        //CenterWindow(HWindow, SG->GetMainWindowHWND(), TRUE);

        // changing the window position triggers message dispatching, so objects constructed earlier must already exist, otherwise it threw an exception
        if (AlwaysOnTop)
            SetWindowPos(HWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

        break;
    }

    case WM_SIZE:
    {
        LayoutControls(FALSE);
        break;
    }

    case WM_GETMINMAXINFO:
    {
        LPMINMAXINFO lpmmi = (LPMINMAXINFO)lParam;
        lpmmi->ptMinTrackSize.x = MinDlgW;
        lpmmi->ptMinTrackSize.y = GetMinDlgH();
        break;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDOK:
        {
            if (SearchInProgress) // is this Stop?
            {
                if (IsIconic(HWindow))
                {
                    if (MinBeepWhenDone)
                        MessageBeep(0);
                }
                StopSearch();
                return TRUE;
            }
            else // no, this is Start
            {
                if (!ValidateData() || !TransferData(ttDataFromWindow))
                    return TRUE;
                StartSearch();
                return TRUE;
            }
        }

        case IDCANCEL:
        {
            if (SearchInProgress)
            {
                StopSearch();
                return TRUE;
            }
            break;
        }

        case IDC_PATTERN:
        {
            if (HIWORD(wParam) == CBN_SETFOCUS || HIWORD(wParam) == CBN_KILLFOCUS)
                UpdateStatusText();
            break;
        }

        case IDC_KEYS:
        case IDC_VALUES:
        case IDC_DATA:
            if (!SearchInProgress)
                EnableWindow(GetDlgItem(HWindow, IDOK), HasSearchDomain());
            break;

        case IDC_OPTIONS:
        {
            ShowOptions = SendMessage((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED;
            LayoutControls(TRUE);
            break;
        }

        case IDC_HEX:
        {
            if (SendMessage((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED)
            {
                SendDlgItemMessage(HWindow, IDC_CASE, BM_SETCHECK, BST_CHECKED, 0);
                SendDlgItemMessage(HWindow, IDC_WHOLEWORDS, BM_SETCHECK, BST_UNCHECKED, 0);
            }
            EnableControls(TRUE);
            break;
        }

        case IDC_REGEXP:
        {
            if (SendMessage((HWND)lParam, BM_GETCHECK, 0, 0) == BST_CHECKED)
            {
                SendDlgItemMessage(HWindow, IDC_HEX, BM_SETCHECK, BST_UNCHECKED, 0);
            }
            EnableControls(TRUE);
            break;
        }

        case CMD_FINDFOCUS:
        {
            int count = ListView_GetSelectedCount(List->HWindow);
            if (count == 0)
                break;

            int index = -1;
            index = ListView_GetNextItem(List->HWindow, index, LVNI_SELECTED);
            if (index != -1)
            {
                CFoundFilesData* data = List->At(index);

                // check whether it exists; the probe needs the found key's own
                // path, but MID_FOCUS (menu.cpp) wants the folder that CONTAINS
                // the item plus the item's name, so the two stay separate
                const std::wstring focusPathW = L"\\" + data->Path;
                std::wstring pathW = focusPathW;
                if (data->IsDir)
                    SPLSalPathAppendOwned(pathW, data->Name.c_str());

                WCHAR* key;
                int root;
                if (ParseFullPath(pathW.data(), key, root))
                {
                    HKEY hKey;
                    int ret = RegOpenKeyExW(PredefinedHKeys[root].HKey, key,
                                            0, KEY_QUERY_VALUE, &hKey);
                    if (ret == ERROR_SUCCESS && !data->IsDir)
                    {
                        DWORD existType;
                        ret = RegQueryValueExW(hKey,
                                               data->Default ? NULL : data->Name.c_str(), 0, &existType, NULL, 0);
                    }

                    if (ret != ERROR_FILE_NOT_FOUND)
                    {
                        if (!InterfaceForMenuExt.PostFocusCommand(focusPathW.c_str(), data->Name.c_str(), &Destination))
                            SG->SalMessageBox(HWindow, LoadStrW(IDS_BUSY).c_str(), LoadStrW(IDS_PLUGINNAME).c_str(),
                                              MB_ICONINFORMATION);
                    }
                    else
                    {
                        TRACE_I("RET=" << ret);
                        ErrorL(ret, IDS_OPEN); //TODO
                    }
                }
            }

            break;
        }
        }
    }

    case WM_NOTIFY:
    {
        if (wParam == IDC_RESULTS)
        {
            switch (((LPNMHDR)lParam)->code)
            {
            case NM_DBLCLK:
            {
                Commands.Route(CMD_FINDFOCUS);
                break;
            }

            case NM_RCLICK:
            {
                DWORD pos = GetMessagePos();
                //OnCtxMenu(GET_X_LPARAM(pos), GET_Y_LPARAM(pos));
                break;
            }

            case LVN_COLUMNCLICK:
            {
                int subItem = ((NM_LISTVIEW*)lParam)->iSubItem;
                if (subItem != CI_DATA && subItem < 7)
                    List->SortItems(subItem);
                break;
            }

            case LVN_GETDISPINFOW:
            {
                NMLVDISPINFOW* info = (NMLVDISPINFOW*)lParam;
                CFoundFilesData* item = List->At(info->item.iItem);
                if (info->item.mask & LVIF_IMAGE)
                {
                    if (item->IsDir)
                    {
                        info->item.iImage = 0;
                    }
                    else
                    {
                        switch (item->Type)
                        {
                        case REG_EXPAND_SZ:
                        case REG_MULTI_SZ:
                        case REG_SZ:
                            info->item.iImage = 1;
                            break;

                        case REG_BINARY:
                        case REG_DWORD:
                        case REG_DWORD_BIG_ENDIAN:
                        case REG_QWORD:
                        case REG_LINK:
                        case REG_RESOURCE_LIST:
                        case REG_FULL_RESOURCE_DESCRIPTOR:
                        case REG_RESOURCE_REQUIREMENTS_LIST:
                            info->item.iImage = 2;
                            break;

                        case REG_NONE:
                        default:
                            info->item.iImage = 3;
                        }
                    }
                }
                if (info->item.mask & LVIF_TEXT)
                    info->item.pszText = const_cast<LPWSTR>(
                        item->GetText(info->item.iSubItem, LVItemTextBuffer));
                break;
            }

            case LVN_ITEMCHANGED:
            {
                if (!SearchInProgress)
                    UpdateStatusText();
                break;
            }

            case LVN_KEYDOWN:
            {
                NMLVKEYDOWN* kd = (NMLVKEYDOWN*)lParam;
                BOOL controlPressed = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                BOOL altPressed = (GetKeyState(VK_MENU) & 0x8000) != 0;
                BOOL shiftPressed = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                DWORD cmd = 0;
                switch (kd->wVKey)
                {
                case VK_RETURN:
                {
                    //if (!controlPressed && !altPressed && !shiftPressed) cmd = CM_OPEN;
                    //if (controlPressed && !altPressed && !shiftPressed) cmd = CM_EXACTSEARCH;
                    break;
                }

                case VK_SPACE:
                {
                    if (!controlPressed && !altPressed && !shiftPressed)
                        cmd = CMD_FINDFOCUS;
                    break;
                }

                case VK_INSERT:
                {
                    //if (!controlPressed && altPressed && !shiftPressed) cmd = CM_COPYFULLNAME;
                    //if (!controlPressed && altPressed && shiftPressed) cmd = CM_COPYFILENAME;
                    //if (controlPressed && altPressed && !shiftPressed) cmd = CM_COPYFULLPATH;
                    break;
                }

                case VK_F10:
                    if (!shiftPressed)
                        break;
                case VK_APPS:
                {
                    POINT pt;
                    List->GetContextMenuPos(&pt);
                    //OnCtxMenu(pt.x, pt.y);
                    break;
                }
                }
                if (cmd != 0 && !Commands.Connected())
                    Commands.Route(cmd);
            }
            }
        }
        break;
    }

    case WM_TIMER:
    {
        if (wParam == 60991) { PostMessageW(HWindow, WM_USER_SEARCH_FINISHED, 0, 0); return TRUE; }
        if ((int)(GetTickCount() - NextUpdate) > 0 && List->GetCount() > FoundVisibleCount)
        {
            UpdateListViewItems();
        }
        return TRUE;
    }

    case WM_SYSCOLORCHANGE:
    {
        PluginDarkMode_ApplyListTreeThemeRecursive(HWindow);
        break;
    }

    case WM_USER_ADDFILE:
    {
        UpdateListViewItems();
        return TRUE;
    }

    case WM_USER_BUTTONS:
    {
        if (lParam)
        {
            PostMessage(GetDlgItem(HWindow, IDOK), BM_SETSTYLE, BS_PUSHBUTTON, MAKELPARAM(TRUE, 0));
        }
        else
        {
            if (wParam)
            {
                //SendMessage(HWindow, DM_SETDEFID, GetDlgCtrlID((HWND)wParam), 0);
                PostMessage((HWND)wParam, BM_SETSTYLE, BS_DEFPUSHBUTTON, MAKELPARAM(TRUE, 0));
            }
            else
            {
                SendMessage(HWindow, DM_SETDEFID, IDOK, 0);
                PostMessage(GetDlgItem(HWindow, IDOK), BM_SETSTYLE, BS_DEFPUSHBUTTON, MAKELPARAM(TRUE, 0));
            }
        }
        return TRUE;
    }

    case WM_USER_SEARCH_FINISHED:
    {
        // A completion message precedes the worker's C++/DLL return frames.
        // Keep the dialog and its borrowed cancellation/source data until the
        // retained kernel handle has actually signalled.
        if (!SearchWorkers.WaitForExit(2000, true))
        {
            SetTimer(HWindow, 60991, 100, NULL);
            return TRUE;
        }
        KillTimer(HWindow, 60991);
        SearchInProgress = FALSE;
        SetWindowTextW(GetDlgItem(HWindow, IDOK), LangStr(IDS_START).c_str());
        CloseHandle(CancelEvent); CancelEvent = NULL;
        UpdateListViewItems();
        //UpdateStatusText();
        EnableControls(TRUE);
        KillTimer(HWindow, IDT_REFRESH_LISTVIEW);

        if (CloseWhenSearchFinishes)
            DestroyWindow(HWindow);
        else
        {
            BOOL b = IsIconic(HWindow);
            if (b && MinBeepWhenDone)
                MessageBeep(0);
            if (Stopped)
                StatusBar->SetBase(LoadStrW(IDS_STOPPED).c_str());
            else
                UpdateStatusText(TRUE);
        }
        return TRUE;
    }

    case WM_CLOSE:
    {
        if (SearchInProgress)
        {
            StopSearch();
            CloseWhenSearchFinishes = TRUE;
            return TRUE;
        }
        DestroyWindow(HWindow);
        return TRUE;
    }

    case WM_DESTROY:
    {
        if (SearchInProgress)
            TRACE_E("This should not have happened");

        // save the window dimensions
        WINDOWPLACEMENT wndpl;
        wndpl.length = sizeof(WINDOWPLACEMENT);
        if (GetWindowPlacement(HWindow, &wndpl))
        {
            DialogWidth = wndpl.rcNormalPosition.right - wndpl.rcNormalPosition.left;
            DialogHeight = wndpl.rcNormalPosition.bottom - wndpl.rcNormalPosition.top;
            Maximized = wndpl.showCmd == SW_SHOWMAXIMIZED;
        }

        // release the handle; otherwise the ListView would take it to hell with it
        ListView_SetImageList(List->HWindow, NULL, LVSIL_SMALL);

        // free the data before the window closes, otherwise the Salamander thread
        // could take us down before it finishes
        List->DestroyMembers();
        ListView_SetItemCountEx(List->HWindow, 0, 0);

        // DialogStackPop();

        if (ZeroOnDestroy != NULL)
            *ZeroOnDestroy = NULL;
        break;
    }
    }
    return CDialogEx::DialogProc(uMsg, wParam, lParam);
    }
    catch (...)
    {
        Error(IDS_LOWMEM);
        return FALSE;
    }
}

unsigned
CFindDialogThread::Body()
{
    CFindDialog* dlg = NULL;
    HWND wnd = NULL;
    try
    {
    CALL_STACK_MESSAGE1("CFindDialogThread::Body()");
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

    dlg = new CFindDialog(LookIn.c_str());
    if (!dlg)
        return Error(IDS_LOWMEM);

    wnd = dlg->Create();
    if (!wnd)
    {
        TRACE_E("Failed to create CFindDialog");
        delete dlg;
        return 0;
    }
    dlg->SetZeroOnDestroy(&dlg); // the pointer will be cleared during WM_DESTROY
                                 // protection against accessing an invalid pointer
                                 // from the message loop after the window is destroyed

    SetForegroundWindow(wnd);

    if (!WindowQueue.Add(new CWindowQueueItem(wnd)))
    {
        TRACE_E("Low memory");
        DestroyWindow(wnd);
    }

    MSG msg;
    BOOL haveMSG = FALSE; // FALSE means GetMessageW() should be called in the loop condition
    while (IsWindow(wnd))
    {
        if (!haveMSG && GetMessageW(&msg, NULL, 0, 0) <= 0) msg.message = WM_QUIT;
        haveMSG = FALSE;
        if (msg.message == WM_QUIT)
        {
            SendMessageW(wnd, WM_CLOSE, 0, 0);
            continue;
        }

        if (!IsDialogMessage(wnd, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        if (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
        {
            haveMSG = TRUE; // we have a message; process it without calling GetMessageW()
        }
        else // if there is no message in the queue, perform idle processing
        {
            if (dlg != NULL)
                dlg->OnEnterIdle();
        }
    }

    WindowQueue.Remove(wnd);

    return 0;
    }
    catch (...)
    {
        if (wnd && IsWindow(wnd))
        {
            SendMessageW(wnd, WM_CLOSE, 0, 0);
            // An exception must preserve the same owner-thread teardown as a
            // normal close. No DLL/thread exit may race a borrowed FindDialog.
            MSG cleanup{};
            while (IsWindow(wnd))
            {
                const auto status = GetMessageW(&cleanup, NULL, 0, 0);
                if (status <= 0 || cleanup.message == WM_QUIT) { SendMessageW(wnd, WM_CLOSE, 0, 0); continue; }
                TranslateMessage(&cleanup); DispatchMessageW(&cleanup);
            }
            WindowQueue.Remove(wnd);
        }
        else
            delete dlg;
        Error(IDS_LOWMEM);
        return 0;
    }
}
