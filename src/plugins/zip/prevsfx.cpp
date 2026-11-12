// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include <vector>
#include <crtdbg.h>
#include <ostream>
#include <commctrl.h>
//#include <stdio.h>

#include "spl_com.h"
#include "spl_base.h"
#include "spl_gen.h"
#include "spl_arc.h"
#include "spl_menu.h"
#include "dbg.h"

#include "array2.h"

#include "selfextr\\comdefs.h"
#include "selfextr\\resource.h"
#include "config.h"
#include "typecons.h"
#include "chicon.h"
#include "common.h"
#include "prevsfx.h"



#define PGC_FONT RGB(0, 0, 192)

LRESULT CALLBACK LinkControlProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR subclass, DWORD_PTR reference)
try
{
    CALL_STACK_MESSAGE4("LinkControlProc(, 0x%X, 0x%IX, 0x%IX)", uMsg, wParam,
                        lParam);
    const auto data = reinterpret_cast<CPreviewInitData*>(reference);

    switch (uMsg)
    {
    case WM_PAINT:
    {
        RECT r;
        PAINTSTRUCT ps;
        std::vector<wchar_t> txt(4096);
        DWORD c;
        UINT format = DT_SINGLELINE | DT_BOTTOM | DT_NOPREFIX;

        GetClientRect(hWnd, &r);
        BeginPaint(hWnd, &ps);
        HBRUSH DialogBrush = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
        if (DialogBrush)
        {
            FillRect(ps.hdc, &r, DialogBrush);
            DeleteObject(DialogBrush);
        }
        HFONT hFont = (HFONT)SendMessage(hWnd, WM_GETFONT, 0, 0);
        LOGFONT lf;
        GetObject(hFont, sizeof(lf), &lf);
        lf.lfUnderline = TRUE;
        hFont = CreateFontIndirect(&lf);
        c = PGC_FONT;
        format |= DT_RIGHT;

        HFONT hOldFont = (HFONT)SelectObject(ps.hdc, hFont);
        SetTextColor(ps.hdc, c);
        int prevBkMode = SetBkMode(ps.hdc, TRANSPARENT);
        int len = GetWindowTextW(hWnd, txt.data(), (int)txt.size());
        DrawTextW(ps.hdc, txt.data(), len, &r, format);
        SetBkMode(ps.hdc, prevBkMode);
        SelectObject(ps.hdc, hOldFont);
        DeleteObject(hFont);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_SETCURSOR:
        SetCursor(data->Hand);
        return TRUE;

    case WM_LBUTTONDOWN:
    {
        SendMessageW(GetParent(hWnd), WM_COMMAND, MAKEWPARAM(IDC_WEBLINK, STN_CLICKED), reinterpret_cast<LPARAM>(hWnd));
        return 0;
    }
    }
    if (uMsg == WM_NCDESTROY) RemoveWindowSubclass(hWnd, LinkControlProc, subclass);
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}
catch (...)
{
    return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

INT_PTR WINAPI SfxPreviewDlgProc(HWND dlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
try
{
    CALL_STACK_MESSAGE4("SfxPreviewDlgProc(, 0x%X, 0x%IX, 0x%IX)", uMsg, wParam,
                        lParam);
    auto data = reinterpret_cast<CPreviewInitData*>(GetWindowLongPtrW(dlg, GWLP_USERDATA));
    if (uMsg != WM_INITDIALOG && !data) return FALSE;
    if (data && data->Actions.Message(uMsg, wParam, lParam)) return TRUE;
    if (data && uMsg == WM_COMMAND && data->Actions.Route(LOWORD(wParam))) return TRUE;

    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        SalamanderGUI->ArrangeHorizontalLines(dlg);
        data = reinterpret_cast<CPreviewInitData*>(lParam);
        if (!data || !data->Admission) return FALSE;
        SetWindowLongPtrW(dlg, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(data));
        data->Hand = LoadCursor(data->SfxHInstance, MAKEINTRESOURCE(IDCURSOR_HAND));
        SetWindowSubclass(GetDlgItem(dlg, IDC_WEBLINK), LinkControlProc, 1, reinterpret_cast<DWORD_PTR>(data));
        if (data->SmallIcon)
            SendMessage(dlg, WM_SETICON, ICON_BIG, (LPARAM)data->SmallIcon);
        if (data->LargeIcon)
            SendMessage(GetDlgItem(dlg, IDC_ANIMATION), STM_SETICON, (WPARAM)data->LargeIcon, 0);
        SetWindowTextW(dlg, ZipTextToWide(data->Settings->Title).c_str());
        DWORD needed = GetCurrentDirectoryW(0, NULL);
        std::vector<wchar_t> path(needed ? (size_t)needed : 1);
        if (needed)
            GetCurrentDirectoryW(needed, path.data());
        SetDlgItemTextW(dlg, IDC_PATH, path.data());
        SetDlgItemTextW(dlg, IDOK, ZipTextToWide(data->Settings->ExtractBtnText).c_str());
        SetDlgItemTextW(dlg, IDC_ABOUT, data->AboutButton1);
        SetDlgItemTextW(dlg, IDC_VENDOR, ZipTextToWide(data->Settings->Vendor).c_str());
        SetDlgItemTextW(dlg, IDC_WEBLINK, ZipTextToWide(data->Settings->WWW).c_str());
        ShowWindow(GetDlgItem(dlg, IDC_FILE), SW_HIDE);
        ShowWindow(GetDlgItem(dlg, IDC_PROGRESS), SW_HIDE);
        ShowWindow(GetDlgItem(dlg, IDC_FILENAME), SW_HIDE);
        SetDlgItemTextW(dlg, IDC_TEXT, ZipTextToWide(data->Settings->Text).c_str());
        LONG style = GetWindowLong(GetDlgItem(dlg, IDC_WEBLINK), GWL_STYLE);
        if (style)
        {
            style = style | SS_NOTIFY;
            SetWindowLong(GetDlgItem(dlg, IDC_WEBLINK), GWL_STYLE, style);
        }
        SetDlgItemTextW(dlg, IDC_ABOUTTEXT, ZipTextToWide(data->About).c_str());
        SalamanderGeneral->MultiMonCenterWindow(dlg, NULL, FALSE); // center it relative to the desktop
        SetFocus(GetDlgItem(dlg, IDOK));

        RECT r;
        GetWindowRect(dlg, &r);
        data->Width = r.right - r.left;
        data->AboutHeight = r.bottom - r.top;
        RECT r2;
        GetWindowRect(GetDlgItem(dlg, IDC_SEPARATOR), &r2);
        // an application built with a newer platform toolset handles dialog sizes differently; see
        // https://social.msdn.microsoft.com/Forums/vstudio/en-US/7ca548b5-8931-41dc-ac1d-ed9aed223d7a/different-dialog-box-position-and-size-with-visual-c-2012
        // https://connect.microsoft.com/VisualStudio/feedback/details/768135/different-dialog-box-size-and-position-when-compiled-in-visual-c-2012-vs-2010-2008
        // therefore the original logic no longer works (in VC2012+ the window is shorter than in VC2010-): data->Height = r2.top - r.top + 1;
        // fix: data->Height = full window height minus the difference between the client area height and the separator position
        //         within the dialog's client area
        POINT p;
        p.x = r2.left;
        p.y = r2.top;
        ScreenToClient(dlg, &p);
        GetClientRect(dlg, &r2);
        data->Height = data->AboutHeight - (r2.bottom - p.y) - 2; // subtract 2 to match the original VC2010- height

        SetWindowPos(dlg, 0, 0, 0, data->Width, data->Height, SWP_NOMOVE | SWP_NOZORDER);
        if (!data->Actions.Initialize(dlg, L"preview", [dlg, data](unsigned command) -> INT_PTR {
                if (command == IDC_WEBLINK)
                {
                    const auto length = GetWindowTextLengthW(GetDlgItem(dlg, IDC_WEBLINK));
                    std::wstring link(static_cast<std::size_t>(length) + 1, L'\0');
                    link.resize(GetDlgItemTextW(dlg, IDC_WEBLINK, link.data(), static_cast<int>(link.size())));
                    if (data->Actions.Continuation()) ShellExecuteW(dlg, L"open", link.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return TRUE;
                }
                // Invoke the native consumer directly, bypassing the submission transport.
                if (command == IDC_ABOUT)
                {
                    data->AboutShown = !data->AboutShown;
                    SetWindowPos(dlg, nullptr, 0, 0, data->Width, data->AboutShown ? data->AboutHeight : data->Height, SWP_NOMOVE | SWP_NOZORDER);
                    SetDlgItemTextW(dlg, IDC_ABOUT, data->AboutShown ? data->AboutButton2 : data->AboutButton1);
                    return TRUE;
                }
                return FALSE;
            }, [dlg](unsigned command) {
                const auto control = GetDlgItem(dlg, command);
                return control && IsWindowEnabled(control) && IsWindowVisible(control);
            }, [data] { return sally::plugin_actions::ActionState::Fields{{70000, data->AboutShown ? 1ull : 0ull, {}}}; }))
            PostMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
        return TRUE;
    }

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDCANCEL:
            EndDialog(dlg, IDCANCEL);
            return FALSE;

        case IDC_WEBLINK:
        {
            const auto link = ZipTextToWide(data->Settings->WWW);
            ShellExecuteW(dlg, L"open", link.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return TRUE;
        }
        case IDC_ABOUT:
            if (!data->Processing)
            {
                data->Processing = true;
                if (data->AboutShown)
                {
                    SetWindowPos(dlg, 0, 0, 0, data->Width, data->Height, SWP_NOMOVE | SWP_NOZORDER);
                    SetDlgItemTextW(dlg, IDC_ABOUT, data->AboutButton1);
                    data->AboutShown = false;
                }
                else
                {
                    SetWindowPos(dlg, 0, 0, 0, data->Width, data->AboutHeight, SWP_NOMOVE | SWP_NOZORDER);
                    SetDlgItemTextW(dlg, IDC_ABOUT, data->AboutButton2);
                    data->AboutShown = true;
                }
                data->Processing = false;
            }
            return TRUE;
        }
        break;

    case WM_NCDESTROY:
        SetWindowLongPtrW(dlg, GWLP_USERDATA, 0);
        return FALSE;
    case WM_DESTROY:
        RemoveWindowSubclass(GetDlgItem(dlg, IDC_WEBLINK), LinkControlProc, 1);
        return TRUE;
    }
    return FALSE;
}

catch (...)
{
    if (uMsg == WM_NCDESTROY) SetWindowLongPtrW(dlg, GWLP_USERDATA, 0);
    else PostMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
    return FALSE;
}
