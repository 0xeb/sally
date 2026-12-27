// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "crash_issue.h"
#include "salmon_unicode.h"
#include "common/Win32TextCodec.h"
#include <filesystem>
#include <algorithm>

namespace diag = sally::diagnostics;
namespace {
std::wstring ReportWide(const std::string& text)
{
    std::wstring result;
    Win32DecodeText(CP_UTF8, text.data(), text.size(), result);
    return result;
}
class CPublicReportPreview : public CDialog
{
    std::wstring Text;
public:
    CPublicReportPreview(HWND owner, const std::string& text) : CDialog(HLanguage, IDD_SALMON_PREVIEW, owner, ooStatic), Text(ReportWide(text)) {}
    INT_PTR DialogProc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        if (message == WM_INITDIALOG) {
            SendDlgItemMessageW(HWindow, IDC_SALMON_PREVIEW_TEXT, EM_SETLIMITTEXT, 0x7ffffffe, 0);
            SetDlgItemTextW(HWindow, IDC_SALMON_PREVIEW_TEXT, Text.c_str());
        }
        return CDialog::DialogProc(message, wParam, lParam);
    }
};
}


//*****************************************************************************
//
// MultiMonCenterWindow
//

HWND GetTopVisibleParent(HWND hParent)
{
    // look for a parent that is no longer a child window (it is a POPUP/OVERLAPPED window)
    HWND hIterator = hParent;
    while ((GetWindowLongPtr(hIterator, GWL_STYLE) & WS_CHILD) &&
           (hIterator = ::GetParent(hIterator)) != NULL &&
           IsWindowVisible(hIterator))
        hParent = hIterator;
    return hParent;
}

void MultiMonGetClipRectByRect(const RECT* rect, RECT* workClipRect, RECT* monitorClipRect)
{
    HMONITOR hMonitor = MonitorFromRect(rect, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(hMonitor, &mi);
    *workClipRect = mi.rcWork;
    if (monitorClipRect != NULL)
        *monitorClipRect = mi.rcMonitor;
}

void MultiMonGetClipRectByWindow(HWND hByWnd, RECT* workClipRect, RECT* monitorClipRect)
{
    HMONITOR hMonitor; // we will place the window on this monitor
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);

    if (hByWnd != NULL && IsWindowVisible(hByWnd) && !IsIconic(hByWnd)) // note this condition is also in MultiMonCenterWindow
    {
        hMonitor = MonitorFromWindow(hByWnd, MONITOR_DEFAULTTONEAREST);
        // retrieve the desktop working area
        GetMonitorInfo(hMonitor, &mi);
    }
    else
    {
        // if we find a foreground window belonging to our application,
        // center the window on the same desktop
        HWND hForegroundWnd = GetForegroundWindow();
        DWORD processID;
        GetWindowThreadProcessId(hForegroundWnd, &processID);
        if (hForegroundWnd != NULL && processID == GetCurrentProcessId())
        {
            hMonitor = MonitorFromWindow(hForegroundWnd, MONITOR_DEFAULTTONEAREST);
        }
        else
        {
            // otherwise center the window on the primary desktop
            POINT pt;
            pt.x = 0; // primary monitor
            pt.y = 0;
            hMonitor = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
        }

        // retrieve the desktop working area
        GetMonitorInfo(hMonitor, &mi);
    }
    *workClipRect = mi.rcWork;
    if (monitorClipRect != NULL)
        *monitorClipRect = mi.rcMonitor;
}

