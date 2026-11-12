// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "toolbar_images.h"
#include "copy_command.h"

using namespace std;

// ****************************************************************************
//
// CMainWindow
//

HCURSOR HWaitCursor;

HPALETTE Palette = NULL; // palette for a 256-color display
BOOL UsePalette = FALSE; // TRUE when we only have 256 colors available

CBandParams BandsParams[2];

LPCWSTR MAINWINDOW_CLASSNAME = L"SFC Window Class";

// Wide. Its two callers had a wide path in scope the whole time (Path1WStr, and
// SpawnWorker's own path1W parameter) and were reaching past it for the narrow copy.
static const wchar_t* FindFileNameForMainWindow(const wchar_t* path)
{
    if (path == NULL)
        return L"";

    const wchar_t* name = path;
    for (const wchar_t* cursor = path; *cursor != 0; ++cursor)
    {
        if (*cursor == L'\\' || *cursor == L'/')
            name = cursor + 1;
    }
    return name;
}

static bool GetDroppedFilePath(HDROP drop, UINT index, std::wstring& path)
{
    path.clear();
    const UINT length = DragQueryFileW(drop, index, NULL, 0);
    if (length == 0)
        return false;
    std::vector<wchar_t> buffer(static_cast<size_t>(length) + 1, L'\0');
    if (DragQueryFileW(drop, index, buffer.data(),
                       static_cast<UINT>(buffer.size())) != length)
        return false;
    path.assign(buffer.data(), length);
    return true;
}

CMainWindow::CMainWindow(const wchar_t* path1, const wchar_t* path2,
                         CCompareOptions* options, UINT showCmd,
                         const CFilecompPathContext* pathContext)
    : CWindow(ooStatic)
{
    CALL_STACK_MESSAGE1("CMainWindow::CMainWindow(, , )");
    Path1WStr = path1 ? path1 : L"";
    Path2WStr = path2 ? path2 : L"";
    PathContext = pathContext ? *pathContext : CaptureFilecompPathContext(*SG, *gPathService, FilecompInitialDirectory(Path1WStr));
    FileView[fviLeft] = NULL;
    FileView[fviRight] = NULL;
    HToolbar = NULL;
    ToolbarImages = NULL;
    Active = 0;
    Initialized = FALSE;
    SelectedDifference = -1;
    DataValid = FALSE;
    FirstCompare = TRUE;
    Options = *options;
    DifferencesCount = 0;
    ViewMode = ::Configuration.ViewMode;
    ShowWhiteSpace = ::Configuration.ShowWhiteSpace;
    ShowCaret = FALSE;
    WorkerEvent = CreateEvent(NULL, TRUE, TRUE, NULL);
    OptionsChanged = FALSE;
    DetailedDifferences = ::Configuration.DetailedDifferences;
    InputEnabled = TRUE;
    OutOfRange = FALSE; // Used only in binary/hex view
    ShowCmd = showCmd;
    bOptionsChangedBeingHandled = FALSE;
}

CMainWindow::~CMainWindow()
{
    CALL_STACK_MESSAGE1("CMainWindow::~CMainWindow()");
    NamedActions.Close();
    DataValid = FALSE;
    if (WorkerEvent)
        CloseHandle(WorkerEvent);
    if (HWindow) MainWindowQueue.Remove(HWindow);
    if (ToolbarImages != NULL)
    {
        if (IsWindow(HToolbar))
            SendMessageW(HToolbar, TB_SETIMAGELIST, 0, 0);
        ImageList_Destroy(ToolbarImages);
    }
}

