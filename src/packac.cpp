// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "cfgdlg.h"
#include "ui/IPrompter.h"
#include "sally.h"
#include "mainwnd.h"
#include "plugins.h"
#include "zip.h"
#include "usermenu.h"
#include "execute.h"
#include "pack.h"
#include "common/unicode/helpers.h"
#include "common/widepath.h"
#include "common/IFileSystem.h"
#include "common/ArchiverDiscovery.h"
#include "fileswnd.h"
#include "edtlbwnd.h"

//
// ****************************************************************************
// CPackACDialog
//

// dialog procedure of the main dialog
INT_PTR
CPackACDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    SLOW_CALL_STACK_MESSAGE4("CPackACDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // construct the listview
        ListView = new CPackACListView(this);
        if (ListView == NULL)
        {
            TRACE_E(LOW_MEMORY);
            PostMessage(HWindow, WM_COMMAND, IDCANCEL, 0);
            break;
        }
        // subclass listview
        ListView->AttachToControl(HWindow, IDC_ACLIST);
        // create status bar
        HStatusBar = CreateWindowExW(0, STATUSCLASSNAMEW, (LPCWSTR)NULL,
                                    SBARS_SIZEGRIP | WS_CHILD | CCS_BOTTOM | WS_VISIBLE | WS_GROUP,
                                    0, 0, 0, 0, HWindow, (HMENU)IDC_ACSTATUS,
                                    HInstance, NULL);
        if (HStatusBar == NULL)
        {
            TRACE_E("Error creating StatusBar");
            PostMessage(HWindow, WM_COMMAND, IDCANCEL, 0);
            break;
        }
        // the Stop/Restart button becomes the Start button
        SetDlgItemTextW(HWindow, IDB_ACSTOP, LoadStrW(IDS_ACBUTTON_RESCAN));
        // disable OK and enable Drives
        EnableWindow(GetDlgItem(HWindow, IDB_ACDRIVES), TRUE);
        EnableWindow(GetDlgItem(HWindow, IDOK), FALSE);
        // the OK button will not be the default push button now
        PostMessage(GetDlgItem(HWindow, IDOK), BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
        // the Start button becomes the default push button
        PostMessage(HWindow, DM_SETDEFID, IDB_ACSTOP, NULL);
        // load parameters for window layout
        GetLayoutParams();
        // layout the window
        LayoutControls();
        break;
    }
    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDB_ACSTOP:
        {
            // if we are searching, it’s the STOP button; otherwise, Rescan
            if (SearchRunning)
            {
                if (gPrompter->AskYesNo(LoadStrW(IDS_QUESTION), LoadStrW(IDS_WANTTOSTOP)).type == PromptResult::kNo)
                    return TRUE;
                // stop searching on disk
                SalSetEvent(StopSearch);
                return TRUE;
            }
            else
            {
                // Restart button
                // the Stop/Restart button becomes the Stop button again
                SetDlgItemTextW(HWindow, IDB_ACSTOP, LoadStrW(IDS_ACBUTTON_STOP));
                // disable OK and Drives
                EnableWindow(GetDlgItem(HWindow, IDB_ACDRIVES), FALSE);
                EnableWindow(GetDlgItem(HWindow, IDOK), FALSE);
                // the OK button will not be the default push button now
                PostMessage(GetDlgItem(HWindow, IDOK), BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
                // the STOP button becomes the default push button
                HWND focus = GetFocus();
                PostMessage(HWindow, DM_SETDEFID, IDB_ACSTOP, NULL);
                if (focus != ListView->HWindow && focus != GetDlgItem(HWindow, IDC_ACMODCUSTOM))
                {
                    // if the focus was on one of the buttons, we must return it there
                    PostMessage(GetDlgItem(HWindow, IDB_ACSTOP), BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
                    PostMessage(focus, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
                }
                // create the event again to signal interruption of searching
                StopSearch = SalCreateEvent(true, false);
                // and start the searching thread
                SearchRunning = TRUE;
                DWORD threadID;
                if (StopSearch != NULL)
                    HSearchThread = SalCreateThread(PackACDiskSearchThread, this, &threadID);
                else
                {
                    TRACE_E("Unable to create stop searching event, so also cannot create searching thread.");
                    HSearchThread = NULL;
                }
                if (HSearchThread == NULL)
                {
                    if (StopSearch != NULL)
                        TRACE_E("Unable to create searching thread.");
                    SearchRunning = FALSE;
                    PostMessage(HWindow, WM_USER_ACFINDFINISHED, 0, 0);
                }
            }
            break;
        }
        case IDCANCEL:
        {
            // if the second thread is running, ask the user...
            if (SearchRunning)
            {
                if (gPrompter->AskYesNo(LoadStrW(IDS_QUESTION), LoadStrW(IDS_CANCELOPERATION)).type == PromptResult::kNo)
                    return TRUE;
                // stop searching on disk
                SalSetEvent(StopSearch);
                WillExit = TRUE;
                return TRUE;
            }
            break;
        }
        case IDB_ACDRIVES:
        {
            CPackACDrives(HLanguage, IDD_ACDRIVES, IDD_ACDRIVES, HWindow, DrivesList).Execute();
            break;
        }
        }
        break;
    }
    case WM_NOTIFY:
    {
        if (wParam == IDC_ACLIST)
        {
            switch (((LPNMHDR)lParam)->code)
            {
            case LVN_GETDISPINFO:
            {
                // show the item and its state (we hold the data, not the listview)
                LV_DISPINFO* info = (LV_DISPINFO*)lParam;
                int index;
                CPackACPacker* packer = ListView->GetPacker(info->item.iItem, &index);
                // if text was requested, provide it
                // GetText() has always returned const wchar_t* (even in the narrow
                // build - this listview apparently already receives it as wide text at runtime);
                // the cast just needs to track pszText's own per-build width now.
                if (info->item.mask & LVIF_TEXT)
                    info->item.pszText = (wchar_t*)packer->GetText(index, info->item.iSubItem);
                // if the checkbox icon was requested, provide it too
                if ((info->item.mask & LVIF_STATE) &&
                    (info->item.stateMask & LVIS_STATEIMAGEMASK))
                {
                    info->item.state &= ~LVIS_STATEIMAGEMASK;
                    info->item.state |= packer->GetSelectState(index) << 12;
                }
                break;
            }
            }
        }
        break;
    }
    case WM_SIZE:
    {
        LayoutControls();
        break;
    }
    case WM_GETMINMAXINFO:
    {
        // minimum window size
        LPMINMAXINFO lpmmi = (LPMINMAXINFO)lParam;
        lpmmi->ptMinTrackSize.x = MinDlgW;
        lpmmi->ptMinTrackSize.y = MinDlgH;
        break;
    }
    case WM_USER_ACADDFILE:
    {
        // the searching thread added a file, repaint the affected area
        UpdateListViewItems((int)wParam);
        return TRUE;
    }
    case WM_USER_ACERROR:
    {
        // we have a problem, so let the user know...
        // if we are an icon, jump up, restore the window
        if (IsIconic(HWindow))
            ShowWindow(HWindow, SW_RESTORE);
        // and display the error
        // wide: the WPARAM text comes straight from LoadStrW's ring buffer at the
        // SendMessage producer sites below - both sides of this round trip widened together.
        MessageBoxW(HWindow, (WCHAR*)wParam, LoadStrW(IDS_ERRORFINDINGFILE), MB_OK | MB_ICONEXCLAMATION);
        return TRUE;
    }
    case WM_USER_ACSEARCHING:
    {
        // the searching thread sent us a new path it is working on, so we trim the trailing slash
        // the producer (DirectorySearch) now mallocs a wchar_t buffer; a
        // WPARAM carries no type, so both ends of this round trip had to widen in one change.
        if (((wchar_t*)wParam)[SalStrLen((wchar_t*)wParam) - 1] == L'\\')
            ((wchar_t*)wParam)[SalStrLen((wchar_t*)wParam) - 1] = L'\0';
        // display it
        SetDlgItemTextW(HWindow, IDC_ACSTATUS, (wchar_t*)wParam);
        // and free the memory
        free((wchar_t*)wParam);
        return TRUE;
    }
    case WM_USER_ACFINDFINISHED:
    {
        // wait for the searching thread to really finish and clean up
        if (HSearchThread != NULL)
        {
            SalWaitForSingleObject(HSearchThread, INFINITE);
            SalCloseThread(HSearchThread);
            HSearchThread = NULL;
        }
        // release the signaling event
        if (StopSearch != NULL)
        {
            SalCloseEvent(StopSearch);
            StopSearch = NULL;
        }
        // if the thread ended because we are closing the window, continue with closing
        if (WillExit)
            PostMessage(HWindow, WM_COMMAND, MAKELONG(IDCANCEL, 0), 0);
        else
        {
            // restore everything back to normal
            SetDlgItemTextW(HWindow, IDB_ACSTOP, LoadStrW(IDS_ACBUTTON_RESCAN));
            SetDlgItemTextW(HWindow, IDC_ACSTATUS, LoadStrW(IDS_ACSTATUSDONE));
            EnableWindow(GetDlgItem(HWindow, IDB_ACDRIVES), TRUE);
            EnableWindow(GetDlgItem(HWindow, IDOK), TRUE);
            // fix the default push button
            HWND focus = GetFocus();
            PostMessage(HWindow, DM_SETDEFID, IDOK, NULL);
            if (focus != ListView->HWindow && focus != GetDlgItem(HWindow, IDC_ACMODCUSTOM))
            {
                // if the focus was on one of the buttons, restore it there
                PostMessage(GetDlgItem(HWindow, IDOK), BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
                PostMessage(focus, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
            }
        }
        return TRUE;
    }

    case WM_SYSCOLORCHANGE:
    {
        ListView_SetBkColor(GetDlgItem(HWindow, IDC_ACLIST), GetSysColor(COLOR_WINDOW));
        break;
    }
    }
    // default message processing
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

// store initial dialog dimensions for resizing
void CPackACDialog::GetLayoutParams()
{
    CALL_STACK_MESSAGE1("CPackACDialog::GetLayoutParams()");
    // minimum dialog dimensions
    RECT wr;
    GetWindowRect(HWindow, &wr);
    MinDlgW = wr.right - wr.left;
    MinDlgH = wr.bottom - wr.top;

    // client area of the window
    RECT cr;
    GetClientRect(HWindow, &cr);

    // helper dimensions for converting non-client and client coordinates
    int windowMargin = ((wr.right - wr.left) - (cr.right)) / 2;
    int captionH = wr.bottom - wr.top - cr.bottom - windowMargin;

    // space on the left and right between the dialog frame and controls
    RECT br;
    GetWindowRect(GetDlgItem(HWindow, IDC_ACLIST), &br);
    HMargin = br.left - wr.left - windowMargin;

    // space at the bottom between buttons and the status bar
    VMargin = HMargin;

    // button dimensions
    GetWindowRect(GetDlgItem(HWindow, IDB_ACDRIVES), &br);
    ButtonW1 = br.right - br.left;
    GetWindowRect(GetDlgItem(HWindow, IDB_ACSTOP), &br);
    ButtonW2 = br.right - br.left;
    GetWindowRect(GetDlgItem(HWindow, IDOK), &br);
    ButtonW3 = br.right - br.left;
    ButtonH = br.bottom - br.top;
    GetWindowRect(GetDlgItem(HWindow, IDCANCEL), &br);
    ButtonW4 = br.right - br.left;
    ButtonMargin = br.right;
    GetWindowRect(GetDlgItem(HWindow, IDHELP), &br);
    ButtonW5 = br.right - br.left;
    ButtonMargin = br.left - ButtonMargin;

    // status bar height
    GetWindowRect(HStatusBar, &br);
    StatusHeight = br.bottom - br.top;

    // checkbox height
    CheckH = br.bottom - br.top;

    // position of the results list
    GetWindowRect(GetDlgItem(HWindow, IDC_ACLIST), &br);
    ListY = br.top - wr.top - captionH;
}

// resize the dialog window
void CPackACDialog::LayoutControls()
{
    CALL_STACK_MESSAGE1("CPackACDialog::LayoutControls()");
    RECT clientRect;

    // take the available size
    GetClientRect(HWindow, &clientRect);
    clientRect.bottom -= StatusHeight;

    // then perform all changes in one block
    HDWP hdwp = HANDLES(BeginDeferWindowPos(8));
    if (hdwp != NULL)
    {
        // position the status bar
        hdwp = HANDLES(DeferWindowPos(hdwp, HStatusBar, NULL,
                                      0, clientRect.bottom, clientRect.right, StatusHeight,
                                      SWP_NOZORDER));

        // position the Help button
        hdwp = HANDLES(DeferWindowPos(hdwp, GetDlgItem(HWindow, IDHELP), NULL,
                                      clientRect.right - ButtonW5 - HMargin,
                                      clientRect.bottom - ButtonH - VMargin,
                                      0, 0, SWP_NOSIZE | SWP_NOZORDER));

        // position the Cancel button
        hdwp = HANDLES(DeferWindowPos(hdwp, GetDlgItem(HWindow, IDCANCEL), NULL,
                                      clientRect.right - (ButtonW4 + ButtonW5) - HMargin - ButtonMargin,
                                      clientRect.bottom - ButtonH - VMargin,
                                      0, 0, SWP_NOSIZE | SWP_NOZORDER));

        // position the OK button
        hdwp = HANDLES(DeferWindowPos(hdwp, GetDlgItem(HWindow, IDOK), NULL,
                                      clientRect.right - (ButtonW3 + ButtonW4 + ButtonW5) - HMargin - ButtonMargin * 2,
                                      clientRect.bottom - ButtonH - VMargin,
                                      0, 0, SWP_NOSIZE | SWP_NOZORDER));

        // position the Stop/Rescan button
        hdwp = HANDLES(DeferWindowPos(hdwp, GetDlgItem(HWindow, IDB_ACSTOP), NULL,
                                      clientRect.right - (ButtonW2 + ButtonW3 + ButtonW4 + ButtonW5) - HMargin - ButtonMargin * 3,
                                      clientRect.bottom - ButtonH - VMargin,
                                      0, 0, SWP_NOSIZE | SWP_NOZORDER));

        // position the Drives button
        hdwp = HANDLES(DeferWindowPos(hdwp, GetDlgItem(HWindow, IDB_ACDRIVES), NULL,
                                      clientRect.right - (ButtonW1 + ButtonW2 + ButtonW3 + ButtonW4 + ButtonW5) - HMargin - ButtonMargin * 4,
                                      clientRect.bottom - ButtonH - VMargin,
                                      0, 0, SWP_NOSIZE | SWP_NOZORDER));

        // position the Custom archivers check box
        hdwp = HANDLES(DeferWindowPos(hdwp, GetDlgItem(HWindow, IDC_ACMODCUSTOM), NULL,
                                      HMargin, clientRect.bottom - VMargin - ButtonH / 2 - CheckH / 2,
                                      0, 0, SWP_NOSIZE | SWP_NOZORDER));

        // position and stretch the list view
        hdwp = HANDLES(DeferWindowPos(hdwp, GetDlgItem(HWindow, IDC_ACLIST), NULL,
                                      HMargin, ListY, clientRect.right - HMargin * 2,
                                      clientRect.bottom - ListY - ButtonH - VMargin * 2,
                                      SWP_NOZORDER));
        // block finished
        HANDLES(EndDeferWindowPos(hdwp));
    }
    // and adjust the column width in the list view
    ListView->SetColumnWidth();
}

// the actual (and recursive :-) ) function for disk searching
BOOL CPackACDialog::DirectorySearch(const std::wstring& path)
{
    // CALL_STACK_MESSAGE formats stay narrow (bug-report floor); %ls takes the wide argument.
    CALL_STACK_MESSAGE2("CPackACDialog::DirectorySearch(%ls)", path.c_str());

    // report to the boss what we are working on
    // WM_USER_ACSEARCHING transfers ownership to the dialog thread, which frees the allocation.
    const size_t pathLen = path.length();
    if (pathLen > (std::numeric_limits<DWORD>::max)() / sizeof(wchar_t) - 1)
    {
        SendMessage(HWindow, WM_USER_ACERROR, (WPARAM)LoadStrW(IDS_PACKERR_NOMEM), NULL);
        return TRUE;
    }
    const DWORD workNameBytes = static_cast<DWORD>((pathLen + 1) * sizeof(wchar_t));
    wchar_t* workName = (wchar_t*)malloc(workNameBytes);
    if (workName == NULL)
    {
        SendMessage(HWindow, WM_USER_ACERROR, (WPARAM)LoadStrW(IDS_PACKERR_NOMEM), NULL);
        TRACE_E(LOW_MEMORY);
        return TRUE;
    }
    std::wmemcpy(workName, path.c_str(), pathLen + 1);
    // send the name; the receiver will free the memory
    // WM_USER_ACSEARCHING carries this buffer as a WPARAM, which erases its type -
    // the handler in DialogProc casts it back and was widened in the same change.
    if (!PostMessage(HWindow, WM_USER_ACSEARCHING, (WPARAM)workName, 0))
        // if it failed, never mind...
        free(workName);

    const std::wstring searchMask = path + L"*";

    // set up some variables
    BOOL mustStop = FALSE;
    WIN32_FIND_DATAW findData;
    // try to find the first file
    HANDLE fileFind = SalFindFirstFileHW(searchMask.c_str(), &findData);
    if (fileFind != INVALID_HANDLE_VALUE)
    {
        do
        {
            // findData.cFileName is the truth; the WideCharToMultiByte copy that
            // used to stand here narrowed it through CP_ACP only to feed narrow parameters that
            // are all wide now.
            const wchar_t* cFileName = findData.cFileName;
            unsigned int nameLen = (unsigned int)wcslen(cFileName);
            if ((findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                // it is a file; now check if it is an exe
                if (nameLen > 4 &&
                    (cFileName[nameLen - 1] == L'e' || cFileName[nameLen - 1] == L'E') &&
                    (cFileName[nameLen - 2] == L'x' || cFileName[nameLen - 2] == L'X') &&
                    (cFileName[nameLen - 3] == L'e' || cFileName[nameLen - 3] == L'E') &&
                    cFileName[nameLen - 4] == L'.')
                {
                    // determine the program type
                    const std::wstring fullName = path + cFileName;
                    const auto type = sally::packers::ArchiverBinary(*gFileSystem, fullName);
                    if (type == sally::packers::BinaryKind::Invalid)
                    {
                        TRACE_IW(L"Invalid executable or error getting type: " << fullName.c_str());
                        continue;
                    }
                    // and see whether we are interested in it
                    mustStop |= ListView->ConsiderItem(path.c_str(), cFileName,
                                                       findData.ftLastWriteTime,
                                                       CQuadWord(findData.nFileSizeLow,
                                                                 findData.nFileSizeHigh),
                                                       type == sally::packers::BinaryKind::Pe ? EXE_32BIT : EXE_16BIT);
                }
            }
            else
            {
                // we have a directory - exclude '.' and '..'
                if (cFileName[0] != 0 &&
                    (cFileName[0] != L'.' ||
                     (cFileName[1] != L'\0' &&
                      (cFileName[1] != L'.' || cFileName[2] != L'\0'))))
                {
                    const std::wstring newPath = path + cFileName + L"\\";
                    mustStop |= DirectorySearch(newPath);
                }
            }
            // check whether an interruption has been signaled
            DWORD ret = SalWaitForSingleObject(StopSearch, 0);
            if (ret != WAIT_TIMEOUT)
                mustStop = TRUE;
        } while (SalLPFindNextFile(fileFind, &findData) && !mustStop);
        SalLPFindClose(fileFind);
    }
    // and done
    return mustStop;
}

// start recursive search for all local fixed drives
DWORD
CPackACDialog::DiskSearch()
{
    CALL_STACK_MESSAGE1("CPackACDialog::DiskSearch()");
    // initialize tracing for the new thread
    SetThreadNameInVCAndTrace(L"AutoConfig");
    TRACE_I("Begin");

    // sanity checking
    if (DrivesList == NULL || *DrivesList == NULL || **DrivesList == L'\0')
        TRACE_I("The list of drives is empty...");
    else
    {
        wchar_t* drive = *DrivesList;
        // go through all drives we have
        BOOL mustStop = FALSE;
        while (*drive != L'\0' && !mustStop)
        {
            // and off we go...
            TRACE_IW(L"Searching drive " << drive);
            mustStop = DirectorySearch(std::wstring(drive));
            // move to the next one in the list
            while (*drive != L'\0')
                drive++;
            // skip the terminating null
            drive++;
        }
    }
    // notify that searching has finished
    PostMessage(HWindow, WM_USER_ACFINDFINISHED, 0, 0);
    // we are no longer searching
    SearchRunning = FALSE;
    TRACE_I("End");
    return 0;
}

// wrapper for the search function with exception handling
unsigned int
CPackACDialog::PackACDiskSearchThreadEH(void* instance)
{
#ifndef CALLSTK_DISABLE
    SAL_TRY
    {
#endif // CALLSTK_DISABLE
        // call the actual search
        return ((CPackACDialog*)instance)->DiskSearch();
#ifndef CALLSTK_DISABLE
    }
    SAL_EXCEPT(CCallStack::HandleException(GetExceptionInformation()))
    {
        TRACE_I("PackACDiskSearchThreadEH: calling ExitProcess(1).");
        gProcess->TerminateCurrentProcess(1); // harder exit (this call still performs some operations)
        return 1;
    }
#endif // CALLSTK_DISABLE
}

// wrapper for the wrapper for searching - this time a static function called from CreateThread
DWORD WINAPI
CPackACDialog::PackACDiskSearchThread(void* param)
{
#ifndef CALLSTK_DISABLE
    CCallStack stack;
#endif // CALLSTK_DISABLE
    return PackACDiskSearchThreadEH(param);
}

// function called before starting and after closing the dialog for data transfer
void CPackACDialog::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CPackACDialog::Transfer()");
    // are we starting or ending?
    if (ti.Type == ttDataToWindow)
    {
        // create a table of packers to search for
        APackACPackersTable* table = new APackACPackersTable(20, 10);
        int i;
        for (i = 0; i < ArchiverConfig->GetArchiversCount(); i++)
        {
            if (ArchiverConfig->ArchiverExesAreSame(i))
            {
                table->Add(new CPackACPacker(i, Packer_Standalone, ArchiverConfig->GetPackerVariable(i),
                                             ArchiverConfig->GetPackerExecutable(i),
                                             ArchiverConfig->GetArchiverType(i)));
            }
            else
            {
                table->Add(new CPackACPacker(i, Packer_Packer, ArchiverConfig->GetPackerVariable(i),
                                             ArchiverConfig->GetPackerExecutable(i),
                                             ArchiverConfig->GetArchiverType(i)));
                table->Add(new CPackACPacker(i, Packer_Unpacker, ArchiverConfig->GetUnpackerVariable(i),
                                             ArchiverConfig->GetUnpackerExecutable(i),
                                             ArchiverConfig->GetArchiverType(i)));
            }
        }
        // put it into the list view
        ListView->Initialize(table);
        // checkbox checked by default
        int value = 1;
        ti.CheckBox(IDC_ACMODCUSTOM, value);
        // not searching yet
        SearchRunning = FALSE;
    }
    else
    {
        int doCustom;
        // read the value of the checkbox
        ti.CheckBox(IDC_ACMODCUSTOM, doCustom);
        using namespace sally::packers;
        Discovery programs;
        for (int i = 0; i < ListView->GetPackersCount(); ++i)
        {
            CPackACPacker* packer = ListView->GetPacker(i);
            const wchar_t* fullName = packer->GetSelectedFullName();
            const auto kind = packer->GetPackerType() == Packer_Unpacker ? ProgramKind::Unpack
                              : packer->GetPackerType() == Packer_Packer ? ProgramKind::Pack
                                                                         : ProgramKind::Either;
            programs.push_back({packer->GetArchiverIndex(), kind, fullName ? fullName : L"", packer->GetCount() != 0});
        }
        auto& formats = PackerFormatConfig;
        std::vector<sally::archives::ArchiveAssociationLine> lines;
        for (int i = 0; i < formats.GetFormatsCount(); ++i)
            lines.push_back({formats.GetExt(i), formats.GetUsePacker(i) != FALSE, formats.GetPackerIndex(i), formats.GetUnpackerIndex(i)});
        const auto before = lines;
        ArchiverExecutables paths;
        auto packers = PackerConfig.Entries();
        auto unpackers = UnpackerConfig.Entries();
        ApplyDiscovery(programs, paths, lines, packers, unpackers, doCustom != 0,
                       [](int id)
                       { return LoadStrOwned(id); });
        if (lines != before)
        {
            CPackerFormatConfig staged;
            for (const auto& line : lines)
            {
                const int pos = staged.AddFormat();
                if (pos < 0 || !staged.SetFormat(pos, line.ext.c_str(), line.usePacker, line.packerIndex, line.unpackerIndex, FALSE))
                {
                    ti.ErrorOn(IDC_ACLIST);
                    return;
                }
            }
            if (!staged.BuildArray())
            {
                ti.ErrorOn(IDC_ACLIST);
                return;
            }
            formats.Swap(staged);
        }
        if (doCustom)
        {
            PackerConfig.Entries() = std::move(packers);
            UnpackerConfig.Entries() = std::move(unpackers);
        }
        for (const auto& program : programs)
        {
            if (program.chosen.empty())
                continue;
            const auto path = ArchiverExecutable(paths, program.Variable());
            if (program.kind == ProgramKind::Unpack)
                ArchiverConfig->SetUnpackerExeFile(program.index, path.c_str());
            else
                ArchiverConfig->SetPackerExeFile(program.index, path.c_str());
        }
    }
}

// handle a request to add an item to the list view
void CPackACDialog::UpdateListViewItems(int index)
{
    CALL_STACK_MESSAGE2("CPackACDialog::UpdateListViewItems(%d)", index);
    if (ListView != NULL)
    {
        LV_ITEM item;
        item.mask = 0;
        item.iItem = index;
        item.iSubItem = 0;
        ListView_InsertItem(ListView->HWindow, &item);
    }
}

//****************************************************************************
//
// CPackACPacker
//

// return the number of packers in the array
int CPackACPacker::GetCount()
{
    SLOW_CALL_STACK_MESSAGE1("CPackACPacker::GetCount()");
    int count;
    FoundDataCriticalSection.Enter();
    count = Found.Count;
    FoundDataCriticalSection.Leave();
    return count;
}

// toggle the file selection (invert the checkbox)
void CPackACPacker::InvertSelect(int index)
{
    CALL_STACK_MESSAGE2("CPackACPacker::InvertSelect(%d)", index);
    if (index >= 0)
    {
        FoundDataCriticalSection.Enter();
        Found.InvertSelect(index);
        FoundDataCriticalSection.Leave();
    }
}

// return the text that belongs in the given column
const wchar_t*
CPackACPacker::GetText(int index, int column)
{
    CALL_STACK_MESSAGE3("CPackACPacker::GetText(%d, %d)", index, column);
    const wchar_t* ret;
    if (index >= 0)
    {
        FoundDataCriticalSection.Enter();
        ret = Found[index]->GetText(column);
        FoundDataCriticalSection.Leave();
    }
    else
    {
        if (column == 0)
            ret = Title;
        else
            ret = L"";
    }
    return ret;
}

// return whether the item is selected or not (or if it is a header)
int CPackACPacker::GetSelectState(int index)
{
    CALL_STACK_MESSAGE2("CPackACPacker::GetSelectState(%d)", index);
    int ret;
    if (index >= 0)
    {
        FoundDataCriticalSection.Enter();
        BOOL sel = Found[index]->IsSelected();
        FoundDataCriticalSection.Leave();
        if (sel)
            // selected
            ret = 2;
        else
            // not selected
            ret = 1;
    }
    else
        // header
        ret = 0;
    return ret;
}

// check whether we want the given program and if so, add it
int CPackACPacker::CheckAndInsert(const wchar_t* path, const wchar_t* fileName, FILETIME lastWriteTime,
                                  const CQuadWord& size, EPackExeType exeType)
{
    CALL_STACK_MESSAGE3("CPackACPacker::CheckAndInsert(%ls, %ls, , , )", path, fileName);
    if (exeType == Type && sally::packers::ArchiverNameMatches(Name, fileName))
    {
        std::wstring fullName = std::wstring(path) + fileName;
        // we found a new item, check whether it is new for us
        int i;
        for (i = 0; i < Found.Count; i++)
        {
            const wchar_t* n2 = Found.At(i)->FullName.c_str();
            // if we already have it, return
            if (!wcscmp(fullName.c_str(), n2))
            {
                return 0;
            }
        }
        // and add it
        CPackACFound* newItem = new CPackACFound;
        if (newItem != NULL)
        {
            // initialize it
            BOOL good = newItem->Set(fullName.c_str(), size, lastWriteTime);
            int index;
            if (good)
            {
                FoundDataCriticalSection.Enter();
                // and add it to the array
                index = Found.AddAndCheck(newItem);
                if (!Found.IsGood())
                {
                    Found.ResetState();
                    good = FALSE;
                }
                FoundDataCriticalSection.Leave();
            }
            // now check how we ended up
            if (good)
                return index + 1;
            else
            {
                delete newItem;
                newItem = NULL;
            }
        }
        if (newItem == NULL)
            return -1;
    }
    return 0;
}

//****************************************************************************
//
// CPackACArray
//

// ensures  only the newest item is selected and add it to the array
int CPackACArray::AddAndCheck(CPackACFound* member)
{
    CALL_STACK_MESSAGE1("CPackACArray::AddAndCheck()");
    // if it is the first one, it will be selected
    if (Count == 0)
        member->Selected = TRUE;
    else
    {
        int i;
        for (i = 0; i < Count; i++)
            // compare with the currently selected item
            if (At(i)->Selected && SalCompareFileTime(&At(i)->LastWrite, &member->LastWrite) == -1)
            {
                // if it is newer, replace the selection
                At(i)->Selected = FALSE;
                member->Selected = TRUE;
            }
    }
    // and insert into the array
    return TIndirectArray<CPackACFound>::Add(member);
}

// toggle the checkbox state of an item
void CPackACArray::InvertSelect(int index)
{
    CALL_STACK_MESSAGE2("CPackACArray::InvertSelect(%d)", index);
    // the user must be allowed to select nothing
    if (At(index)->Selected)
        At(index)->Selected = FALSE;
    else
    {
        // but only one item can be selected
        int i;
        for (i = 0; i < Count; i++)
            At(i)->Selected = (i == index);
    }
}

// return the FullName of the selected item
const wchar_t*
CPackACArray::GetSelectedFullName()
{
    CALL_STACK_MESSAGE1("CPackACArray::GetSelectedFullName()");
    // search all and return the selected one
    int i;
    for (i = 0; i < Count; i++)
        if (At(i)->Selected)
            return At(i)->FullName.c_str();
    // if none is selected, return NULL
    return NULL;
}

//****************************************************************************
//
// CPackACListView
//

// return the number of already found packers (including headings)
int CPackACListView::GetCount()
{
    CALL_STACK_MESSAGE1("CPackACListView::GetCount()");
    // if the table is missing ,there are 0 items
    if (PackersTable == NULL)
        return 0;
    // go through all table items
    int count = 0;
    int i;
    for (i = 0; i < PackersTable->Count; i++)
    {
        // ask each how many entries it has and add the heading as well
        count += PackersTable->At(i)->GetCount() + 1;
    }
    // return the result
    return count;
}

// toggle the checkbox state of the given item
void CPackACListView::InvertSelect(int index)
{
    CALL_STACK_MESSAGE2("CPackACListView::InvertSelect(%d)", index);
    unsigned int archiver, arcIndex;
    // find indices of the selected archiver
    if (PackersTable != NULL && !FindArchiver(index, &archiver, &arcIndex))
    {
        // toggle the checkbox state with control of the rest of the group
        PackersTable->At(archiver)->InvertSelect(arcIndex);
        // redraw the items that may have changed
        ListView_RedrawItems(HWindow, index - arcIndex,
                             index - arcIndex + PackersTable->At(archiver)->GetCount() - 1);
        // scroll the clicked item into the visible area
        ListView_EnsureVisible(HWindow, index, FALSE);
        // and redraw what is necessary
        UpdateWindow(HWindow);
    }
}

// return the found archiver based on the item from the listview
CPackACPacker*
CPackACListView::GetPacker(int item, int* index)
{
    CALL_STACK_MESSAGE2("CPackACListView::GetPacker(%d, )", item);
    // consistency check
    if (PackersTable == NULL)
        return NULL;
    unsigned int archiver, arcIndex;
    // try to find the archiver
    if (FindArchiver(item, &archiver, &arcIndex))
        // it is a heading
        *index = -1;
    else
        // it is an archiver
        *index = arcIndex;
    // return the desired archiver
    return PackersTable->At(archiver);
}

// find an archiver by the index in the list view
BOOL CPackACListView::FindArchiver(unsigned int listViewIndex,
                                   unsigned int* archiver, unsigned int* arcIndex)
{
    CALL_STACK_MESSAGE2("CPackACListView::FindArchiver(%u, , )", listViewIndex);
    unsigned int totalCount = 0;
    *archiver = 0;
    while (*archiver < (unsigned int)PackersTable->Count &&
           totalCount + 1 + PackersTable->At(*archiver)->GetCount() <= listViewIndex)
    {
        totalCount += PackersTable->At(*archiver)->GetCount() + 1;
        (*archiver)++;
    }
    if (*archiver >= (unsigned int)PackersTable->Count)
    {
        TRACE_E("Index is out of range - unable to find appropriate record");
        *archiver = 0;
        *arcIndex = 0;
        return TRUE;
    }
    *arcIndex = listViewIndex - totalCount;
    if (*arcIndex == 0)
        return TRUE;
    else
    {
        (*arcIndex)--;
        return FALSE;
    }
}

// initialize the list view
void CPackACListView::Initialize(APackACPackersTable* table)
{
    CALL_STACK_MESSAGE1("CPackACListView::Initialize()");
    // finally we have the data
    PackersTable = table;
    // set the columns
    InitColumns();
    // set the initial number of items in the listview
    ListView_SetItemCount(HWindow, GetCount());
    // set focus on the first listview item
    ListView_SetItemState(HWindow, 0, LVIS_FOCUSED | LVIS_SELECTED, LVIS_FOCUSED | LVIS_SELECTED);
}

// set the headers and basic widths of the listview columns
BOOL CPackACListView::InitColumns()
{
    CALL_STACK_MESSAGE1("CPackACListView::InitColumns()");
    LVCOLUMNW lvc;
    // header table
    int header[4] = {IDS_ACCOLUMN1, IDS_ACCOLUMN2, IDS_ACCOLUMN3, IDS_ACCOLUMN4};

    lvc.mask = LVCF_FMT | LVCF_TEXT | LVCF_SUBITEM;
    // create all columns
    int i;
    for (i = 0; i < 4; i++)
    {
        // FullName is left aligned, others are right aligned
        if (i == 0)
            lvc.fmt = LVCFMT_LEFT;
        else
            lvc.fmt = LVCFMT_RIGHT;
        // header
        std::wstring headerText = LoadStrOwned(header[i]);
        lvc.pszText = headerText.data();
        // column number
        lvc.iSubItem = i;
        // and create the column
        if (SendMessageW(HWindow, LVM_INSERTCOLUMNW, i, (LPARAM)&lvc) == -1)
            return FALSE;
    }

    // set initial widths of the size, date and time columns
    ListView_SetColumnWidth(HWindow, 3, (int)SendMessageW(HWindow, LVM_GETSTRINGWIDTHW, 0, (LPARAM)L"00:00:00") + 20);
    ListView_SetColumnWidth(HWindow, 2, (int)SendMessageW(HWindow, LVM_GETSTRINGWIDTHW, 0, (LPARAM)L"00.00.0000") + 20);
    ListView_SetColumnWidth(HWindow, 1, (int)SendMessageW(HWindow, LVM_GETSTRINGWIDTHW, 0, (LPARAM)L"000 000") + 20);
    // calculate the width of the fullname column
    SetColumnWidth();

    // enable checkboxes
    ListView_SetExtendedListViewStyle(HWindow, LVS_EX_CHECKBOXES);
    // we keep the checkbox state, windows ask for it
    ListView_SetCallbackMask(HWindow, LVIS_STATEIMAGEMASK);
    // done
    return TRUE;
}

// set the column widths in the listview based on the window size
void CPackACListView::SetColumnWidth()
{
    CALL_STACK_MESSAGE1("CPackACListView::SetColumnWidth()");
    RECT r;
    // find out the size we must fit into
    GetClientRect(HWindow, &r);
    // total width
    DWORD cx = r.right - r.left - 1;
    // subtract the sizes of the fixed columns (size, date, time)
    cx -= ListView_GetColumnWidth(HWindow, 1) + ListView_GetColumnWidth(HWindow, 2) +
          ListView_GetColumnWidth(HWindow, 3) - 1;
    // subtract the scrollbar
    DWORD style = (DWORD)GetWindowLongPtr(HWindow, GWL_STYLE);
    if (!(style & WS_VSCROLL))
        cx -= GetSystemMetrics(SM_CXHSCROLL);
    // and set the width of the variable column (fullname)
    ListView_SetColumnWidth(HWindow, 0, cx);
}

// check the found file and if it is an archiver we want, add it to the Found array
BOOL CPackACListView::ConsiderItem(const wchar_t* path, const wchar_t* fileName, FILETIME lastWriteTime,
                                   const CQuadWord& size, EPackExeType type)
{
    CALL_STACK_MESSAGE4("CPackACListView::ConsiderItem(%ls, %ls, , , %d)", path, fileName, type);

    // consistency check
    if (PackersTable == NULL)
        return TRUE;
    // initialization
    BOOL stop = FALSE;
    int totalCount = 0;
    // go through all packers to see if it is the one we are looking for
    int i;
    for (i = 0; i < PackersTable->Count; i++)
    {
        // take the packer
        CPackACPacker* item = PackersTable->At(i);
        // do we want it?
        int ret = item->CheckAndInsert(path, fileName, lastWriteTime, size, type);
        if (ret < 0)
        {
            // some problem with the array
            SendMessage(ACDialog->HWindow, WM_USER_ACERROR, (WPARAM)LoadStrW(IDS_CANTSHOWRESULTS), NULL);
            TRACE_E("Problems with array detected.");
            stop = TRUE;
        }
        else if (ret > 0)
        {
            TRACE_IW(L"Packer " << fileName << L" in location " << path << L" found and added");
            // we added an item, redraw from the start of the category onward (without the heading)
            SendMessage(ACDialog->HWindow, WM_USER_ACADDFILE, (WPARAM)(totalCount + 1), 0);
            // we won't search further
            break;
        }
        // keep total count for the listview index
        totalCount += 1 + item->GetCount();
    }
    // did an error occur and do we have to stop?
    return stop;
}

// window procedure for the listview with found archivers
LRESULT
CPackACListView::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CPackACListView::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_KEYDOWN:
    {
        // handle space bar to toggle the checkbox selection
        if (wParam == VK_SPACE)
        {
            // find the current item
            int index = ListView_GetNextItem(HWindow, -1, LVNI_FOCUSED);
            // if it is not a header, change the checkbox
            if (index > -1)
                InvertSelect(index);
        }
        break;
    }
    case WM_LBUTTONDOWN:
    {
        // handle checkbox interaction from the mouse
        LV_HITTESTINFO htInfo;
        htInfo.pt.x = LOWORD(lParam);
        htInfo.pt.y = HIWORD(lParam);
        ListView_HitTest(HWindow, &htInfo);
        // if it was clicked into the checkbox, change its state
        if (htInfo.flags & LVHT_ONITEMSTATEICON)
            InvertSelect(htInfo.iItem);
        break;
    }
    }
    // default processing
    return CWindow::WindowProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CPackACFound
//

// returns the text that belongs to the given column
const wchar_t* CPackACFound::GetText(int column)
{
    CALL_STACK_MESSAGE2("CPackACFound::GetText(%d)", column);
    static wchar_t text[100];
    static std::wstring numberText;
    switch (column)
    {
    // Name
    case 0:
        return FullName.c_str();
    // Size
    case 1:
    {
        numberText = NumberToStr(Size);
        return numberText.c_str();
    }
    // Date
    case 2:
    {
        SYSTEMTIME st;
        FILETIME ft;
        if (SalFileTimeToLocalFileTime(&LastWrite, &ft) &&
            SalFileTimeToSystemTime(&ft, &st))
        {
            if (SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &st, NULL, text, 100) == 0)
                swprintf(text, 100, L"%u.%u.%u", st.wDay, st.wMonth, st.wYear);
        }
        else
            wcscpy(text, LoadStrW(IDS_INVALID_DATEORTIME));
        return text;
    }
    // Time
    default:
    {
        SYSTEMTIME st;
        FILETIME ft;
        if (SalFileTimeToLocalFileTime(&LastWrite, &ft) &&
            SalFileTimeToSystemTime(&ft, &st))
        {
            if (SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &st, NULL, text, 100) == 0)
                swprintf(text, 100, L"%u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
        }
        else
            wcscpy(text, LoadStrW(IDS_INVALID_DATEORTIME));
        return text;
    }
    }
}

// set the item to the desired values
BOOL CPackACFound::Set(const wchar_t* fullName, const CQuadWord& size, FILETIME lastWrite)
{
    CALL_STACK_MESSAGE2("CPackACFound::Set(%ls, , )", fullName);
    FullName = fullName;
    Size = size;
    LastWrite = lastWrite;
    return TRUE;
}

//
// ****************************************************************************
// CPackACDrives
//

// dialog procedure for the disk selection dialog
INT_PTR
CPackACDrives::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CPackACDrives::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);

    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        EditLB = new CEditListBox(HWindow, IDC_ACDRVLIST);
        if (EditLB == NULL)
            TRACE_E(LOW_MEMORY);
        else
        {
            EditLB->MakeHeader(IDS_ACDRVHDR);
            EditLB->EnableDrag(HWindow);
        }
        break;
    }
    case WM_USER_EDIT:
    {
        SetFocus(GetDlgItem(HWindow, IDC_ACDRVLIST));
        EditLB->OnBeginEdit((int)wParam, (int)lParam);
        return 0;
    }
    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDC_ACDRVLIST:
        {
            if (HIWORD(wParam) == LBN_SELCHANGE)
                EditLB->OnSelChanged();
            break;
        }
        case IDCANCEL:
        {
            // free the memory copy of the drive list
            int i;
            for (i = 0; i < EditLB->GetCount(); i++)
            {
                INT_PTR itemID;
                EditLB->GetItemID(i, itemID);
                free((wchar_t*)itemID);
            }
            EditLB->DeleteAllItems();
            break;
        }
        }
        break;
    }
    case WM_NOTIFY:
    {
        NMHDR* nmhdr = (NMHDR*)lParam;
        switch (nmhdr->idFrom)
        {
        case IDC_ACDRVLIST:
        {
            EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
            switch (nmhdr->code)
            {
            case EDTLBN_GETDISPINFO:
            {
                if (dispInfo->ToDo == edtlbGetData)
                {
                    *dispInfo->Text = (wchar_t*)dispInfo->ItemID;
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);
                }
                else
                {
                    Dirty = TRUE;
                    const wchar_t* txt = dispInfo->Text->c_str();
                    // cut off leading spaces
                    while (*txt == L' ' || *txt == L'\t')
                        txt++;
                    // determine the length without trailing spaces
                    int len = (int)wcslen(txt) - 1; // if txt is an empty string, len == -1
                    while (len > 0 && (*(txt + len) == L' ' || *(txt + len) == L'\t'))
                        len--;
                    len++;
                    // 'len' counts wchar_t; malloc and memcpy take BYTES.
                    wchar_t* newPath = (wchar_t*)malloc((len + 1) * sizeof(wchar_t));
                    if (newPath == NULL)
                    {
                        TRACE_E(LOW_MEMORY);
                        SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                        return TRUE;
                    }
                    memcpy(newPath, txt, len * sizeof(wchar_t));
                    *(newPath + len) = L'\0';
                    if (dispInfo->ItemID == -1)
                        EditLB->SetItemData((INT_PTR)newPath);
                    else
                    {
                        free((wchar_t*)dispInfo->ItemID);
                        EditLB->SetItemID(dispInfo->Index, (INT_PTR)newPath);
                    }
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                }
                return TRUE;
            }
            /*
            case EDTLBN_MOVEITEM:
            {
              int srcItemID, dstItemID;
              EDTLB_DISPINFO *dispInfo = (EDTLB_DISPINFO *)lParam;
              int srcIndex = dispInfo->Index;
              int dstIndex = dispInfo->Index + (dispInfo->Up ? -1 : 1);
              EditLB->GetItemID(srcIndex, srcItemID);
              EditLB->GetItemID(dstIndex, dstItemID);
              EditLB->SetItemID(srcIndex, dstItemID);
              EditLB->SetItemID(dstIndex, srcItemID);
              SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);  // allow swapping
              return TRUE;
            }
            */
            case EDTLBN_MOVEITEM2:
            {
                Dirty = TRUE;
                EDTLB_DISPINFO* dispInfo2 = (EDTLB_DISPINFO*)lParam;
                int index;
                EditLB->GetCurSel(index);

                int srcIndex = index;
                int dstIndex = dispInfo2->NewIndex;

                INT_PTR tmpItemID, tmpItemID2;
                EditLB->GetItemID(srcIndex, tmpItemID);
                if (srcIndex < dstIndex)
                {
                    int i;
                    for (i = srcIndex; i < dstIndex; i++)
                    {
                        EditLB->GetItemID(i + 1, tmpItemID2);
                        EditLB->SetItemID(i, tmpItemID2);
                    }
                }
                else
                {
                    int i;
                    for (i = srcIndex; i > dstIndex; i--)
                    {
                        EditLB->GetItemID(i - 1, tmpItemID2);
                        EditLB->SetItemID(i, tmpItemID2);
                    }
                }
                EditLB->SetItemID(dstIndex, tmpItemID);
                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow the change
                return TRUE;
            }

            case EDTLBN_DELETEITEM:
            {
                Dirty = TRUE;
                free((wchar_t*)dispInfo->ItemID);
                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow deletion
                return TRUE;
            }
            }
            break;
        }
        }
        break;
    }
    case WM_DRAWITEM:
    {
        int idCtrl = (int)wParam;
        if (idCtrl == IDC_ACDRVLIST)
        {
            EditLB->OnDrawItem(lParam);
            return TRUE;
        }
        break;
    }
    }
    // default message processing
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