void MultiMonCenterWindowByRect(HWND hWindow, const RECT& clipR, const RECT& byR)
{
    if (hWindow == NULL)
    {
        // working with a NULL hwnd causes unwanted window flicker
        TRACE_E("MultiMonCenterWindowByRect: hWindow == NULL");
        return;
    }

    if (IsZoomed(hWindow))
    {
        // do not move a maximized window
        return;
    }

    RECT wndRect;
    GetWindowRect(hWindow, &wndRect);
    int wndWidth = wndRect.right - wndRect.left;
    int wndHeight = wndRect.bottom - wndRect.top;

    // center it
    wndRect.left = byR.left + (byR.right - byR.left - wndWidth) / 2;
    wndRect.top = byR.top + (byR.bottom - byR.top - wndHeight) / 2;
    wndRect.right = wndRect.left + wndWidth;
    wndRect.bottom = wndRect.top + wndHeight;

    // keep the window within the clipping bounds
    if (wndRect.left < clipR.left) // when the window is wider than clipR, leave its left edge visible
    {
        wndRect.left = clipR.left;
        wndRect.right = wndRect.left + wndWidth;
    }

    if (wndRect.top < clipR.top) // when the window is taller than clipR, leave its top edge visible
    {
        wndRect.top = clipR.top;
        wndRect.bottom = wndRect.top + wndHeight;
    }

    if (wndWidth <= clipR.right - clipR.left)
    {
        // when the window fits inside clipR, prevent it from spilling past the right edge
        if (wndRect.right >= clipR.right)
        {
            wndRect.left = clipR.right - wndWidth;
            wndRect.right = wndRect.left + wndWidth;
        }
    }
    else
    {
        // otherwise anchor the window to the left edge so the visible area is maximized
        if (wndRect.left > clipR.left)
            wndRect.left = clipR.left; // make maximum use of the space
    }

    if (wndHeight <= clipR.bottom - clipR.top)
    {
        // when the window fits inside clipR, keep it from extending past the bottom edge
        if (wndRect.bottom >= clipR.bottom)
        {
            wndRect.top = clipR.bottom - wndHeight;
            wndRect.bottom = wndRect.top + wndHeight;
        }
    }
    else
    {
        // otherwise anchor the window to the top edge so the visible area is maximized
        if (wndRect.top > clipR.top)
            wndRect.top = clipR.top; // make maximum use of the space
    }

    SetWindowPos(hWindow, NULL, wndRect.left, wndRect.top, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void MultiMonCenterWindow(HWND hWindow, HWND hByWnd, BOOL findTopWindow)
{
    if (hWindow == NULL)
    {
        // working with a NULL hwnd causes unwanted window flicker
        TRACE_E("MultiMonCenterWindow: hWindow == NULL");
        return;
    }

    if (IsZoomed(hWindow))
    {
        // do not move a maximized window
        return;
    }

    // we need to find the top-level window
    if (findTopWindow)
    {
        if (hByWnd != NULL)
            hByWnd = GetTopVisibleParent(hByWnd);
        else
            TRACE_E("MultiMonCenterWindow: hByWnd == NULL and findTopWindow is TRUE");
    }

    RECT clipR;
    MultiMonGetClipRectByWindow(hByWnd, &clipR, NULL);
    RECT byR;
    if (hByWnd != NULL && IsWindowVisible(hByWnd) && !IsIconic(hByWnd)) // note this condition is also in MultiMonGetClipRectByWindow
        GetWindowRect(hByWnd, &byR);
    else
        byR = clipR;

    MultiMonCenterWindowByRect(hWindow, clipR, byR);
}

//*****************************************************************************
//
// CMainDialog
//

CMainDialog::CMainDialog(HINSTANCE hInstance, int resID, BOOL minidumpOnOpen)
    : CDialog(hInstance, resID, NULL, ooAllocated)
{
    HBoldFont = NULL;
    Compressing = FALSE;
    MinidumpPending = FALSE;
    MinidumpOnOpen = minidumpOnOpen;
}

CMainDialog::~CMainDialog()
{
    if (HBoldFont != NULL)
    {
        DeleteObject(HBoldFont);
        HBoldFont = NULL;
    }
}

void CMainDialog::ShowMinidumpProblem(const std::wstring& message)
{
    MessageBoxW(HWindow, message.c_str(), LoadStrW(IDS_SALMON_TITLE, HLanguage).c_str(), MB_OK | MB_ICONEXCLAMATION | MB_SETFOREGROUND);
}

void CMainDialog::ShowChilds(CDialogTaskEnum task, BOOL show)
{
    int ids[] = {IDD_SALMON_MAIN,
                 IDC_SALMON_INTRO,
                 IDC_SALMON_PRIVACY,
                 IDC_SALMON_VIEW,
                 IDC_SALMON_DESCRIPTION,
                 IDC_SALMON_ACTION_LABEL,
                 IDC_SALMON_ACTION,
                 IDC_SALMON_RESTART,
                 IDC_SALMON_UNKNOWN, IDC_SALMON_REPEAT, IDC_SALMON_REPEAT_LABEL,
                 IDC_SALMON_COPY, IDC_SALMON_SUBMITTED, IDC_SALMON_DISCARD,
                 IDC_SALMON_SELECT, IDC_SALMON_SELECT_LABEL,
                 IDOK,
                 IDC_SALMON_FOLDER,
                 IDCANCEL,
                 -1};
    for (int i = 0; ids[i] != -1; i++)
        ShowWindow(GetDlgItem(HWindow, ids[i]), show ? SW_SHOW : SW_HIDE);
    if (!show)
    {
        // set the size of the child window according to the content
        HWND hChild = GetDlgItem(HWindow, IDC_SALMON_PROGRESS);
        std::wstring text;
        int resID = 0;
        switch (task)
        {
        case dteCompress:
            resID = IDS_SALMON_COMPRESSING;
            break;
        case dteMinidump:
            resID = IDS_SALMON_MINIDUMP;
            break;
        }
        if (resID != 0)
        {
            text = LoadStr(resID, HLanguage);
            CurrentProgressText = text;
            SetWindowTextW(hChild, text.c_str());
        }
        HFONT hFont = (HFONT)SendMessage(hChild, WM_GETFONT, 0, 0);
        HDC hDC = HANDLES(GetDC(HWindow));
        HFONT hOldFont = (HFONT)SelectObject(hDC, hFont);
        RECT tR;
        tR.left = 0;
        tR.top = 0;
        tR.right = 1;
        tR.bottom = 1;
        DrawTextW(hDC, text.c_str(), -1, &tR, DT_CALCRECT | DT_CENTER | DT_NOPREFIX);
        SelectObject(hDC, hOldFont);
        HANDLES(ReleaseDC(HWindow, hDC));
        SIZE sz = {tR.right - tR.left, tR.bottom - tR.top};
        sz.cx += 3; // just to be sure
        sz.cy += 1;
        SetWindowPos(hChild, NULL, 0, 0, sz.cx, sz.cy, SWP_NOZORDER | SWP_NOMOVE);
        CenterControl(IDC_SALMON_PROGRESS);
    }
    ShowWindow(GetDlgItem(HWindow, IDC_SALMON_PROGRESS), show ? SW_HIDE : SW_SHOW);
}

void CMainDialog::CenterControl(int resID)
{
    RECT wR;
    GetClientRect(HWindow, &wR);
    RECT cR;
    GetClientRect(GetDlgItem(HWindow, resID), &cR);
    SetWindowPos(GetDlgItem(HWindow, resID), NULL, (wR.right - cR.right) / 2, (wR.bottom - cR.bottom) / 2, 0, 0, SWP_NOZORDER | SWP_NOSIZE);
}

void CMainDialog::Transfer(CTransferInfo& ti)
{
    ti.EditLineW(IDC_SALMON_ACTION, Config.Description);
}

void CMainDialog::RefreshReportSelection()
{
    SendDlgItemMessageW(HWindow, IDC_SALMON_SELECT, CB_RESETCONTENT, 0, 0);
    for (const auto& item : BugReports)
        SendDlgItemMessageW(HWindow, IDC_SALMON_SELECT, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.Name.c_str()));
    SelectedReport = BugReports.empty() ? -1 : (std::min)((std::max)(SelectedReport, 0), static_cast<int>(BugReports.size()) - 1);
    SendDlgItemMessageW(HWindow, IDC_SALMON_SELECT, CB_SETCURSEL, SelectedReport, 0);
    if (SelectedReport >= 0) LoadSelectedReport();
}

void CMainDialog::LoadSelectedReport()
{
    if (SelectedReport < 0 || SelectedReport >= static_cast<int>(BugReports.size())) return;
    ReportBase = std::filesystem::path(BugReportPath) / BugReports[SelectedReport].Name;
    ReportReadable = false;
    CurrentContext = diag::ReadContext(ReportBase);
    if (!diag::ReadReport(ReportBase, CurrentReport, &CurrentContext))
    {
        std::error_code ec;
        if (std::filesystem::exists(diag::WithSuffix(ReportBase,".PUBLIC.json"),ec))
        {
            ShowMinidumpProblem(LoadStrW(IDS_REPORT_UNREADABLE,HLanguage));
            return;
        }
        std::string raw;
        ReadBugReportText(BugReports[SelectedReport], raw);
        CurrentReport = sally::salmon::LegacyDiagnosticReport(raw);
        CurrentContext = diag::ReadContext(ReportBase);
        std::string error;
        if (!diag::SaveReport(ReportBase, CurrentReport, CurrentContext, &error))
            ShowMinidumpProblem(ReportWide(error));
    }
    ReportReadable = true;
    Config.Description = ReportWide(CurrentContext.description);
    SetDlgItemTextW(HWindow, IDC_SALMON_ACTION, Config.Description.c_str());
    CheckDlgButton(HWindow, IDC_SALMON_UNKNOWN, CurrentContext.unknownAction ? BST_CHECKED : BST_UNCHECKED);
    SendDlgItemMessageW(HWindow, IDC_SALMON_REPEAT, CB_SETCURSEL, static_cast<int>(CurrentContext.repeatability), 0);
}

bool CMainDialog::SaveReportContext(bool requireComplete)
{
    if (!ReportReadable || ReportBase.empty() || !TransferData(ttDataFromWindow)) return false;
    std::string description;
    if (!sally::salmon::EncodeUtf8(Config.Description, description)) return false;
    if (description!=CurrentContext.description) CurrentContext.disposition=diag::Disposition::Pending;
    CurrentContext.description=std::move(description);
    CurrentContext.unknownAction = IsDlgButtonChecked(HWindow, IDC_SALMON_UNKNOWN) == BST_CHECKED;
    const auto answer = SendDlgItemMessageW(HWindow, IDC_SALMON_REPEAT, CB_GETCURSEL, 0, 0);
    CurrentContext.repeatability = answer >= 0 && answer <= 3 ? static_cast<diag::Repeatability>(answer) : diag::Repeatability::Unanswered;
    if (requireComplete && !diag::ContextComplete(CurrentContext))
    {
        MessageBoxW(HWindow, LoadStrW(IDS_REPORT_REQUIRED, HLanguage).c_str(), LoadStrW(IDS_SALMON_TITLE, HLanguage).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return false;
    }
    if (requireComplete) CurrentContext.disposition = diag::Disposition::Prepared;
    std::string error;
    if (!diag::SaveReport(ReportBase, CurrentReport, CurrentContext, &error))
    {
        ShowMinidumpProblem(ReportWide(error));
        return false;
    }
    return true;
}

bool CMainDialog::CopyCompleteReport()
{
    if (!SaveReportContext(true)) return false;
    const auto text = ReportWide(diag::PublicText(CurrentReport, CurrentContext));
    const auto bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) { ShowMinidumpProblem(LoadStrW(IDS_REPORT_ERROR, HLanguage)); return false; }
    void* target = GlobalLock(memory);
    if (!target) { GlobalFree(memory); ShowMinidumpProblem(LoadStrW(IDS_REPORT_ERROR, HLanguage)); return false; }
    memcpy(target, text.c_str(), bytes); GlobalUnlock(memory);
    if (!OpenClipboard(HWindow)) { GlobalFree(memory); ShowMinidumpProblem(LoadStrW(IDS_REPORT_ERROR, HLanguage)); return false; }
    bool copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
    CloseClipboard();
    if (!copied) { GlobalFree(memory); ShowMinidumpProblem(LoadStrW(IDS_REPORT_ERROR, HLanguage)); }
    return copied;
}

void CMainDialog::FinishReport(BOOL packed)
{
    ShowChilds(dteDialog, TRUE);
    if (!packed)
    {
        const auto message = FormatText(LoadStrW(IDS_SALMON_COMPRESSFAILED, HLanguage).c_str(), CompressParams.ErrorMessage.c_str());
        ShowMinidumpProblem(message);
        return; // Original files and the complete public draft remain available.
    }
    if (!CopyCompleteReport()) return;
    if (!OpenBrowserAfterPacking)
    {
        MessageBoxW(HWindow, LoadStrW(IDS_REPORT_COPIED, HLanguage).c_str(), LoadStrW(IDS_SALMON_TITLE, HLanguage).c_str(), MB_OK);
        return;
    }
    const auto address = diag::GitHubAddress(CurrentReport);
    IssueAddress.assign(address.begin(), address.end());
    const BOOL opened = OpenWithShell(HWindow, IssueAddress.c_str());
    if (opened)
    {
        CurrentContext.disposition = diag::Disposition::BrowserOpened;
        std::string error;
        if (!diag::SaveContext(ReportBase, CurrentContext, &error)) ShowMinidumpProblem(ReportWide(error));
    }
    const auto message = FormatText(LoadStrW(opened ? IDS_SALMON_GITHUB_OPENED : IDS_SALMON_GITHUB_FAILED, HLanguage).c_str(), BugReportPath.c_str());
    MessageBoxW(HWindow, message.c_str(), LoadStrW(IDS_SALMON_TITLE, HLanguage).c_str(), MB_OK | (opened ? MB_ICONINFORMATION : MB_ICONEXCLAMATION));
    // Opening a browser does not submit an issue, close this window, delete files or restart Sally.
}

INT_PTR
CMainDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // the monitored process grants us permission to call SetForegroundWindow.
        // The crucial detail is to invoke it only once our message loop is already running;
        // otherwise Windows behaves poorly (until we call SetForegroundWindow from OpenMainDialog).
        // When the monitored application was launched from the Start Menu and crashed, we stayed in the background,
        // the ProtMon window remained inactive, and it did not receive focus until the monitored application
        // closed its window.
        SetForegroundWindow(HWindow);

        MultiMonCenterWindow(HWindow, NULL, FALSE);

        ShowChilds(dteDialog, TRUE);
        CenterControl(IDC_SALMON_PROGRESS);

        LOGFONT lf;
        HFONT hFont = (HFONT)SendMessage(GetDlgItem(HWindow, IDC_SALMON_DESCRIPTION), WM_GETFONT, 0, 0);
        GetObject(hFont, sizeof(lf), &lf);
        lf.lfWeight = FW_BOLD;
        HBoldFont = CreateFontIndirect(&lf);

        SendMessage(GetDlgItem(HWindow, IDC_SALMON_DESCRIPTION), WM_SETFONT, (WPARAM)HBoldFont, TRUE);

        EnableWindow(GetDlgItem(HWindow, IDC_SALMON_RESTART), MinidumpOnOpen);
        if (MinidumpOnOpen)
            CheckDlgButton(HWindow, IDC_SALMON_RESTART, BST_CHECKED);

        for (const auto id : {IDS_REPORT_REPEAT_PROMPT, IDS_REPORT_REPEAT_YES, IDS_REPORT_REPEAT_NO, IDS_REPORT_REPEAT_UNKNOWN})
        {
            const auto text = LoadStrW(id, HLanguage);
            SendDlgItemMessageW(HWindow, IDC_SALMON_REPEAT, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
        }
        SendDlgItemMessageW(HWindow, IDC_SALMON_ACTION, EM_SETLIMITTEXT, 1024 * 1024, 0);
        SetTimer(HWindow, 666, 250, NULL);
        if (!MinidumpOnOpen) RefreshReportSelection();

        if (MinidumpOnOpen)
        {
            MinidumpParams = {};
            StartMinidumpThread(&MinidumpParams);
            // The timer consumes either a completed dump or a startup failure.
            MinidumpPending = TRUE;
            ShowChilds(dteMinidump, FALSE);
        }

        // focus the field with the crash description
        SetFocus(GetDlgItem(HWindow, IDC_SALMON_ACTION));
        SendMessage(HWindow, DM_SETDEFID, IDC_SALMON_ACTION, 0);

        CDialog::DialogProc(uMsg, wParam, lParam);
        return FALSE;
    }

    case WM_DESTROY:
    {
        KillTimer(HWindow, 666);
        break;
    }

    case WM_CLOSE:
    {
        SendMessageW(HWindow, WM_COMMAND, IDCANCEL, 0);
        return 0;
    }

    case WM_TIMER:
    {
        if (!AppIsBusy && wParam == 666) // skip updates while a message box is up; we do not want another one
        {
            if (Compressing || MinidumpPending)
            {
                static DWORD counter = 0;
                counter++;
                std::wstring text = CurrentProgressText;
                if (text.size() > 3 && text.compare(text.size() - 3, 3, L"...") == 0)
                    text.resize(text.size() - 3 + (counter % 4));
                HWND hChild = GetDlgItem(HWindow, IDC_SALMON_PROGRESS);
                SetWindowTextW(hChild, text.c_str());
            }

            if (MinidumpPending && !IsMinidumpThreadRunning())
            {
                MinidumpPending = FALSE;

                // if minidump generation failed, just report the error but continue (some data may have been saved)
                if (!MinidumpParams.Result || !MinidumpParams.ErrorMessage.empty())
                {
                    const std::wstring msg = FormatText(LoadStrW(IDS_SALMON_BUGREPORT_PROBLEM, HLanguage).c_str(), MinidumpParams.ErrorMessage.c_str());
                    ShowMinidumpProblem(msg);
                }

                GetBugReportNames();
                RefreshReportSelection();
                ShowChilds(dteDialog, TRUE);
            }

            if (Compressing && !IsCompressThreadRunning())
            {
                Compressing = FALSE;
                FinishReport(CompressParams.Result);
            }
        }
        return 0;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDC_SALMON_SELECT:
            if (HIWORD(wParam) == CBN_SELCHANGE)
            {
                const auto next=static_cast<int>(SendDlgItemMessageW(HWindow, IDC_SALMON_SELECT, CB_GETCURSEL, 0, 0));
                if (ReportReadable && !SaveReportContext(false)) {
                    SendDlgItemMessageW(HWindow, IDC_SALMON_SELECT, CB_SETCURSEL, SelectedReport, 0); return 0;
                }
                SelectedReport = next;
                LoadSelectedReport();
            }
            return 0;
        case IDOK:
        case IDC_SALMON_COPY:
        {
            if (Compressing || MinidumpPending || !SaveReportContext(true)) return TRUE;
            OpenBrowserAfterPacking = LOWORD(wParam) == IDOK;
            CompressParams = {};
            CompressParams.ReportName = BugReports[SelectedReport].Name;
            Compressing = StartCompressThread(&CompressParams);
            if (Compressing) ShowChilds(dteCompress, FALSE);
            else FinishReport(FALSE);
            return 0;
        }
        case IDC_SALMON_SUBMITTED:
        {
            if (Compressing || MinidumpPending || !SaveReportContext(true)) return TRUE;
            CurrentContext.disposition = diag::Disposition::Submitted;
            std::string error;
            if (!diag::SaveReport(ReportBase, CurrentReport, CurrentContext, &error)) { ShowMinidumpProblem(ReportWide(error)); return 0; }
            BugReports.erase(BugReports.begin() + SelectedReport);
            if (BugReports.empty()) { if (IsDlgButtonChecked(HWindow, IDC_SALMON_RESTART) == BST_CHECKED) RestartSalamander(HWindow); PostQuitMessage(0); }
            else RefreshReportSelection();
            return 0;
        }
        case IDC_SALMON_DISCARD:
        {
            if (Compressing || MinidumpPending) return TRUE;
            if (MessageBoxW(HWindow, LoadStrW(IDS_REPORT_DISCARD_CONFIRM, HLanguage).c_str(), LoadStrW(IDS_SALMON_TITLE, HLanguage).c_str(), MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return 0;
            std::string error;
            if (!diag::DiscardReport(ReportBase, &error)) { ShowMinidumpProblem(ReportWide(error)); return 0; }
            BugReports.erase(BugReports.begin() + SelectedReport);
            if (BugReports.empty()) { if (IsDlgButtonChecked(HWindow, IDC_SALMON_RESTART) == BST_CHECKED) RestartSalamander(HWindow); PostQuitMessage(0); }
            else RefreshReportSelection();
            return 0;
        }
        case IDCANCEL:
        {
            if (Compressing || MinidumpPending) { ShowMinidumpProblem(LoadStrW(IDS_SALMON_WAIT, HLanguage)); return 0; }
            if (!ReportBase.empty() && ReportReadable)
            {
                if (!SaveReportContext(false)) return 0;
                CurrentContext.deferred = true;
                std::string error;
                if (!diag::SaveContext(ReportBase, CurrentContext, &error)) { ShowMinidumpProblem(ReportWide(error)); return 0; }
            }
            if (IsDlgButtonChecked(HWindow, IDC_SALMON_RESTART) == BST_CHECKED) RestartSalamander(HWindow);
            PostQuitMessage(0);
            return 0;
        }
        case IDC_SALMON_VIEW:
        {
            if (SaveReportContext(false)) CPublicReportPreview(HWindow, diag::PublicText(CurrentReport, CurrentContext)).Execute();
            return 0;
        }

        case IDC_SALMON_FOLDER:
        {
            OpenFolder(HWindow, BugReportPath.c_str());
            break;
        }
        }
    }
    }
    return CDialog::DialogProc(uMsg, wParam, lParam);
}