BOOL CMainWindow::Init()
{
    CALL_STACK_MESSAGE1("CMainWindow::Init()");
    RECT r;
    GetClientRect(HWindow, &r);
    Height = r.bottom;
    Width = r.right;
    PrevSplitProp = SplitProp = 0.5;
    HeaderHeight = EnvFontHeight + 4;

    TBBUTTON buttons[10] = {};
    int i;
    for (i = 0; i < SizeOf(buttons); i++)
    {
        buttons[i].fsStyle = TBSTYLE_BUTTON;

        switch (i)
        {
        case 0:
            buttons[i].iBitmap = 5;
            buttons[i].idCommand = CM_RECOMPARE;
            break;
        case 1:
            buttons[i].iBitmap = 0;
            buttons[i].idCommand = CM_COPY;
            break;
        case 7:
            buttons[i].fsStyle = TBSTYLE_SEP;
            break;
        case 8:
            buttons[i].iBitmap = 6;
            buttons[i].idCommand = CM_WORDWRAP;
            buttons[i].fsStyle = TBSTYLE_CHECK;
            break;
        case 9:
            buttons[i].iBitmap = 7;
            buttons[i].idCommand = CM_VIEW_HORIZONTAL;
            buttons[i].fsStyle = TBSTYLE_CHECK;
            break;
        case 2:
            buttons[i].iBitmap = 2;
            buttons[i].idCommand = 0;
            buttons[i].fsStyle = TBSTYLE_SEP;
            break;
        default:
            buttons[i].iBitmap = i - 2;
            buttons[i].idCommand = CM_COPY + i - 2;
        }
        buttons[i].fsState = TBSTATE_ENABLED;
        buttons[i].iString = 0;
    }
    HDC dc = GetDC(HWindow);
    const int iconSize = filecomp::ToolbarIconSize(dc != NULL ? GetDeviceCaps(dc, LOGPIXELSX) : 96);
    if (dc != NULL)
        ReleaseDC(HWindow, dc);
    HBITMAP bitmap = static_cast<HBITMAP>(LoadImageW(DLLInstance, MAKEINTRESOURCEW(IDB_TOOLBAR),
                                                    IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
    ToolbarImages = filecomp::CreateToolbarImages(bitmap, iconSize);
    if (bitmap != NULL)
        DeleteObject(bitmap);
    if (ToolbarImages == NULL || !filecomp::AppendToggleImages(ToolbarImages, iconSize))
        return FALSE;
    HToolbar = CreateWindowExW(0, TOOLBARCLASSNAMEW, L"",
                               WS_VISIBLE | WS_CHILD |
                                   WS_CLIPCHILDREN | WS_CLIPSIBLINGS |
                                   CCS_NORESIZE | CCS_NODIVIDER | CCS_NOPARENTALIGN |
                                   TBSTYLE_FLAT | TBSTYLE_TOOLTIPS,
                               0, 0, 0, 0, HWindow,
                               reinterpret_cast<HMENU>(IDC_TOOLBAR), DLLInstance, NULL);
    if (!HToolbar)
    {
        TRACE_E("Creating toolbar has failed; last error: " << GetLastError());
        return FALSE;
    }
    SendMessageW(HToolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SendMessageW(HToolbar, TB_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(ToolbarImages));
    SendMessageW(HToolbar, TB_SETBITMAPSIZE, 0, MAKELPARAM(iconSize, iconSize));
    if (!SendMessageW(HToolbar, TB_ADDBUTTONS, SizeOf(buttons), reinterpret_cast<LPARAM>(buttons)))
        return FALSE;
    SendMessageW(HToolbar, TB_AUTOSIZE, 0, 0);

    ComboBox = new CComboBox();
    if (!ComboBox)
        return Error(HWND(NULL), IDS_LOWMEM);
    if (!ComboBox->CreateEx(0,
                            L"ComboBox",
                            L"",
                            WS_CHILD | WS_VSCROLL | WS_CLIPSIBLINGS | WS_VISIBLE |
                                CBS_DROPDOWN | CBS_AUTOHSCROLL,
                            //CBS_DROPDOWNLIST,
                            0, 0, 150, Height / 2,
                            HWindow,             // parent
                            (HMENU)IDC_DIFFLIST, // id
                            DLLInstance,
                            ComboBox))
    {
        TRACE_E("CreateWindowEx has failed; last error: " << GetLastError());
        return FALSE;
    }
    HWND editHWnd = GetWindow(ComboBox->HWindow, GW_CHILD);
    SendMessage(editHWnd, EM_SETREADONLY, TRUE, 0);
    SendMessage(ComboBox->HWindow, WM_SETFONT, (WPARAM)EnvFont, FALSE);

    CComboBoxEdit* edit = new CComboBoxEdit();
    if (edit)
        edit->AttachToWindow(editHWnd);
    else
        TRACE_E("LOW MEMORY");

    Rebar = new CRebar();
    if (!Rebar)
        return Error(HWND(NULL), IDS_LOWMEM);
    if (!Rebar->CreateEx(WS_EX_TOOLWINDOW,
                         REBARCLASSNAME,
                         L"",
                         WS_VISIBLE | WS_BORDER | WS_CHILD |
                             WS_CLIPCHILDREN | WS_CLIPSIBLINGS |
                             RBS_VARHEIGHT | CCS_NODIVIDER |
                             RBS_BANDBORDERS | CCS_NOPARENTALIGN |
                             RBS_AUTOSIZE | RBS_DBLCLKTOGGLE,
                         0, 0, 0, 0,       // dummy
                         HWindow,          // parent
                         (HMENU)IDC_REBAR, // id
                         DLLInstance,
                         Rebar))
    {
        TRACE_EW(L"CreateWindowEx on " << REBARCLASSNAME);
        return FALSE;
    }

    // we do not want visual styles for the rebar
    if (SalGUI->DisableWindowVisualStyles(Rebar->HWindow))
    {
        // force WS_BORDER back in case it "disappeared"
        DWORD style = GetWindowLong(Rebar->HWindow, GWL_STYLE);
        style |= WS_BORDER;
        SetWindowLong(Rebar->HWindow, GWL_STYLE, style);
    }

    // Initialize and send the REBARINFO structure.
    REBARINFO rbi;
    rbi.cbSize = sizeof(REBARINFO); // Required when using this struct.
    rbi.fMask = 0;
    rbi.himl = (HIMAGELIST)NULL;
    if (!SendMessage(Rebar->HWindow, RB_SETBARINFO, 0, (LPARAM)&rbi))
        return NULL;

    REBARBANDINFO rbbi;
    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_STYLE | RBBIM_CHILD | RBBIM_CHILDSIZE |
                 RBBIM_ID;
    rbbi.fStyle = RBBS_GRIPPERALWAYS;
    rbbi.hwndChild = HToolbar;
    rbbi.wID = IDC_TOOLBAR;
    rbbi.cxMinChild = 0;
    rbbi.cyMinChild = HIWORD(SendMessage(HToolbar, TB_GETBUTTONSIZE, 0, 0));

    Rebar->InsertBand(-1, &rbbi);

    //SendMessage(Rebar->HWindow, RB_GETBANDBORDERS, (WPARAM)0, (LPARAM)&r);
    //rbbi.fMask  = RBBIM_SIZE;
    //rbbi.cx = size.cx + r.left;
    //SendMessage(Rebar->HWindow, RB_SETBANDINFO, (WPARAM)0, (LPARAM)&rbbi);

    rbbi.fMask = RBBIM_STYLE | RBBIM_CHILD | RBBIM_CHILDSIZE |
                 RBBIM_SIZE | RBBIM_ID | RBBIM_TEXT;
    std::wstring differencesW = LangStr(IDS_DIFFERENCES).c_str();
    rbbi.lpText = const_cast<LPWSTR>(differencesW.c_str());
    rbbi.hwndChild = ComboBox->HWindow;
    rbbi.wID = IDC_DIFFLIST;
    rbbi.cxMinChild = LOWORD(GetDialogBaseUnits()) * 4;
    GetWindowRect(ComboBox->HWindow, &r);
    rbbi.cyMinChild = r.bottom - r.top;
    //rbbi.cx         = 200;

    Rebar->InsertBand(-1, &rbbi);

    RestoreRebarLayout();

    RebarHeight = LONG(SendMessage(Rebar->HWindow, RB_GETBARHEIGHT, 0, 0)) + 4 + REBAR_BORDER;

    // create the window caption
    LeftHeader = new CFileHeaderWindow(L"");
    if (!LeftHeader)
        return Error(HWND(NULL), IDS_LOWMEM);
    if (!LeftHeader->CreateEx(WS_EX_STATICEDGE,
                              CWINDOW_CLASSNAME,
                              L"",
                              WS_VISIBLE | WS_CHILD,
                              0, 0, 0, 0,
                              HWindow, // parent
                              NULL,    // menu
                              DLLInstance,
                              LeftHeader))
    {
        TRACE_E("CreateWindowEx has failed; last error: " << GetLastError());
        return FALSE;
    }

    RightHeader = new CFileHeaderWindow(L"");
    if (!RightHeader)
        return Error(HWND(NULL), IDS_LOWMEM);
    if (!RightHeader->CreateEx(WS_EX_STATICEDGE,
                               CWINDOW_CLASSNAME,
                               L"",
                               WS_VISIBLE | WS_CHILD,
                               0, 0, 0, 0,
                               HWindow, // parent
                               NULL,    // menu
                               DLLInstance,
                               RightHeader))
    {
        TRACE_E("CreateWindowEx has failed; last error: " << GetLastError());
        return FALSE;
    }

    // create the file view windows
    LeftFileViewHWnd = CreateWindowEx(WS_EX_STATICEDGE,
                                      FILEVIEWWINDOW_CLASSNAME,
                                      L"",
                                      WS_VISIBLE | WS_CHILD | WS_VSCROLL | WS_HSCROLL,
                                      0, 0, 0, 0,
                                      HWindow,                 // parent
                                      (HMENU)IDC_LEFTFILEVIEW, // menu
                                      DLLInstance,
                                      NULL);
    if (!LeftFileViewHWnd)
    {
        TRACE_E("CreateWindowEx has failed; last error: " << GetLastError());
        return FALSE;
    }

    RightFileViewHWnd = CreateWindowEx(WS_EX_STATICEDGE,
                                       FILEVIEWWINDOW_CLASSNAME,
                                       L"",
                                       WS_VISIBLE | WS_CHILD | WS_VSCROLL | WS_HSCROLL,
                                       0, 0, 0, 0,
                                       HWindow,                  // parent
                                       (HMENU)IDC_RIGHTFILEVIEW, // menu
                                       DLLInstance,
                                       NULL);
    if (!RightFileViewHWnd)
    {
        TRACE_E("CreateWindowEx has failed; last error: " << GetLastError());
        return FALSE;
    }

    // disable the scrollbars
    EnableScrollBar(LeftFileViewHWnd, SB_BOTH, ESB_DISABLE_BOTH);
    EnableScrollBar(RightFileViewHWnd, SB_BOTH, ESB_DISABLE_BOTH);

    // create the split bar
    SplitBar = new CSplitBarWindow(Configuration.HorizontalView ? sbHorizontal : sbVertical);
    if (!SplitBar)
        return Error(HWND(NULL), IDS_LOWMEM);
    if (!SplitBar->Create(SPLITBARWINDOW_CLASSNAME,
                          L"",
                          WS_VISIBLE | WS_CHILD,
                          0, 0, 0, 0,
                          HWindow, // parent
                          NULL,    // menu
                          DLLInstance,
                          SplitBar))
    {
        TRACE_E("CreateWindowEx has failed; last error: " << GetLastError());
        return FALSE;
    }

    UpdateToolbarButtons(UTB_ALL);

    if (InputEnabled)
        DragAcceptFiles(HWindow, TRUE);

    Initialized = TRUE;

    // ensure the worker thread gets started
    PostMessage(HWindow, WM_COMMAND, CM_RECOMPARE, 0);

    // activate the main window
    PostMessage(HWindow, WM_USER_ACTIVATEWINDOW, 0, 0);

    return TRUE;
}

void CMainWindow::EnableInput(BOOL enable)
{
    CALL_STACK_MESSAGE2("CMainWindow::EnableInput(%d)", enable);
    NamedActions.Invalidate();
    InputEnabled = enable;
    EnableWindow(LeftFileViewHWnd, enable);
    EnableWindow(RightFileViewHWnd, enable);
    EnableWindow(ComboBox->HWindow, enable);
    UpdateToolbarButtons(UTB_ALL | (enable ? 0 : UTB_FORCEDISABLE));
    if (enable)
        SetFocus(LeftFileViewHWnd);
    // a disabled window must not accept drag&drop requests
    DragAcceptFiles(HWindow, enable);
}

void CMainWindow::LayoutChilds()
{
    CALL_STACK_MESSAGE1("CMainWindow::LayoutChilds()");
    HDWP hdwp = BeginDeferWindowPos(6);
    if (hdwp)
    {
        LONG splitPos, height;

        if (sbVertical == SplitBar->GetType())
        {
            splitPos = (LONG)(SplitProp * Width - 1);
            if (splitPos < 2)
                splitPos = 2;
            if (splitPos > Width - 5)
                splitPos = Width - 5;
            height = 0;
        }
        else
        {
            height = Height - RebarHeight - 2 * HeaderHeight - 2;
            splitPos = (LONG)(SplitProp * height - 1);
            if (splitPos < 2)
                splitPos = 2;
            if (splitPos > height - 5)
                splitPos = height - 5;
        }
        hdwp = DeferWindowPos(hdwp, Rebar->HWindow, 0, 0, 0, Width, RebarHeight, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
        if (sbVertical == SplitBar->GetType())
        {
            hdwp = DeferWindowPos(hdwp, LeftHeader->HWindow, 0, 0, RebarHeight, splitPos, HeaderHeight, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
            hdwp = DeferWindowPos(hdwp, RightHeader->HWindow, 0, splitPos + 3, RebarHeight, Width - splitPos - 3, HeaderHeight, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
            hdwp = DeferWindowPos(hdwp, LeftFileViewHWnd, 0, 0, RebarHeight + HeaderHeight + 2, splitPos, Height - HeaderHeight - RebarHeight - 2, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
            hdwp = DeferWindowPos(hdwp, RightFileViewHWnd, 0, splitPos + 3, RebarHeight + HeaderHeight + 2, Width - splitPos - 3, Height - HeaderHeight - RebarHeight - 2, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
            hdwp = DeferWindowPos(hdwp, SplitBar->HWindow, 0, splitPos, RebarHeight, 3, Height - RebarHeight, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
        }
        else
        {
            hdwp = DeferWindowPos(hdwp, LeftHeader->HWindow, 0, 0, RebarHeight, Width, HeaderHeight, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
            hdwp = DeferWindowPos(hdwp, RightHeader->HWindow, 0, 0, RebarHeight + HeaderHeight + 2 + splitPos + 3, Width, HeaderHeight, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
            hdwp = DeferWindowPos(hdwp, LeftFileViewHWnd, 0, 0, RebarHeight + HeaderHeight + 2, Width, splitPos, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
            hdwp = DeferWindowPos(hdwp, RightFileViewHWnd, 0, 0, RebarHeight + 2 * HeaderHeight + 2 + splitPos + 3, Width, height - splitPos - 3, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
            hdwp = DeferWindowPos(hdwp, SplitBar->HWindow, 0, 0, RebarHeight + HeaderHeight + 2 + splitPos, Width, 3, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER);
        }
        EndDeferWindowPos(hdwp);
        if (DataValid)
        {
            FileView[fviLeft]->UpdateScrollBars();
            FileView[fviRight]->UpdateScrollBars();
        }
    }
}

void CMainWindow::SelectDifference(int i, int cmd, BOOL setSel, BOOL center)
{
    CALL_STACK_MESSAGE2("CMainWindow::SelectDifference(%d)", i);
    if (!DataValid)
        return;
    if (FileView[fviLeft]->Is(fvtText))
    {
        if (i < 0 || i >= DifferencesCount)
        {
            if (!DifferencesCount)
                return;
            i = DifferencesCount - 1;
        }
        int len = int(ChangesLengths[i]);
        ((CTextFileViewWindowBase*)FileView[fviLeft])->SelectDifference(int(ChangesToLines[ViewMode][i]), len, center);
        ((CTextFileViewWindowBase*)FileView[fviRight])->SelectDifference(int(ChangesToLines[ViewMode][i]), len, center);
        if (setSel)
            SendMessage(ComboBox->HWindow, CB_SETCURSEL, i, 0);
        SelectedDifference = i;
        UpdateToolbarButtons(UTB_DIFFSSELECTION);
    }
    else
    {
        QWORD offset;
        QWORD length = 0;

        //if (DifferencesCount && (i < 0 || i >= DifferencesCount)) i = DifferencesCount - 1;

        if (i < 0 && int(Changes.size()) < MaxBinChanges)
            i = int(Changes.size()) - 1;

        if (i >= 0 && i < int(Changes.size()) && !OutOfRange)
        {
            offset = Changes[i].Offset;
            length = Changes[i].Length;
        }
        else
        {
            if (i < 0 || Changes.empty() || OutOfRange || Changes.size() >= MaxBinChanges)
            {
                OutOfRange = TRUE;
                length = ((CHexFileViewWindow*)FileView[fviLeft])->FindDifference(cmd, &offset);
            }
        }

        if (length)
        {
            ((CHexFileViewWindow*)FileView[fviLeft])->SelectDifference(offset, length, center);
            ((CHexFileViewWindow*)FileView[fviRight])->SelectDifference(offset, length, center);

            if (OutOfRange)
                SelectedDifference = FindDifference(offset);
            else
                SelectedDifference = i;

            if (SelectedDifference == -1)
            {
                OutOfRange = TRUE;
                wchar_t countText[32];
                wchar_t offsetText[32];
                const std::wstring fmt = SPLExpandPluralStringOwned(
                    SG, SPLLoadStrOwned(SG, HLanguage, IDS_BINREPORT2).c_str(), 1,
                    &CQuadWord().SetUI64(length));
                _ui64tow_s(length, countText, _countof(countText), 10);
                _snwprintf_s(offsetText, _countof(offsetText), _TRUNCATE, L"%0*I64X",
                             FileView[fviLeft]->GetLineNumDigits(), offset);
                const std::wstring report = SPLFormatStringOwned(
                    fmt.c_str(), countText, offsetText);
                SendMessageW(ComboBox->HWindow, WM_SETTEXT, 0,
                             (LPARAM)report.c_str());
                SendMessage(GetWindow(ComboBox->HWindow, GW_CHILD), EM_SETSEL, 0, -1);
            }
            else
            {
                OutOfRange = FALSE;
                if (setSel)
                    SendMessage(ComboBox->HWindow, CB_SETCURSEL, SelectedDifference, 0);
            }
        }
        UpdateToolbarButtons(UTB_DIFFSSELECTION);
    }
}

void CMainWindow::SelectDifferenceByLine(int line, BOOL center)
{
    CALL_STACK_MESSAGE2("CMainWindow::SelectDifferenceByLine(%d)", line);
    int i = int(LinesToChanges[line]);
    if (i != -1)
        SelectDifference(i, 0, TRUE, center);
}

BOOL CMainWindow::GetDifferenceRange(int line, int* start, int* end)
{
    CALL_STACK_MESSAGE2("CMainWindow::GetDifferenceRange(%d, , )", line);
    int i = int(LinesToChanges[line]);
    if (i == -1)
        return FALSE;
    *start = int(ChangesToLines[ViewMode][i]);
    *end = *start + int(ChangesLengths[i]) - 1;
    return TRUE;
}

void CMainWindow::SelectDifferenceByOffset(QWORD offset, BOOL center)
{
    CALL_STACK_MESSAGE1("CMainWindow::SelectDifferenceByOffset()");

    if (Changes.size() == 0 ||
        Changes[Changes.size() - 1].Offset +
                Changes[Changes.size() - 1].Length <=
            offset)
        return;

    int l = 0;
    int r = int(Changes.size()) - 1;
    int mid;

    while (l <= r)
    {
        mid = ((l + r) / 2);

        if (Changes[mid].Offset <= offset &&
            Changes[mid].Offset + Changes[mid].Length > offset)
        {
            OutOfRange = FALSE;
            SelectDifference(mid, 0, TRUE, center);
            return; // found it
        }
        if (Changes[mid].Offset < offset)
            l = mid + 1;
        else
            r = mid - 1;
    }
}

int CMainWindow::FindDifference(QWORD offset)
{
    CALL_STACK_MESSAGE1("CMainWindow::FindDifference()");
    if (Changes.size() == 0 ||
        Changes[Changes.size() - 1].Offset < offset)
        return -1;

    int l = 0;
    int r = int(Changes.size()) - 1;
    int mid;

    // we know it is there; keep searching until we find it
    while (1)
    {
        mid = ((l + r) / 2);

        if (Changes[mid].Offset == offset)
            return mid;
        if (Changes[mid].Offset < offset)
            l = mid + 1;
        else
            r = mid - 1;
    }
}

BOOL CMainWindow::EnableToolbarButton(UINT cmd, BOOL enable)
{
    CALL_STACK_MESSAGE3("CMainWindow::EnableToolbarButton(0x%X, %d)", cmd, enable);
    if (SendMessage(HToolbar, TB_ISBUTTONENABLED, cmd, 0) == enable)
        return TRUE;
    return SendMessage(HToolbar, TB_ENABLEBUTTON, cmd, enable) != 0;
}

void CMainWindow::UpdateToolbarButtons(DWORD flags)
{
    CALL_STACK_MESSAGE2("CMainWindow::UpdateToolbarButtons(0x%X)", flags);
    if (flags & (UTB_TEXTSELECTION | UTB_DIFFSSELECTION)) NamedActions.Invalidate();
    HMENU menu = GetMenu(HWindow);
    if (DataValid && (flags & UTB_FORCEDISABLE) == 0)
    {
        if (flags & UTB_TEXTSELECTION)
        {
            BOOL bIsSelection = FileView[fviLeft]->IsSelected() || FileView[fviRight]->IsSelected();
            EnableToolbarButton(CM_COPY, bIsSelection);
            EnableMenuItem(menu, CM_COPY, bIsSelection ? (MF_BYCOMMAND | MF_ENABLED) : (MF_BYCOMMAND | MF_GRAYED));
        }
        if (flags & UTB_DIFFSSELECTION)
        {
            EnableToolbarButton(CM_FIRSTDIFF, SelectedDifference != 0 && SelectedDifference != -1 || OutOfRange);
            EnableToolbarButton(CM_PREVDIFF, SelectedDifference != 0 && SelectedDifference != -1 || OutOfRange);
            EnableToolbarButton(CM_NEXTDIFF, DifferencesCount != 0 && SelectedDifference != DifferencesCount - 1);
            EnableToolbarButton(CM_LASTDIFF, DifferencesCount != 0 && SelectedDifference != DifferencesCount - 1);
            EnableMenuItem(menu, CM_FIRSTDIFF, MF_BYCOMMAND | (SelectedDifference != 0 && SelectedDifference != -1 || OutOfRange ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(menu, CM_PREVDIFF, MF_BYCOMMAND | (SelectedDifference != 0 && SelectedDifference != -1 || OutOfRange ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(menu, CM_NEXTDIFF, MF_BYCOMMAND | ((DifferencesCount != 0 && SelectedDifference != DifferencesCount - 1) ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(menu, CM_LASTDIFF, MF_BYCOMMAND | ((DifferencesCount != 0 && SelectedDifference != DifferencesCount - 1) ? MF_ENABLED : MF_GRAYED));
        }
        if (flags & UTB_MENU)
        {
            bool bHorizontalView = SplitBar->GetType() == sbHorizontal;

            CheckMenuItem(menu, CM_VIEW_HORIZONTAL, bHorizontalView ? (MF_BYCOMMAND | MF_CHECKED) : (MF_BYCOMMAND | MF_UNCHECKED));
            if (bHorizontalView)
            {
                ModifyMenuW(menu, CM_MAXLEFTVIEW, MF_BYCOMMAND | MF_STRING, CM_MAXLEFTVIEW, LangStr(IDS_MAXTOPVIEW).c_str());
                ModifyMenuW(menu, CM_MAXRIGHTVIEW, MF_BYCOMMAND | MF_STRING, CM_MAXRIGHTVIEW, LangStr(IDS_MAXBOTTOMVIEW).c_str());
            }
            EnableMenuItem(menu, CM_RECOMPARE, MF_BYCOMMAND | MF_ENABLED);
            EnableToolbarButton(CM_RECOMPARE, TRUE);
            if (FileView[fviLeft] == NULL || FileView[fviLeft]->Is(fvtText))
            {
                CheckMenuItem(menu, CM_ONLYDIFFERENCES, MF_BYCOMMAND | (ViewMode == fvmStandard ? MF_UNCHECKED : MF_CHECKED));
                EnableMenuItem(menu, CM_ONLYDIFFERENCES, MF_BYCOMMAND | MF_ENABLED);
                CheckMenuItem(menu, CM_SHOWWHITESPACE, MF_BYCOMMAND | (ShowWhiteSpace ? MF_CHECKED : MF_UNCHECKED));
                EnableMenuItem(menu, CM_SHOWWHITESPACE, MF_BYCOMMAND | MF_ENABLED);
                const BOOL wrapping = FileView[fviLeft] ? ((CTextFileViewWindowBase*)FileView[fviLeft])->IsWordWrap() : Configuration.WordWrap;
                CheckMenuItem(menu, CM_WORDWRAP, MF_BYCOMMAND | (wrapping ? MF_CHECKED : MF_UNCHECKED));
                EnableMenuItem(menu, CM_WORDWRAP, MF_BYCOMMAND | MF_ENABLED);
                CheckMenuItem(menu, CM_DETAILDIFF, MF_BYCOMMAND | (DetailedDifferences ? MF_CHECKED : MF_UNCHECKED));
                EnableMenuItem(menu, CM_DETAILDIFF, MF_BYCOMMAND | MF_ENABLED);
                CheckMenuItem(menu, CM_SHOWCARET, MF_BYCOMMAND | (ShowCaret ? MF_CHECKED : MF_UNCHECKED));
                EnableMenuItem(menu, CM_SHOWCARET, MF_BYCOMMAND | MF_ENABLED);
            }
            else
            {
                CheckMenuItem(menu, CM_ONLYDIFFERENCES, MF_BYCOMMAND | MF_UNCHECKED);
                EnableMenuItem(menu, CM_ONLYDIFFERENCES, MF_BYCOMMAND | MF_GRAYED);
                CheckMenuItem(menu, CM_SHOWWHITESPACE, MF_BYCOMMAND | MF_UNCHECKED);
                EnableMenuItem(menu, CM_SHOWWHITESPACE, MF_BYCOMMAND | MF_GRAYED);
                CheckMenuItem(menu, CM_WORDWRAP, MF_BYCOMMAND | MF_UNCHECKED);
                EnableMenuItem(menu, CM_WORDWRAP, MF_BYCOMMAND | MF_GRAYED);
                CheckMenuItem(menu, CM_DETAILDIFF, MF_BYCOMMAND | MF_UNCHECKED);
                EnableMenuItem(menu, CM_DETAILDIFF, MF_BYCOMMAND | MF_GRAYED);
                CheckMenuItem(menu, CM_SHOWCARET, MF_BYCOMMAND | MF_UNCHECKED);
                EnableMenuItem(menu, CM_SHOWCARET, MF_BYCOMMAND | MF_GRAYED);
            }
            CheckMenuItem(menu, CM_AUTOCOPY, Configuration.AutoCopy ? (MF_BYCOMMAND | MF_CHECKED) : (MF_BYCOMMAND | MF_UNCHECKED));
        }
    }
    else
    {
        if (flags & UTB_TEXTSELECTION)
        {
            EnableToolbarButton(CM_COPY, FALSE);
            EnableMenuItem(menu, CM_COPY, MF_BYCOMMAND | MF_GRAYED);
        }
        if (flags & UTB_DIFFSSELECTION)
        {
            EnableToolbarButton(CM_FIRSTDIFF, FALSE);
            EnableToolbarButton(CM_PREVDIFF, FALSE);
            EnableToolbarButton(CM_NEXTDIFF, FALSE);
            EnableToolbarButton(CM_LASTDIFF, FALSE);
            EnableMenuItem(menu, CM_FIRSTDIFF, MF_BYCOMMAND | MF_GRAYED);
            EnableMenuItem(menu, CM_PREVDIFF, MF_BYCOMMAND | MF_GRAYED);
            EnableMenuItem(menu, CM_NEXTDIFF, MF_BYCOMMAND | MF_GRAYED);
            EnableMenuItem(menu, CM_LASTDIFF, MF_BYCOMMAND | MF_GRAYED);
        }
        if (flags & UTB_MENU)
        {
            EnableMenuItem(menu, CM_RECOMPARE, MF_BYCOMMAND | MF_GRAYED);
            EnableToolbarButton(CM_RECOMPARE, FALSE);
            CheckMenuItem(menu, CM_ONLYDIFFERENCES, MF_BYCOMMAND | MF_UNCHECKED);
            EnableMenuItem(menu, CM_ONLYDIFFERENCES, MF_BYCOMMAND | MF_GRAYED);
            CheckMenuItem(menu, CM_SHOWWHITESPACE, MF_BYCOMMAND | MF_UNCHECKED);
            EnableMenuItem(menu, CM_SHOWWHITESPACE, MF_BYCOMMAND | MF_GRAYED);
            EnableMenuItem(menu, CM_WORDWRAP, MF_BYCOMMAND | MF_GRAYED);
            CheckMenuItem(menu, CM_SHOWCARET, MF_BYCOMMAND | MF_UNCHECKED);
            EnableMenuItem(menu, CM_SHOWCARET, MF_BYCOMMAND | MF_GRAYED);
            CheckMenuItem(menu, CM_SHOWCARET, MF_BYCOMMAND | MF_UNCHECKED);
            EnableMenuItem(menu, CM_SHOWCARET, MF_BYCOMMAND | MF_GRAYED);
        }
    }

    if (flags & UTB_MENU)
    {
        UINT enable = InputEnabled ? (MF_BYCOMMAND | MF_ENABLED) : (MF_BYCOMMAND | MF_GRAYED);

        EnableMenuItem(menu, CM_COMPARE, enable);
        //EnableMenuItem(menu, CM_RECOMPARE, enable);
        EnableMenuItem(menu, CM_MAXIMIZE, enable);
        EnableMenuItem(menu, CM_VIEW_HORIZONTAL, enable);
        EnableMenuItem(menu, CM_OPTIONS, enable);
        EnableMenuItem(menu, CM_HELP, enable);
        EnableMenuItem(menu, CM_HELPKEYBOARD, enable);
        EnableMenuItem(menu, CM_ABOUT, enable);
    }
    if (flags & UTB_MENU)
    {
        const bool enabled = InputEnabled && !(flags & UTB_FORCEDISABLE);
        const bool text = enabled && DataValid && FileView[fviLeft] != NULL && FileView[fviLeft]->Is(fvtText);
        EnableToolbarButton(CM_WORDWRAP, text);
        EnableToolbarButton(CM_VIEW_HORIZONTAL, enabled);
        SendMessageW(HToolbar, TB_CHECKBUTTON, CM_WORDWRAP,
                     MAKELONG(text && ((CTextFileViewWindowBase*)FileView[fviLeft])->IsWordWrap(), 0));
        SendMessageW(HToolbar, TB_CHECKBUTTON, CM_VIEW_HORIZONTAL,
                     MAKELONG(SplitBar != NULL && SplitBar->GetType() == sbHorizontal, 0));
    }

    RefreshActionLabels();
}

void CMainWindow::ApplyHorizontalView(BOOL horizontal)
{
    if (SplitBar == NULL) return;
    SplitBar->SetType(horizontal ? sbHorizontal : sbVertical);
    HMENU menu = GetMenu(HWindow);
    ModifyMenuW(menu, CM_MAXLEFTVIEW, MF_BYCOMMAND | MF_STRING,
                CM_MAXLEFTVIEW, LangStr(horizontal ? IDS_MAXTOPVIEW : IDS_MAXLEFTVIEW).c_str());
    ModifyMenuW(menu, CM_MAXRIGHTVIEW, MF_BYCOMMAND | MF_STRING,
                CM_MAXRIGHTVIEW, LangStr(horizontal ? IDS_MAXBOTTOMVIEW : IDS_MAXRIGHTVIEW).c_str());
    LayoutChilds();
    UpdateToolbarButtons(UTB_MENU);
}

BOOL CMainWindow::RebuildFileViewScripts(BOOL& cancel)
{
    CALL_STACK_MESSAGE1("CMainWindow::RebuildFileViewScripts()");

    DataValid = FALSE;
    cancel = FALSE;

    CTextFileViewWindowBase* leftFileView = (CTextFileViewWindowBase*)FileView[fviLeft];
    CTextFileViewWindowBase* rightFileView = (CTextFileViewWindowBase*)FileView[fviRight];

    int maxWidth = 0;
    if (leftFileView->RebuildScript(ChangesLengths, ChangesToLines, ViewMode,
                                    TRUE, maxWidth, cancel) &&
        rightFileView->RebuildScript(ChangesLengths, ChangesToLines, ViewMode,
                                     FALSE, maxWidth, cancel) &&
        leftFileView->SetMaxWidth(maxWidth) &&
        rightFileView->SetMaxWidth(maxWidth))
    {
        // compute LinesToChanges
        LinesToChanges.resize(leftFileView->GetScriptSize());
        fill(LinesToChanges.begin(), LinesToChanges.end(), -1);
        DWORD i;
        for (i = 0; i < ChangesLengths.size(); ++i)
        {
            fill(
                LinesToChanges.begin() + ChangesToLines[ViewMode][i],
                LinesToChanges.begin() + ChangesToLines[ViewMode][i] + ChangesLengths[i],
                i);
        }

        ((CTextFileViewWindowBase*)FileView[fviLeft])->SetDetailedDifferences(DetailedDifferences);
        ((CTextFileViewWindowBase*)FileView[fviRight])->SetDetailedDifferences(DetailedDifferences);

        DataValid = TRUE;

        if (SelectedDifference != -1)
            SelectDifference(SelectedDifference);

        // ensure all windows get repainted
        InvalidateRect(LeftFileViewHWnd, NULL, FALSE);
        UpdateWindow(LeftFileViewHWnd);
        InvalidateRect(RightFileViewHWnd, NULL, FALSE);
        UpdateWindow(RightFileViewHWnd);
        ShowWindow(HWindow, SW_SHOW);
        SetForegroundWindow(HWindow);
        UpdateWindow(HWindow);

        return TRUE; // ok
    }

    // something went wrong
    FileView[fviLeft]->InvalidateData(); // ensure the windows are repainted
    FileView[fviRight]->InvalidateData();
    LeftHeader->SetText(L"");
    RightHeader->SetText(L"");
    return FALSE;
}

void CMainWindow::ResetComboBox(BOOL* cancel)
{
    CALL_STACK_MESSAGE1("CMainWindow::ResetComboBox()");
    SendMessage(ComboBox->HWindow, WM_SETREDRAW, FALSE, 0);
    SendMessage(ComboBox->HWindow, CB_RESETCONTENT, 0, 0);
    if (ChangesToLines[ViewMode].size())
    {
        GetAsyncKeyState(VK_ESCAPE); // init GetAsyncKeyState - viz help

        size_t i;
        for (i = 0; i < TextChanges.size();)
        {
            size_t deleted = TextChanges[i].Deleted;   // # lines of file 0 changed here.
            size_t inserted = TextChanges[i].Inserted; // # lines of file 1 changed here.
            size_t line0 = TextChanges[i].DeletePos;   // Line number of 1st deleted line.
            size_t line1 = TextChanges[i].InsertPos;   // Line number of 1st inserted line.
            const wchar_t* path0 = FindFileNameForMainWindow(Path1WStr.c_str());
            const wchar_t* path1 = FindFileNameForMainWindow(Path2WStr.c_str());
            ++i;

            std::wstring text;

            if (deleted)
            {
                if (inserted)
                {
                    // change
                    std::wstring prefix;
                    if (deleted > 1)
                        prefix = SPLFormatStringOwned(LangStr(IDS_CHANGEFROM2).c_str(), i, line0 + 1, line0 + deleted, path0);
                    else
                        prefix = SPLFormatStringOwned(LangStr(IDS_CHANGEFROM1).c_str(), i, line0 + 1, path0);
                    if (inserted > 1)
                        text = SPLFormatStringOwned(LangStr(IDS_CHANGETO2).c_str(), prefix.c_str(), line1 + 1, line1 + inserted, path1);
                    else
                        text = SPLFormatStringOwned(LangStr(IDS_CHANGETO1).c_str(), prefix.c_str(), line1 + 1, path1);
                }
                else
                {
                    // delete
                    if (deleted > 1)
                        text = SPLFormatStringOwned(LangStr(IDS_DELETE2).c_str(), i, line0 + 1, line0 + deleted, path0);
                    else
                        text = SPLFormatStringOwned(LangStr(IDS_DELETE1).c_str(), i, line0 + 1, path0);
                }
            }
            else
            {
                // insert
                if (inserted > 1)
                    text = SPLFormatStringOwned(LangStr(IDS_ADD2).c_str(), i, line1 + 1, line1 + inserted, path1, line0, path0);
                else
                    text = SPLFormatStringOwned(LangStr(IDS_ADD1).c_str(), i, line1 + 1, path1, line0, path0);
            }

            LRESULT ret = SendMessageW(ComboBox->HWindow, CB_ADDSTRING, 0,
                                      (LPARAM)text.c_str());
            if (ret == CB_ERR || ret == CB_ERRSPACE)
            {
                TRACE_E("CB_ADDSTRING has failed, i = " << DWORD(i));
                break;
            }

            if ((GetAsyncKeyState(VK_ESCAPE) & 0x8001) && GetForegroundWindow() == HWindow)
            {
                MSG msg; // discard the queued ESC
                while (PeekMessageW(&msg, NULL, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE))
                    ;
                if (cancel)
                {
                    *cancel = TRUE;
                    break;
                }
            }
        }
    }
    SendMessage(ComboBox->HWindow, WM_SETREDRAW, TRUE, 0);
}

void CMainWindow::SaveRebarLayout()
{
    CALL_STACK_MESSAGE1("CMainWindow::SaveRebarLayout()");
    // save the band information for the toolbar
    Rebar->GetBandParams(IDC_TOOLBAR, BandsParams + BI_TOOLBAR);
    // save the band information for the combo box
    Rebar->GetBandParams(IDC_DIFFLIST, BandsParams + BI_DIFFLIST);
}

void CMainWindow::RestoreRebarLayout()
{
    CALL_STACK_MESSAGE1("CMainWindow::RestoreRebarLayout()");
    if (BandsParams[0].Width == -1)
    {
        // the dimensions are not stored in the configuration
        // apply the default layout and compute the dimensions
        SIZE size;
        RECT r, r2;
        LRESULT index = SendMessage(Rebar->HWindow, RB_IDTOINDEX, IDC_TOOLBAR, 0);
        SendMessage(HToolbar, TB_GETMAXSIZE, (WPARAM)0, (LPARAM)&size);
        SendMessage(Rebar->HWindow, RB_GETBANDBORDERS, (WPARAM)index, (LPARAM)&r);
        GetClientRect(HWindow, &r2);
        r2.right -= r2.left;
        // Petr: tweaked so that in the default configuration the Differences band uses as much of the rebar as possible (except for the toolbar and its spacer)
        BandsParams[BI_TOOLBAR].Width = size.cx + r.left + 50 /* spacer */;
        BandsParams[BI_TOOLBAR].Style = 0;
        BandsParams[BI_TOOLBAR].Index = 0;
        if (r2.right > (LONG)BandsParams[BI_TOOLBAR].Width &&
            r2.right - BandsParams[BI_TOOLBAR].Width > 2 * BandsParams[BI_TOOLBAR].Width)
        {
            BandsParams[BI_DIFFLIST].Width = r2.right - BandsParams[BI_TOOLBAR].Width;
        }
        else
        {
            BandsParams[BI_DIFFLIST].Width = 2 * BandsParams[BI_TOOLBAR].Width;
        }
        BandsParams[BI_DIFFLIST].Style = 0;
        BandsParams[BI_DIFFLIST].Index = 1;
    }
    // band with the toolbar
    Rebar->SetBandParams(IDC_TOOLBAR, BandsParams + BI_TOOLBAR);
    // band with the combo box
    Rebar->SetBandParams(IDC_DIFFLIST, BandsParams + BI_DIFFLIST);
}

void CMainWindow::SpawnWorker(const wchar_t* path1, const wchar_t* path2,
                              BOOL recompare, const CCompareOptions& options)
{
    CALL_STACK_MESSAGE1("CMainWindow::SpawnWorker(, , )");

    const std::wstring requestedFirst = path1 ? path1 : L"";
    const std::wstring requestedSecond = path2 ? path2 : L"";
    ++ContentGeneration; NamedActions.Invalidate();
    Recompare = recompare;

    // if a worker is still running, terminate it
    CancelWorker = CW_SILENT;
    TRACE_I("SpawnWorker: waiting 'til worker finished");
    while (1)
    {
        if (MsgWaitForMultipleObjects(1, &WorkerEvent, FALSE, INFINITE, QS_ALLEVENTS | QS_SENDMESSAGE) == WAIT_OBJECT_0)
            break;
        TRACE_I("HaveMessage");
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
        {
            if (!ProcessActionMessage(msg) && (sally::plugin_actions::GetConnection() || !filecomp::TranslateCopyAwareAccelerator(HWindow, HAccels, &msg, IDC_DIFFLIST)))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }
    TRACE_I("SpawnWorker: worker has finished");

    CalculatingDetailedDifferences = FALSE;
    CancelWorker = CW_CONTINUE;
    CCompareOptions opt = options;
    opt.DetailedDifferences = DetailedDifferences ? 1 : 0;
    CFilecompWorker* worker = new CFilecompWorker(
        HWindow, HWindow, requestedFirst.c_str(), requestedSecond.c_str(), opt, CancelWorker, WorkerEvent);
    if (!worker)
        Error(HWindow, IDS_LOWMEM);
    else
    {
        ResetEvent(WorkerEvent);
        if (!worker->Create(ThreadQueue))
        {
            delete worker;
            SetEvent(WorkerEvent); // so we do not wait for it in vain
            TRACE_I("Failed to start diff worker thread.");
        }
        else
        {
            EnableInput(FALSE);
            const std::wstring caption = SPLFormatStringOwned(
                LangStr(IDS_MAINWNDHEADERCOMPUTING).c_str(),
                FindFileNameForMainWindow(requestedFirst.c_str()),
                FindFileNameForMainWindow(requestedSecond.c_str()));
            SetWindowTextW(HWindow, caption.c_str());
            SetWait(TRUE);
        }
    }
}

void CMainWindow::SetWait(BOOL wait)
{
    CALL_STACK_MESSAGE2("CMainWindow::SetWait(%d)", wait);
    if (Wait != wait)
    {
        Wait = wait;
        POINT pt;
        GetCursorPos(&pt);

        // ensure the cursor is redrawn correctly
        if (Wait)
            SetCursor(HWaitCursor);
        else
            SetCursorPos(pt.x, pt.y);
    }
}

template <class CChar>
bool CMainWindow::TextFilesDiffer(CTextCompareResults<CChar>* res, std::wstring& message, UINT& type, const wchar_t* (&encoding)[2])
{
    sally::plugin_actions::DialogActionWindow::ChildInputTransition inputs(NamedActions);
    DataValid = FALSE;

    // store the results
    LinesToChanges.clear();
    ChangesToLines[0].clear();
    ChangesToLines[1].clear();
    res->ChangesToLines.swap(ChangesToLines[0]);
    res->ChangesLengths.swap(ChangesLengths);
    res->Changes.swap(TextChanges);

    // ensure the file view control uses the correct type
    if (FileView[fviLeft])
    {
        FileView[fviLeft]->DetachWindow();
        delete FileView[fviLeft];
    }
    FileView[fviLeft] = new TTextFileViewWindow<CChar>(fviLeft, ShowWhiteSpace, this);
    if (!FileView[fviLeft])
    {
        message = SPLLoadStrOwned(SG, HLanguage, IDS_LOWMEM).c_str();
        return FALSE; // do not deallocate buffers provided by CTextCompareResults
    }
    FileView[fviLeft]->AttachToWindow(LeftFileViewHWnd);
    // ensure the window gets initialized
    SendMessage(LeftFileViewHWnd, WM_USER_CREATE, 0, 0);

    if (FileView[fviRight])
    {
        FileView[fviRight]->DetachWindow();
        delete FileView[fviRight];
    }
    FileView[fviRight] = new TTextFileViewWindow<CChar>(fviRight, ShowWhiteSpace, this);
    if (!FileView[fviRight])
    {
        message = SPLLoadStrOwned(SG, HLanguage, IDS_LOWMEM).c_str();
        return FALSE; // do not deallocate buffers provided by CTextCompareResults
    }
    FileView[fviRight]->AttachToWindow(RightFileViewHWnd);
    // ensure the window gets initialized
    SendMessage(RightFileViewHWnd, WM_USER_CREATE, 0, 0);

    FileView[fviLeft]->SetSiblink(FileView[fviRight]);
    FileView[fviRight]->SetSiblink(FileView[fviLeft]);

    TTextFileViewWindow<CChar>* leftFileView = (TTextFileViewWindow<CChar>*)FileView[fviLeft];
    TTextFileViewWindow<CChar>* rightFileView = (TTextFileViewWindow<CChar>*)FileView[fviRight];

    // taking ownership of the data; from now on I must release it
    // passed in CTextCompareResults
    leftFileView->SetData(res->Files[0].Text, res->Files[0].Lines, res->Files[0].LineScript);
    rightFileView->SetData(res->Files[1].Text, res->Files[1].Lines, res->Files[1].LineScript);

    BOOL success = FALSE;
    BOOL cancel;
    if (!Recompare)
        SelectedDifference = -1;
    Options = res->Options;
    if (RebuildFileViewScripts(cancel))
    {
        DifferencesCount = int(ChangesToLines[ViewMode].size());

        Path1WStr = res->Files[0].Name;
        Path2WStr = res->Files[1].Name;
        LeftHeader->SetText(Path1WStr.c_str());
        RightHeader->SetText(Path2WStr.c_str());

        ResetComboBox(&cancel);
        if (!cancel)
        {
            SetFocus(FileView[Active]->HWindow);

            SelectDifference(max(SelectedDifference, 0));

            success = TRUE;
        }
    }

    if (cancel)
    {
        message = SPLLoadStrOwned(SG, HLanguage, IDS_CANCELED).c_str();
        type = MB_ICONEXCLAMATION;
    }
    if (!success)
    {
        SendMessage(ComboBox->HWindow, CB_RESETCONTENT, 0, 0);
        DataValid = FALSE;
        LeftHeader->SetText(L"");
        RightHeader->SetText(L"");
        leftFileView->InvalidateData(); // ensure the windows are repainted
        rightFileView->InvalidateData();
    }

    encoding[0] = res->Files[0].Encoding.c_str();
    encoding[1] = res->Files[1].Encoding.c_str();

    return TRUE;
}

// LPNMTTDISPINFO::lpszText is LPWSTR and non-const, and LangStr hands back a
// pointer into the SDK's shared cyclic buffer - so this copies rather than casting. The
// conversion it used to do on the way in is gone; only the copy remains, and only because the
// field's ownership is not ours.
static LPWSTR HoldTooltipText(const wchar_t* text) noexcept
{
    static thread_local std::wstring storage;
    try
    {
        storage = text != nullptr ? text : L"";
        return storage.data();
    }
    catch (...)
    {
        return const_cast<wchar_t*>(L"");
    }
}

LRESULT
CMainWindow::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    SLOW_CALL_STACK_MESSAGE4("CMainWindow::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg,
                             wParam, lParam);
    //TRACE_I("CMainWindow::WindowProc(uMsg " << (void *)uMsg << " wParam " << wParam << " lParam " << lParam);
    switch (uMsg)
    {
    case WM_CREATE:
    {
        if (!Init() || !InitializeActions())
            return -1;
        return 0;
    }

    case WM_ERASEBKGND:
    {
        return 1;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(HWindow, &ps);

        RECT r1, r2, r3;
        GetClientRect(HWindow, &r1);
        GetClientRect(LeftHeader->HWindow, &r2);
        // draw the gap between the rebar and the header
        r3.top = RebarHeight - REBAR_BORDER;
        r3.bottom = RebarHeight;
        r3.left = 0;
        r3.right = r1.right;
        FillRect(dc, &r3, (HBRUSH)(COLOR_BTNFACE + 1));
        // draw the gap between the header and the text window
        r3.top = RebarHeight + r2.bottom + 2;
        r3.bottom = r3.top + 2;
        FillRect(dc, &r3, (HBRUSH)(COLOR_BTNFACE + 1));

        EndPaint(HWindow, &ps);
        return 0;
    }

    case WM_SIZE:
    {
        Height = HIWORD(lParam);
        Width = LOWORD(lParam);
        LayoutChilds();
        return 0;
    }

    case WM_ENABLE:
    {
        if (!NamedActions.Connected()) return CWindow::WindowProc(uMsg, wParam, lParam);
        ++NamedSelectionTransition;
        const auto result = CWindow::WindowProc(uMsg, wParam, lParam);
        if (wParam) RestoreActionFocus();
        --NamedSelectionTransition;
        return result;
    }

    case WM_ACTIVATE:
    {
        if (!NamedActions.Connected())
        {
            if (InputEnabled && LOWORD(wParam) != WA_INACTIVE && DataValid)
            { SetFocus(FileView[Active]->HWindow); return 0; }
            break;
        }
        if (LOWORD(wParam) == WA_INACTIVE)
        {
            const auto focus = GetFocus();
            if (focus && IsChild(HWindow, focus)) NamedFocus = focus;
            if (focus && focus == NamedSelectionFocus) CaptureComboSelection();
        }
        ++NamedSelectionTransition;
        if (InputEnabled && LOWORD(wParam) != WA_INACTIVE && DataValid)
        {
            RestoreActionFocus();
            --NamedSelectionTransition;
            return 0;
        }
        const auto result = CWindow::WindowProc(uMsg, wParam, lParam);
        --NamedSelectionTransition;
        return result;
    }

    case WM_TIMER:
    {
        if (wParam == 666) // we should post CM_EXIT; the modal dialog should be gone by now
        {
            KillTimer(HWindow, 666);
            PostMessage(HWindow, WM_COMMAND, CM_EXIT, 0);
            return 0;
        }
        break;
    }

    case WM_ENTERMENULOOP:
    case WM_INITMENUPOPUP:
    case WM_EXITMENULOOP:
        ActionMenuMessage(uMsg, wParam, lParam);
        break;

    case WM_COMMAND:
    {
        if (RouteAction(LOWORD(wParam))) return 0;
        if (!InputEnabled)
        {
            if (LOWORD(wParam) == CM_CANCEL)
                CancelWorker = CW_CANCEL;
            if (LOWORD(wParam) == CM_EXIT)
                CancelWorker = CW_EXIT;
            return 0;
        }
        switch (LOWORD(wParam))
        {
        case CM_MAXIMIZE:
        {
            WPARAM wParam2;
            if (IsZoomed(HWindow))
                wParam2 = SC_RESTORE;
            else
                wParam2 = SC_MAXIMIZE;
            SendMessage(HWindow, WM_SYSCOMMAND, wParam2, 0);
            return 0;
        }

        case CM_VIEW_HORIZONTAL:
        {
            ApplyHorizontalView(SplitBar->GetType() != sbHorizontal);
            return 0;
        }

        case CM_CANCEL:
        {
            HWND focus = GetFocus();
            if ((focus == ComboBox->HWindow ||
                 focus == GetWindow(ComboBox->HWindow, GW_CHILD)) &&
                DataValid)
            {
                SetFocus(FileView[Active]->HWindow);
                return 0;
            }
        }
            // keep going ...
        case CM_EXIT:
            if (!IsWindowEnabled(HWindow))
            { // close all dialogs above this one (send them WM_CLOSE, then repost CM_EXIT here)
                SG->CloseAllOwnedEnabledDialogs(HWindow);
                SetTimer(HWindow, 666, 100, NULL);
                return 0;
            }

            DestroyWindow(HWindow);
            return 0;

        case CM_COPY:
        {
            if (filecomp::CopyFocusedDifferenceText(ComboBox->HWindow, GetFocus()))
                return 0;
            if (DataValid)
            {
                FileView[Active]->CopySelection();
            }
            return 0;
        }

        case CM_ALTUP:
        {
            if (!DataValid)
                return 0;
            HWND focus = GetFocus();
            if (focus == ComboBox->HWindow || focus == GetWindow(ComboBox->HWindow, GW_CHILD))
            {
                BOOL state = SendMessage(ComboBox->HWindow, CB_GETDROPPEDSTATE, 0, 0) != 0;
                SendMessage(ComboBox->HWindow, CB_SHOWDROPDOWN, !state, 0);
                return 0;
            }
            UINT state = GetMenuState(GetMenu(HWindow), CM_PREVDIFF, MF_BYCOMMAND);
            if (state & (MF_DISABLED | MF_GRAYED))
            {
                if (DifferencesCount > 0) // Petr: when I scroll the view somewhere else I want Alt+Arrow to focus the difference (hunting it manually is a pain); with just one diff it did not work at all, otherwise only by jumping to next/previous
                    SelectDifference(SelectedDifference, CM_PREVDIFF);
                return 0;
            }
        }
            // keep going

        case CM_PREVDIFF:
            if (DataValid)
                SelectDifference(max(SelectedDifference - 1, 0), CM_PREVDIFF);
            return 0;

        case CM_FIRSTDIFF:
            if (DataValid)
                SelectDifference(0, CM_FIRSTDIFF);
            return 0;

        case CM_ALTDOWN:
        {
            if (!DataValid)
                return 0;
            HWND focus = GetFocus();
            if (focus == ComboBox->HWindow || focus == GetWindow(ComboBox->HWindow, GW_CHILD))
            {
                BOOL state = SendMessage(ComboBox->HWindow, CB_GETDROPPEDSTATE, 0, 0) != 0;
                SendMessage(ComboBox->HWindow, CB_SHOWDROPDOWN, !state, 0);
                return 0;
            }
            UINT state = GetMenuState(GetMenu(HWindow), CM_NEXTDIFF, MF_BYCOMMAND);
            if (state & (MF_DISABLED | MF_GRAYED))
            {
                if (DifferencesCount > 0) // Petr: when I scroll the view somewhere else I want Alt+Arrow to focus the difference (hunting it manually is a pain); with just one diff it did not work at all, otherwise only by jumping previous/next
                    SelectDifference(SelectedDifference, CM_NEXTDIFF);
                return 0;
            }
        }
            // keep going

        case CM_NEXTDIFF:
            if (DataValid)
                SelectDifference(SelectedDifference + 1, CM_NEXTDIFF); // guard the DifferencesCount test later
            return 0;

        case CM_LASTDIFF:
            if (DataValid)
                SelectDifference(-1, CM_LASTDIFF);
            return 0;

        case CM_COMPARE:
        {
            std::wstring path1 = DataValid ? Path1WStr : std::wstring();
            std::wstring path2 = DataValid ? Path2WStr : std::wstring();
            BOOL succes = FALSE;
            CCompareOptions options = DefCompareOptions;
            const auto window = HWindow;
            const auto generation = ContentGeneration;
            CCompareFilesDialog dlg(HWindow, path1, path2, succes, &options, &PathContext);
            dlg.Execute();
            if (window != HWindow || !IsWindow(HWindow) || generation != ContentGeneration) return 0;
            if (succes)
            {
                Path1WStr = path1;
                Path2WStr = path2;
                SpawnWorker(path1.c_str(), path2.c_str(), FALSE, options);
            }
            return 0;
        }

        case CM_RECOMPARE:
        {
            if (DataValid || FirstCompare)
            {
                if (OptionsChanged)
                {
                    // Keep the proposed options and source identity owned across
                    // the native prompt; a nested request cannot replace either.
                    const auto window = HWindow;
                    const auto generation = ContentGeneration;
                    const auto proposed = DefCompareOptions;
                    const auto configuration = ConfigurationGeneration;
                    int ret = SG->SalMessageBox(HWindow, SPLLoadStrOwned(SG, HLanguage, IDS_OPTIONSCHANGED).c_str(), SPLLoadStrOwned(SG, HLanguage, IDS_PLUGINNAME).c_str(),
                                                MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
                    if (window != HWindow || !IsWindow(HWindow) || generation != ContentGeneration ||
                        configuration != ConfigurationGeneration || configuration == UINT64_MAX) return 0;
                    switch (ret)
                    {
                    case IDYES:
                    {
                        OptionsChanged = FALSE;
                        Options = proposed;
                        break;
                    }
                    case IDNO:
                        OptionsChanged = FALSE;
                        break;
                    default:
                        return 0;
                    }
                }

                // start the worker
                SpawnWorker(Path1WStr.c_str(), Path2WStr.c_str(), TRUE, Options);
            }
            return 0;
        }

        case CM_ONLYDIFFERENCES:
        {
            if (DataValid)
            {
                if (ViewMode == fvmStandard)
                    ViewMode = fvmOnlyDifferences;
                else
                    ViewMode = fvmStandard;
                ::Configuration.ViewMode = ViewMode;
                CheckMenuItem(GetMenu(HWindow), CM_ONLYDIFFERENCES, MF_BYCOMMAND | (ViewMode == fvmStandard ? MF_UNCHECKED : MF_CHECKED));

                // rebuild the scripts
                SetWait(TRUE);
                BOOL cancel;
                if (!RebuildFileViewScripts(cancel))
                {
                    if (cancel)
                    {
                        SG->SalMessageBox(HWindow, SPLLoadStrOwned(SG, HLanguage, IDS_CANCELED).c_str(), SPLLoadStrOwned(SG, HLanguage, IDS_PLUGINNAME).c_str(), MB_ICONINFORMATION);
                    }
                    SendMessage(ComboBox->HWindow, CB_RESETCONTENT, 0, 0);
                    SetWindowTextW(HWindow, LangStr(IDS_PLUGINNAME).c_str());
                }
                SetWait(FALSE);
            }

            return 0;
        }

        case CM_SHOWWHITESPACE:
        case CM_WORDWRAP:
            if (LOWORD(wParam) == CM_WORDWRAP)
            {
                if (!DataValid || !FileView[fviLeft]->Is(fvtText)) return 0;
                Configuration.WordWrap = !((CTextFileViewWindowBase*)FileView[fviLeft])->IsWordWrap();
                ((CTextFileViewWindowBase*)FileView[fviLeft])->SetWordWrap(Configuration.WordWrap);
                ((CTextFileViewWindowBase*)FileView[fviRight])->SetWordWrap(Configuration.WordWrap);
                UpdateToolbarButtons(UTB_MENU);
                return 0;
            }
        {
            ::Configuration.ShowWhiteSpace = ShowWhiteSpace = !ShowWhiteSpace;
            CheckMenuItem(GetMenu(HWindow), CM_SHOWWHITESPACE, MF_BYCOMMAND | (ShowWhiteSpace ? MF_CHECKED : MF_UNCHECKED));

            if (DataValid && FileView[fviLeft]->Is(fvtText))
            {
                ((CTextFileViewWindowBase*)FileView[fviLeft])->SetShowWhiteSpace(ShowWhiteSpace);
                ((CTextFileViewWindowBase*)FileView[fviRight])->SetShowWhiteSpace(ShowWhiteSpace);
            }

            // redraw the screen
            InvalidateRect(LeftFileViewHWnd, NULL, FALSE);
            UpdateWindow(LeftFileViewHWnd);
            InvalidateRect(RightFileViewHWnd, NULL, FALSE);
            UpdateWindow(RightFileViewHWnd);

            return 0;
        }

        case CM_SHOWCARET:
        {
            if (DataValid && FileView[fviLeft]->Is(fvtText))
            {
                ShowCaret = !ShowCaret;
                CheckMenuItem(GetMenu(HWindow), CM_SHOWCARET, MF_BYCOMMAND | (ShowCaret ? MF_CHECKED : MF_UNCHECKED));
                ((CTextFileViewWindowBase*)FileView[fviLeft])->SetCaret(ShowCaret);
                ((CTextFileViewWindowBase*)FileView[fviRight])->SetCaret(ShowCaret);
            }

            return 0;
        }

        case CM_DETAILDIFF:
        {
            /*::Configuration.DetailedDifferences =*/DetailedDifferences = !DetailedDifferences;
            if (DataValid && FileView[fviLeft]->Is(fvtText))
            {
                if (DetailedDifferences)
                {
                    if (Options.DetailedDifferences)
                    {
                        ((CTextFileViewWindowBase*)FileView[fviLeft])->SetDetailedDifferences(TRUE);
                        ((CTextFileViewWindowBase*)FileView[fviRight])->SetDetailedDifferences(TRUE);
                    }
                    else
                    {
                        // let worker calculate it again with detailed differences
                        PostMessage(HWindow, WM_COMMAND, CM_RECOMPARE, 0);
                    }
                }
                else
                {
                    ((CTextFileViewWindowBase*)FileView[fviLeft])->SetDetailedDifferences(FALSE);
                    ((CTextFileViewWindowBase*)FileView[fviRight])->SetDetailedDifferences(FALSE);
                }

                CheckMenuItem(GetMenu(HWindow), CM_DETAILDIFF, MF_BYCOMMAND | (DetailedDifferences ? MF_CHECKED : MF_UNCHECKED));

                // redraw the screen
                InvalidateRect(LeftFileViewHWnd, NULL, FALSE);
                UpdateWindow(LeftFileViewHWnd);
                InvalidateRect(RightFileViewHWnd, NULL, FALSE);
                UpdateWindow(RightFileViewHWnd);
            }

            return 0;
        }

        case CM_OPTIONS:
        {
            DWORD flag;
            CConfigurationDialog dlg(HWindow, &Configuration, Colors, &DefCompareOptions, &flag);
            dlg.Execute();
            if (flag)
                MainWindowQueue.BroadcastMessage(WM_USER_CFGCHNG, flag, 0);
            return 0;
        }

        case CM_AUTOCOPY:
        {
            Configuration.AutoCopy = !Configuration.AutoCopy;
            MainWindowQueue.BroadcastMessage(WM_USER_AUTOCOPY_CHANGED, 0, 0);
            return 0;
        }

        case CM_CBACTIVATE:
        {
            HWND focus = GetFocus();
            if (focus != ComboBox->HWindow && focus != GetWindow(ComboBox->HWindow, GW_CHILD))
            {
                SetFocus(ComboBox->HWindow);
                CaptureComboSelection();
            }
            return 0;
        }

        case CM_SWITCHWINDOW:
        {
            if (DataValid && InputEnabled && GetFocus() == FileView[Active]->HWindow &&
                FileView[Active]->Is(fvtText))
            {
                CFileViewWindow* siblink = FileView[Active]->GetSiblink();
                if (siblink && ShowCaret)
                {
                    int y;
                    int x = ((CTextFileViewWindowBase*)FileView[Active])->GetCaretPos(y);
                    ((CTextFileViewWindowBase*)siblink)->SetCaretPos(x, y);
                }
                SetFocus(siblink->HWindow);
            }
            return 0;
        }

        case CM_CLOSEFILES:
        {
            DataValid = FALSE;
            DifferencesCount = 0;

            FileView[fviLeft]->InvalidateData();
            FileView[fviRight]->InvalidateData();

            LinesToChanges.clear();
            ChangesToLines[0].clear();
            ChangesToLines[1].clear();
            ChangesLengths.clear();
            TextChanges.clear();

            LeftHeader->SetText(L"");
            RightHeader->SetText(L"");

            ResetComboBox();

            SetWindowTextW(HWindow, LangStr(IDS_PLUGINNAME).c_str());

            UpdateToolbarButtons(UTB_ALL);

            if (SG->SalMessageBox(HWindow, SPLLoadStrOwned(SG, HLanguage, IDS_CLOSEDIFF).c_str(), SPLLoadStrOwned(SG, HLanguage, IDS_PLUGINNAME).c_str(),
                                  MB_YESNOCANCEL | MB_ICONQUESTION) == IDYES)
            {
                PostMessage(HWindow, WM_COMMAND, CM_EXIT, 0);
            }

            return 0;
        }

        case CM_HELP:
        {
            SG->OpenHtmlHelp(HWindow, HHCDisplayContext, IDH_INTRODUCTION, TRUE);
            SG->OpenHtmlHelp(HWindow, HHCDisplayTOC, 0, FALSE); // avoid showing two message boxes in a row
            return 0;
        }

        case CM_HELPKEYBOARD:
        {
            SG->OpenHtmlHelp(HWindow, HHCDisplayContext, IDH_KEYBOARD, FALSE);
            return 0;
        }

        case CM_ABOUT:
        {
            PluginInterface.About(HWindow);
            return 0;
        }

        case IDC_DIFFLIST:
        {
            if (HIWORD(wParam) == CBN_SELCHANGE)
            {
                LRESULT i = SendMessage(ComboBox->HWindow, CB_GETCURSEL, 0, 0);
                OutOfRange = FALSE;
                if (i != CB_ERR && DataValid)
                    SelectDifference(int(i), 0, FALSE);
                return 0;
            }
            break;
        }

        case CM_MAXLEFTVIEW:
        {
            if (SplitProp == 1)
            {
                SplitProp = PrevSplitProp;
            }
            else
            {
                if (SplitProp > 0)
                    PrevSplitProp = SplitProp;
                SplitProp = 1;
            }
            LayoutChilds();
            break;
        }

        case CM_MAXRIGHTVIEW:
        {
            if (SplitProp == 0)
            {
                SplitProp = PrevSplitProp;
            }
            else
            {
                if (SplitProp < 1)
                    PrevSplitProp = SplitProp;
                SplitProp = 0;
            }
            LayoutChilds();
            break;
        }

        case CM_CYCLEVIEW: // left->right->split->left->...
        {
            if (SplitProp == 1)
            {
                SplitProp = 0;
            }
            else if (SplitProp == 0)
            {
                SplitProp = PrevSplitProp;
            }
            else
            {
                PrevSplitProp = SplitProp;
                SplitProp = 1;
            }
            LayoutChilds();
            break;
        }

        case CM_ANTICYCLEVIEW: // right->left->split->right->...
        {
            if (SplitProp == 0)
            {
                SplitProp = 1;
            }
            else if (SplitProp == 1)
            {
                SplitProp = PrevSplitProp;
            }
            else
            {
                PrevSplitProp = SplitProp;
                SplitProp = 0;
            }
            LayoutChilds();
            break;
        }

        case CM_SAMESIZEVIEW:
        {
            SplitProp = 0.5;
            LayoutChilds();
            break;
        }
        }
        break;
    }

    case WM_DROPFILES:
    {
        HDROP drop = (HDROP)wParam;
        if (InputEnabled)
        {
            POINT pt;
            int count, view = -1;
            std::wstring path1, path2;
            CCompareOptions options = DefCompareOptions;

            if (DragQueryPoint(drop, &pt))
            {
                HWND child = ChildWindowFromPoint(HWindow, pt);
                if (child == LeftHeader->HWindow || child == LeftFileViewHWnd)
                    view = 0;
                if (child == RightHeader->HWindow || child == RightFileViewHWnd)
                    view = 1;
            }

            // how many files were dropped on us
            count = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
            if (count < 1)
                goto LDROPERROR;
            if (count >= 1)
            {
                if (!GetDroppedFilePath(drop, 0, path1))
                    goto LDROPERROR;
                if (SG->SalGetFileAttributes(path1.c_str()) & FILE_ATTRIBUTE_DIRECTORY)
                {
                    Error(HWindow, IDS_NOTVALIDFILE, path1.c_str());
                    goto LDROPERROR;
                }
            }
            if (count >= 2)
            {
                if (!GetDroppedFilePath(drop, 1, path2))
                    goto LDROPERROR;
                if (SG->SalGetFileAttributes(path2.c_str()) & FILE_ATTRIBUTE_DIRECTORY)
                {
                    Error(HWindow, IDS_NOTVALIDFILE, path2.c_str());
                    goto LDROPERROR;
                }
            }
            else
            {
                if (DataValid && view >= 0)
                {
                    if (view == 0)
                    {
                        path2 = Path2WStr;
                    }
                    else
                    {
                        path2 = path1;
                        path1 = Path1WStr;
                    }
                    // the operation resembles a recompare, so reuse the current settings
                    // unless the user changed the defaults in the configuration in the meantime;
                    // that would be confusing if we compared using stale values
                    if (!OptionsChanged)
                        options = Options;
                }
                else
                {
                    path2.clear();
                }
            }

            BOOL succes = FALSE;
            if (count > 2 || path2.empty())
            {
                // let the user confirm it
                CCompareFilesDialog dlg(HWindow, path1, path2, succes, &options, &PathContext);
                dlg.Execute();
            }
            else
                succes = TRUE;

            if (succes)
            {
                Path1WStr = path1;
                Path2WStr = path2;
                SpawnWorker(path1.c_str(), path2.c_str(), FALSE, options);
            }
        }

    LDROPERROR:

        DragFinish(drop);
        return 0;
    }

    case WM_HELP:
    {
        SG->OpenHtmlHelp(HWindow, HHCDisplayContext, IDH_INTRODUCTION, FALSE);
        SG->OpenHtmlHelp(HWindow, HHCDisplayTOC, 0, TRUE); // avoid showing two message boxes in a row
        return TRUE;
    }

    case WM_NOTIFY:
    {

        LPNMHDR pnmh = (LPNMHDR)lParam;
        switch (wParam)
        {
        case IDC_REBAR:
        {
            switch (pnmh->code)
            {
            case RBN_HEIGHTCHANGE:
            {
                RebarHeight = LONG(SendMessage(Rebar->HWindow, RB_GETBARHEIGHT, 0, 0)) + 4 + REBAR_BORDER;
                if (Initialized)
                    LayoutChilds();
                return 0;
            }
            }
            break;
        }

        case CM_COPY:
        case CM_RECOMPARE:
        case CM_FIRSTDIFF:
        case CM_PREVDIFF:
        case CM_NEXTDIFF:
        case CM_LASTDIFF:
        case CM_WORDWRAP:
        case CM_VIEW_HORIZONTAL:
        {
            switch (pnmh->code)
            {
            case TTN_GETDISPINFO:
            {
                LPNMTTDISPINFO lpnmtdi = (LPNMTTDISPINFO)lParam;
                if (NamedActions.Connected())
                {
                    const auto action = sally::filecomp::ActionForCommand(static_cast<unsigned>(wParam));
                    if (action)
                    {
                        auto label = NamedActions.MenuLabel(action->Command, LangStr(action->Label).c_str());
                        const auto tab = label.find(L'\t');
                        if (tab != std::wstring::npos) { label.replace(tab, 1, L" ("); label += L")"; }
                        lpnmtdi->lpszText = HoldTooltipText(label.c_str());
                        return 0;
                    }
                }

                if (wParam == CM_WORDWRAP || wParam == CM_VIEW_HORIZONTAL)
                {
                    const int needed = GetMenuStringW(GetMenu(HWindow), static_cast<UINT>(wParam), NULL, 0, MF_BYCOMMAND);
                    std::wstring label(static_cast<size_t>(needed) + 1, L'\0');
                    const int copied = GetMenuStringW(GetMenu(HWindow), static_cast<UINT>(wParam), label.data(), needed + 1, MF_BYCOMMAND);
                    label.resize(copied > 0 ? static_cast<size_t>(copied) : 0);
                    const size_t tab = label.find(L'\t');
                    if (tab != std::wstring::npos) label.resize(tab);
                    label.erase(std::remove(label.begin(), label.end(), L'&'), label.end());
                    lpnmtdi->lpszText = HoldTooltipText(label.c_str());
                    return 0;
                }
                switch (wParam)
                {
                case CM_COPY:
                    lpnmtdi->lpszText = HoldTooltipText(LangStr(IDS_COPYCLIP).c_str());
                    break;
                case CM_RECOMPARE:
                    lpnmtdi->lpszText = HoldTooltipText(LangStr(IDS_RECOMPARE).c_str());
                    break;
                case CM_FIRSTDIFF:
                    lpnmtdi->lpszText = HoldTooltipText(LangStr(IDS_FIRSTDIFF).c_str());
                    break;
                case CM_PREVDIFF:
                    lpnmtdi->lpszText = HoldTooltipText(LangStr(IDS_PREVDIFF).c_str());
                    break;
                case CM_NEXTDIFF:
                    lpnmtdi->lpszText = HoldTooltipText(LangStr(IDS_NEXTDIFF).c_str());
                    break;
                case CM_LASTDIFF:
                    lpnmtdi->lpszText = HoldTooltipText(LangStr(IDS_LASTDIFF).c_str());
                    break;
                }

                return 0;
            }
            }
            break;
        }
        }
        break;
    }

    case WM_SYSCHAR:
    {
        // prevent the system from beeping when switching to the combo box
        if ((wParam == 'd' || wParam == 'D') && InputEnabled)
            return 0;
        break;
    }

    case sally::filecomp::CloseMessage:
    {
        if (DeliverActionClose(static_cast<std::uintptr_t>(wParam)))
        {
            // All host callbacks have returned. The existing Exit implementation
            // may now destroy this object; touch no members after SendMessage.
            NamedForwardPending = true; NamedForwardCommand = CM_EXIT;
            SendMessageW(HWindow, WM_COMMAND, CM_EXIT, 0);
        }
        return 0;
    }
    case WM_CLOSE:
    {
        if (FilecompReleaseInProgress.load())
        {
            PostMessage(HWindow, WM_COMMAND, CM_EXIT, 0);
            return 0;
        }
        if (NamedActions.Connected())
        {
            if (!InputEnabled) CancelWorker = CW_EXIT; // protected tool cancellation
            else NamedActions.Route(CM_EXIT);
            return 0;
        }
        PostMessage(HWindow, WM_COMMAND, CM_EXIT, 0);
        return 0;
    }

    case WM_SYSCOLORCHANGE:
    {
        UpdateDefaultColors(Colors, Palette);
        ComboBox->ChangeColors();
        if (DataValid)
        {
            FileView[fviLeft]->ReloadConfiguration(CC_COLORS, TRUE);
            FileView[fviRight]->ReloadConfiguration(CC_COLORS, TRUE);
        }
        SendMessage(Rebar->HWindow, uMsg, wParam, lParam);
        if (UsePalette)
        {
            PostMessage(HWindow, WM_QUERYNEWPALETTE, 0, 0);
        }
        break;
    }

    case WM_SETTINGCHANGE:
    {
        // the scrollbar size may have changed; ensure the combo box recalculates the button size
        RECT r;
        GetWindowRect(ComboBox->HWindow, &r);
        SetWindowPos(ComboBox->HWindow, 0, 0, 0,
                     r.right - r.left - 1, r.bottom - r.top,
                     SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE |
                         SWP_NOREDRAW);
        SetWindowPos(ComboBox->HWindow, 0, 0, 0,
                     r.right - r.left, r.bottom - r.top,
                     SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOMOVE);
        break;
    }

    case WM_QUERYNEWPALETTE:
    {
        if (UsePalette)
        {
            HDC dc = GetDC(HWindow);
            HPALETTE oldPalette = SelectPalette(dc, Palette, FALSE);
            RealizePalette(dc);
            SelectPalette(dc, oldPalette, FALSE);
            ReleaseDC(HWindow, dc);
            InvalidateRect(LeftFileViewHWnd, NULL, FALSE);
            UpdateWindow(LeftFileViewHWnd);
            InvalidateRect(RightFileViewHWnd, NULL, FALSE);
            UpdateWindow(RightFileViewHWnd);
            return TRUE;
        }
        return FALSE;
    }

    case WM_PALETTECHANGED:
    {
        if (UsePalette && (HWND)wParam != HWindow)
        {
            HDC dc = GetDC(HWindow);
            HPALETTE oldPalette = SelectPalette(dc, Palette, FALSE);
            RealizePalette(dc);
            SelectPalette(dc, oldPalette, FALSE);
            ReleaseDC(HWindow, dc);

            InvalidateRect(LeftFileViewHWnd, NULL, FALSE);
            UpdateWindow(LeftFileViewHWnd);
            InvalidateRect(RightFileViewHWnd, NULL, FALSE);
            UpdateWindow(RightFileViewHWnd);
        }
        return 0;
    }

    case WM_SETCURSOR:
    {
        if (Wait)
        {
            SetCursor(HWaitCursor);
            return TRUE;
        }
        else
        {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(HWindow, &pt);

            HWND child = ChildWindowFromPoint(HWindow, pt);
            if (child)
            {
                if (SendMessage(child, WM_USER_SETCURSOR, wParam, lParam))
                    return TRUE;
            }
        }
        break;
    }

    case WM_USER_WORKERNOTIFIES:
    {
        BOOL ret = TRUE;
        std::wstring message;
        UINT type = MB_ICONERROR;
        const wchar_t* encoding[2] = {L"", L""};
        switch (wParam)
        {
        case WN_ERROR:
            message = (const wchar_t*)lParam;
            break;

        case WN_WORKER_CANCELED:
        {
            TRACE_I("WN_WORKER_CANCELED");
            switch (CancelWorker)
            {
            case CW_SILENT:
                return 0;
            case CW_EXIT:
                PostMessage(HWindow, WM_COMMAND, CM_EXIT, 0);
                break;
            default:
            {
                if (DataValid)
                {
                    if (!Options.DetailedDifferences)
                    {
                        DetailedDifferences = FALSE;
                        CheckMenuItem(GetMenu(HWindow), CM_DETAILDIFF, MF_BYCOMMAND | (DetailedDifferences ? MF_CHECKED : MF_UNCHECKED));
                    }
                }

                if ((FirstCompare || !Recompare) && CalculatingDetailedDifferences)
                {
                    if (SG->SalMessageBox(HWindow, SPLLoadStrOwned(SG, HLanguage, IDS_DETAILCANCEL).c_str(),
                                          SPLLoadStrOwned(SG, HLanguage, IDS_PLUGINNAME).c_str(), MB_YESNOCANCEL) == IDYES)
                    {
                        // turn off DetailedDifferences
                        DetailedDifferences = FALSE;
                        CheckMenuItem(GetMenu(HWindow), CM_DETAILDIFF, MF_BYCOMMAND | (DetailedDifferences ? MF_CHECKED : MF_UNCHECKED));
                        // and compare again
                        SpawnWorker(Path1WStr.c_str(), Path2WStr.c_str(), FALSE, Options);
                        return 0;
                    }
                }

                message = SPLLoadStrOwned(SG, HLanguage, IDS_CANCELED).c_str();
                type = MB_ICONEXCLAMATION;
            }
            }
            break;
        }

        case WN_NO_DIFFERENCE:
            // NOTE: previously sent WN_TEXT_FILES_DIFFER did provide encoding...
            message = SPLLoadStrOwned(SG, HLanguage, IDS_NODIFFERRENCE).c_str();
            type = MB_ICONINFORMATION;
            break;

        case WN_NO_ALL_DIFFS_IGNORED:
            // NOTE: previously sent WN_TEXT_FILES_DIFFER did provide encoding...
            message = SPLLoadStrOwned(SG, HLanguage, IDS_ALLDIFFSIGNORED).c_str();
            type = MB_ICONINFORMATION;
            break;

        case WN_BINARY_FILES_DIFFER:
        {
            sally::plugin_actions::DialogActionWindow::ChildInputTransition inputs(NamedActions);
            CBinaryCompareResults* res = (CBinaryCompareResults*)lParam;

            DataValid = FALSE;

            // file view data must be released first
            if (FileView[fviLeft])
                FileView[fviLeft]->DestroyData();
            if (FileView[fviRight])
                FileView[fviRight]->DestroyData();

            LinesToChanges.clear();
            ChangesToLines[0].clear();
            ChangesToLines[1].clear();
            ChangesLengths.clear();
            TextChanges.clear();
            Changes.clear();

            // ensure the file view control uses the correct type
            if (FileView[fviLeft] && !FileView[fviLeft]->Is(fvtHex))
            {
                FileView[fviLeft]->DetachWindow();
                delete FileView[fviLeft];
                FileView[fviLeft] = NULL;
            }
            if (!FileView[fviLeft])
            {
                FileView[fviLeft] = new CHexFileViewWindow(fviLeft);
                if (!FileView[fviLeft])
                {
                    ret = FALSE; // do not deallocate buffers provided by CDiffResults
                    message = SPLLoadStrOwned(SG, HLanguage, IDS_LOWMEM).c_str();
                    break;
                }
                FileView[fviLeft]->AttachToWindow(LeftFileViewHWnd);
                // ensure the window gets initialized
                SendMessage(LeftFileViewHWnd, WM_USER_CREATE, 0, 0);
            }

            if (FileView[fviRight] && !FileView[fviRight]->Is(fvtHex))
            {
                FileView[fviRight]->DetachWindow();
                delete FileView[fviRight];
                FileView[fviRight] = NULL;
            }
            if (!FileView[fviRight])
            {
                FileView[fviRight] = new CHexFileViewWindow(fviRight);
                if (!FileView[fviRight])
                {
                    ret = FALSE; // do not deallocate buffers provided by CDiffResults
                    message = SPLLoadStrOwned(SG, HLanguage, IDS_LOWMEM).c_str();
                    break;
                }
                FileView[fviRight]->AttachToWindow(RightFileViewHWnd);
                // ensure the window gets initialized
                SendMessage(RightFileViewHWnd, WM_USER_CREATE, 0, 0);
            }

            FileView[fviLeft]->SetSiblink(FileView[fviRight]);
            FileView[fviRight]->SetSiblink(FileView[fviLeft]);

            DifferencesCount = 0;

            if (
                ((CHexFileViewWindow*)FileView[fviLeft])->SetData(res->FirstChange, Path1WStr.c_str(), res->Files[1].Size) &&
                ((CHexFileViewWindow*)FileView[fviRight])->SetData(res->FirstChange, Path2WStr.c_str(), res->Files[0].Size))
            {
                Options = res->Options;
                Path1WStr = res->Files[0].Name;
                Path2WStr = res->Files[1].Name;
                LeftHeader->SetText(Path1WStr.c_str());
                RightHeader->SetText(Path2WStr.c_str());

                ResetComboBox();

                // ensure all windows get repainted
                InvalidateRect(LeftFileViewHWnd, NULL, FALSE);
                UpdateWindow(LeftFileViewHWnd);
                InvalidateRect(RightFileViewHWnd, NULL, FALSE);
                UpdateWindow(RightFileViewHWnd);
                ShowWindow(HWindow, SW_SHOW);
                SetForegroundWindow(HWindow);
                UpdateWindow(HWindow);

                OutOfRange = FALSE;

                DataValid = TRUE;

                if (res->FirstChange != (QWORD)-1) // select 1st difference if there are any
                    SelectDifference(0, CM_FIRSTDIFF);
            }
            else
            {
                LeftHeader->SetText(L"");
                RightHeader->SetText(L"");
                FileView[fviLeft]->InvalidateData(); // ensure the windows are repainted
                FileView[fviRight]->InvalidateData();
                ret = FALSE; // we will not search for the difference
            }

            break;
        }

        case WN_SETCHANGES:
        {
            // intentionally copy here instead of calling swap
            Changes = *(CBinaryChanges*)lParam;
            if (Changes.size() < MaxBinChanges)
                DifferencesCount = int(Changes.size());
            else
                DifferencesCount = MaxBinChanges;
            //ResetComboBox();
            return (LRESULT)ComboBox->HWindow;
        }

        case WN_GET_CHANGESCOMBO:
            DifferencesCount++;
            OutOfRange = FALSE;
            if ((DifferencesCount < 3) || (SelectedDifference >= DifferencesCount - 2))
                UpdateToolbarButtons(UTB_DIFFSSELECTION);
            return (LRESULT)ComboBox->HWindow;

        case WN_ADD_CHANGE:
        {
            CBinaryChange* change = (CBinaryChange*)lParam;
            if (SelectedDifference == -1)
                SelectedDifference++;                         // Hack to select the first (and so far the only) difference
            if ((size_t)SelectedDifference >= Changes.size()) // NOTE: SelectedDifference can be -1, but size_t is unsigned
                UpdateToolbarButtons(UTB_DIFFSSELECTION);
            Changes.push_back(*change);
            return 0;
        }

        case WN_SET_PROGRESS:
        {
            std::wstring fmt;
            if (HIWORD(lParam))
            {
                CQuadWord qLPARAM(LOWORD(lParam), 0);
                fmt = SPLExpandPluralStringOwned(
                    SG, SPLLoadStrOwned(SG, HLanguage, IDS_MAINWNDHEADERCOMPUTING_PROGRESS_FOUND).c_str(),
                    1, &qLPARAM);
            }
            else
            {
                fmt = SPLLoadStrOwned(SG, HLanguage, IDS_MAINWNDHEADERCOMPUTING_PROGRESS).c_str();
            }
            const wchar_t* path1Name = SG->SalPathFindFileName(Path1WStr.c_str());
            const wchar_t* path2Name = SG->SalPathFindFileName(Path2WStr.c_str());
            const std::wstring caption = SPLFormatStringOwned(
                fmt.c_str(), path1Name, path2Name, LOWORD(lParam), HIWORD(lParam));
            // MAINWINDOW_CLASSNAME is registered wide (dlg_com.cpp), so this window
            // has always been a Unicode window. Building the caption wide and then projecting it
            // through CP_ACP to reach the narrow SetWindowText entry point was loss with nothing on the
            // other side of it.
            SetWindowTextW(HWindow, caption.c_str());
            return 0;
        }

        case WN_CBINIT_FINISHED:
        {
            if (DataValid)
            {
                QWORD offs = ((CHexFileViewWindow*)FileView[fviLeft])->GetFocusedDifference(NULL);
                if (offs != -1)
                {
                    int i = FindDifference(offs);
                    if (i != -1)
                    {
                        OutOfRange = FALSE;
                        SelectDifference(i);
                    }
                }
            }
            return 0;
        }

        case WN_TEXT_FILES_DIFFER:
        {
            _CrtCheckMemory();
            // Patera 2009.05.23: Set to 0 to avoid GPF if files become equal after recompare
            DifferencesCount = 0;
            ret = TextFilesDiffer((CTextCompareResults<char>*)lParam, message, type, encoding);
            _CrtCheckMemory();
            break;
        }

        case WN_UNICODE_FILES_DIFFER:
        {
            // Patera 2009.05.23: Set to 0 to avoid GPF if files become equal after recompare
            DifferencesCount = 0;
            ret = TextFilesDiffer((CTextCompareResults<wchar_t>*)lParam, message, type, encoding);
            break;
        }

        case WN_CALCULATING_DETAILS:
        {
            CalculatingDetailedDifferences = TRUE;
            return 0;
        }

        case WN_COMPARE_FINISHED:
        {
            FirstCompare = FALSE;
            return 0;
        }
        }

        if (!message.empty())
        {
            if (FirstCompare)
            {
                type |= MB_YESNO | MSGBOXEX_ESCAPEENABLED;
                message += L"\n";
                message += SPLLoadStrOwned(SG, HLanguage, IDS_CLOSEDIFF).c_str();
            }
            if (SG->SalMessageBox(HWindow, message.c_str(), SPLLoadStrOwned(SG, HLanguage, IDS_PLUGINNAME).c_str(), type) == IDYES)
                PostMessage(HWindow, WM_COMMAND, CM_EXIT, 0);
        }

        std::wstring captionW;
        if (DataValid)
        {
            std::wstring fmt;
            if (DifferencesCount)
            {
                CQuadWord qDC(DifferencesCount, 0);
                fmt = SPLExpandPluralStringOwned(
                    SG, SPLLoadStrOwned(SG, HLanguage, IDS_MAINWNDHEADER).c_str(), 1, &qDC);
            }
            else
                fmt = SPLLoadStrOwned(SG, HLanguage, (WN_NO_DIFFERENCE == wParam) ? IDS_MAINWNDHEADER_NODIF : IDS_MAINWNDHEADERCOMPUTING2).c_str();
            const wchar_t* path1Name = SG->SalPathFindFileName(Path1WStr.c_str());
            const wchar_t* path2Name = SG->SalPathFindFileName(Path2WStr.c_str());
            captionW = SPLFormatStringOwned(fmt.c_str(), path1Name, encoding[0],
                                            path2Name, encoding[1], DifferencesCount);
        }
        else
            captionW = SPLLoadStrOwned(SG, HLanguage, IDS_PLUGINNAME).c_str();

        SetWindowTextW(HWindow, captionW.c_str());

        if ((wParam != WN_TEXT_FILES_DIFFER) && (wParam != WN_UNICODE_FILES_DIFFER) && (wParam != WN_BINARY_FILES_DIFFER))
        {
            FirstCompare = FALSE;
        }

        if (!DataValid)
        {
            EnableScrollBar(LeftFileViewHWnd, SB_BOTH, ESB_DISABLE_BOTH);
            EnableScrollBar(RightFileViewHWnd, SB_BOTH, ESB_DISABLE_BOTH);
        }

        EnableInput(TRUE);

        SetWait(FALSE);

        return ret;
    }

    case WM_USER_CFGCHNG:
    {
        NamedActions.Invalidate();
        if (ConfigurationGeneration != UINT64_MAX) ++ConfigurationGeneration;
        if (wParam & CC_LAYOUT)
            ApplyHorizontalView(Configuration.HorizontalView);
        if (wParam & CC_COLORS)
        {
            UpdateDefaultColors(Colors, Palette);
            if (UsePalette)
            {
                HDC dc = GetDC(HWindow);
                HPALETTE oldPalette = SelectPalette(dc, Palette, FALSE);
                RealizePalette(dc);
                SelectPalette(dc, oldPalette, FALSE);
                ReleaseDC(HWindow, dc);
            }
        }

        if (DataValid)
        {
            BOOL recompare = FALSE;

            if ((wParam & CC_DEFOPTIONS) &&
                ((wParam & CC_HAVEHWND) == 0 || (HWND)lParam != HWindow))
            {
                // Avoid several dlgs when multiple windows are opened and def opts are changed several times
                if (bOptionsChangedBeingHandled)
                    return 0;

                bOptionsChangedBeingHandled = TRUE;
                const auto window = HWindow;
                const auto content = ContentGeneration;
                const auto configuration = ConfigurationGeneration;
                const auto proposed = DefCompareOptions;
                int ret = SG->SalMessageBox(HWindow, SPLLoadStrOwned(SG, HLanguage, IDS_OPTIONSCHANGED).c_str(), SPLLoadStrOwned(SG, HLanguage, IDS_PLUGINNAME).c_str(),
                                            MB_YESNO | MSGBOXEX_ESCAPEENABLED | MB_ICONQUESTION);
                bOptionsChangedBeingHandled = FALSE;
                if (window != HWindow || !IsWindow(HWindow) || content != ContentGeneration) return 0;
                if (configuration != ConfigurationGeneration || configuration == UINT64_MAX)
                { OptionsChanged = TRUE; return 0; }
                if (ret == IDYES)
                {
                    recompare = TRUE;
                    Options = proposed;
                    PostMessage(HWindow, WM_COMMAND, CM_RECOMPARE, 0);
                }
                else if (ret <= 0)
                {
                    return 0; // AS is being closed, this has been freed!!!!
                }
                else
                {
                    OptionsChanged = TRUE; // so the next recompare asks to load the new options
                }
            }

            if (!recompare)
            {
                if ((wParam & CC_CONTEXT) | (wParam & CC_TABSIZE))
                {
                    // rebuild the scripts
                    if (FileView[fviLeft]->Is(fvtText))
                    {
                        SetWait(TRUE);
                        BOOL cancel;
                        if (!RebuildFileViewScripts(cancel))
                        {
                            if (cancel)
                            {
                                SG->SalMessageBox(HWindow, SPLLoadStrOwned(SG, HLanguage, IDS_CANCELED).c_str(), SPLLoadStrOwned(SG, HLanguage, IDS_PLUGINNAME).c_str(), MB_ICONINFORMATION);
                            }
                            SendMessage(ComboBox->HWindow, CB_RESETCONTENT, 0, 0);
                            SetWindowTextW(HWindow, LangStr(IDS_PLUGINNAME).c_str());
                        }
                        SetWait(FALSE);
                    }
                }
            }

            FileView[fviLeft]->ReloadConfiguration(DWORD(wParam), TRUE);
            FileView[fviRight]->ReloadConfiguration(DWORD(wParam), TRUE);
            if (wParam & CC_FONT)
                LayoutChilds(); // rebuild paired visual rows after BOTH font metrics changed
        }
        return 0;
    }

    case WM_USER_SLITPOSCHANGED:
    {
        SplitProp = *(double*)wParam;
        LayoutChilds();
        return 0;
    }

    case WM_USER_GETREBARHEIGHT:
        return RebarHeight;

    case WM_USER_GETHEADERHEIGHT:
        return HeaderHeight;

    case WM_USER_ACTIVATEWINDOW:
    {
        // if the window is disabled, a message box is likely sitting on top of it;
        // bringing this window to the front would activate it (an issue in an older SS version
        // where comparing identical files showed this window, then a message box about the match,
        // and finally this message arrived, stealing focus from the box and activating the window underneath)
        if (IsWindowEnabled(HWindow))
        {
            ShowWindow(HWindow, ShowCmd /*SW_SHOW*/);
            SetForegroundWindow(HWindow);
        }
        UpdateWindow(HWindow);
        return 0;
    }

    case WM_USER_AUTOCOPY_CHANGED:
        CheckMenuItem(GetMenu(HWindow), CM_AUTOCOPY, Configuration.AutoCopy ? (MF_BYCOMMAND | MF_CHECKED) : (MF_BYCOMMAND | MF_UNCHECKED));
        break;

    case WM_DESTROY:
    {
        NamedActions.Close();
        MainWindowQueue.Remove(HWindow);
        if (!Initialized) return 0;
        ::Configuration.ViewMode = ViewMode;
        ::Configuration.ShowWhiteSpace = ShowWhiteSpace;
        DragAcceptFiles(HWindow, FALSE);

        // destroy the array before the window; if the array is large the window may close while the thread keeps running
        // (array element destruction runs inside it), which causes the thread to be killed while releasing the plugin early
        // release the plugin before it shuts down on its own
        if (FileView[fviLeft])
            FileView[fviLeft]->DestroyData();
        if (FileView[fviRight])
            FileView[fviRight]->DestroyData();

        // release the large structures now; see the note above
        LinesToChanges.clear();
        ChangesToLines[0].clear();
        ChangesToLines[1].clear();
        ChangesLengths.clear();
        TextChanges.clear();

        SaveRebarLayout();

        // if a worker is still running, terminate it
        CancelWorker = CW_SILENT;
        TRACE_I("Waiting 'til worker finished");
        while (1)
        {
            if (MsgWaitForMultipleObjects(1, &WorkerEvent, FALSE, INFINITE, QS_ALLEVENTS | QS_SENDMESSAGE) == WAIT_OBJECT_0)
                break;
            TRACE_I("HaveMessage");
            MSG msg;
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
            {
                if (!ProcessActionMessage(msg) && (sally::plugin_actions::GetConnection() || !filecomp::TranslateCopyAwareAccelerator(HWindow, HAccels, &msg, IDC_DIFFLIST)))
                {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
        }
        TRACE_I("Worker has finished");
        PostQuitMessage(0);
        return 0;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}