void CPackACDrives::Validate(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CPackACDrives::Validate()");
    if (Dirty)
    {
        int i;
        for (i = 0; i < EditLB->GetCount(); i++)
        {
            INT_PTR itemID;
            EditLB->GetItemID(i, itemID);
            DWORD attr = gFileSystem->GetFileAttributes((wchar_t*)itemID);
            if (attr == -1 || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                EditLB->SetCurSel(i);
                gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_ACBADDRIVE));
                ti.ErrorOn(IDC_ACDRVLIST);
                PostMessage(HWindow, WM_USER_EDIT, 0, wcslen((wchar_t*)itemID));
                return;
            }
        }
    }
}

void CPackACDrives::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CPackACDrives::Transfer()");
    if (ti.Type == ttDataToWindow)
    {
        Dirty = FALSE;
        // pour the list of drives into the control
        wchar_t* path = *DrivesList;
        while (*path != L'\0')
        {
            // 'len' is a wchar_t count: malloc scales, 'path += len' does not.
            unsigned int len = (unsigned int)wcslen(path) + 1;
            wchar_t* newPath = (wchar_t*)malloc(len * sizeof(wchar_t));
            if (newPath == NULL)
            {
                TRACE_E(LOW_MEMORY);
                return;
            }
            wcscpy(newPath, path);
            EditLB->AddItem((INT_PTR)newPath);
            path += len;
        }
        EditLB->SetCurSel(0);
    }
    else
    {
        if (Dirty)
        {
            int i;
            unsigned long len = 0;
            // determine the required size for the list of drives
            for (i = 0; i < EditLB->GetCount(); i++)
            {
                INT_PTR itemID;
                EditLB->GetItemID(i, itemID);
                unsigned long pathlen = (unsigned long)wcslen((wchar_t*)itemID);
                len += pathlen + 1;
                // if the path does not end with a backslash, we need to account for it
                if (*((wchar_t*)itemID + pathlen - 1) != L'\\')
                    len++;
            }
            free(*DrivesList);
            // 'len' accumulated wchar_t counts above; malloc takes BYTES.
            *DrivesList = (wchar_t*)malloc((len + 1) * sizeof(wchar_t));
            if (*DrivesList == NULL)
                TRACE_E(LOW_MEMORY);
            else
            {
                wchar_t* path = *DrivesList;
                // and extract the list
                for (i = 0; i < EditLB->GetCount(); i++)
                {
                    INT_PTR itemID;
                    EditLB->GetItemID(i, itemID);
                    unsigned long pathlen = (unsigned long)wcslen((wchar_t*)itemID);
                    memcpy(path, (wchar_t*)itemID, (pathlen + 1) * sizeof(wchar_t));
                    if (*(path + pathlen - 1) != L'\\')
                    {
                        *(path++ + pathlen) = L'\\';
                        *(path + pathlen) = L'\0';
                    }
                    path += pathlen + 1;
                    free((wchar_t*)itemID);
                }
                EditLB->DeleteAllItems();
                *path = L'\0';
            }
        }
    }
}

//
// ****************************************************************************
// Autoconfig
//

// start autoconfiguration
void PackAutoconfig(HWND parent)
{
    CALL_STACK_MESSAGE1("PackAutoconfig()");

    // stop refreshes in the main window
    BeginStopRefresh();
    // Fixed drives only, handed to the search dialog as a double-NUL-terminated list.
    std::vector<std::wstring> roots;
    const FileResult listed = gFileSystem->QueryLogicalDriveStrings(roots);
    if (!listed.success)
        TRACE_E("Unable to list the logical drives, error " << listed.errorCode);
    else
    {
        std::vector<std::wstring> fixedRoots;
        for (const std::wstring& root : roots)
        {
            // what kind is it? is it worth our time?
            if (gFileSystem->QueryDriveType(root.c_str()) == DRIVE_FIXED)
                fixedRoots.push_back(root);
            else
                TRACE_IW(L"Skipping drive " << root.c_str() << L", not fixed.");
        }
        size_t chars = 1; // final NUL
        for (const std::wstring& root : fixedRoots)
            chars += root.size() + 1;
        wchar_t* drives = (wchar_t*)malloc(chars * sizeof(wchar_t));
        if (drives == NULL)
            TRACE_E(LOW_MEMORY);
        else
        {
            wchar_t* dstDrive = drives;
            for (const std::wstring& root : fixedRoots)
            {
                memcpy(dstDrive, root.c_str(), (root.size() + 1) * sizeof(wchar_t));
                dstDrive += root.size() + 1;
            }
            *dstDrive = L'\0';
            // open the search dialog
            CPackACDialog(HLanguage, IDD_AUTOCONF, IDD_AUTOCONF, parent, &ArchiverConfig, &drives).Execute();
            free(drives);
        }
    }
    // dialog closed, the main window resumes refreshing
    EndStopRefresh();
}
