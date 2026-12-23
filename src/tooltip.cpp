// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "tooltip.h"
#include "common/ui/ToolTipSpec.h"
#include "mainwnd.h"
#include "darkmode.h"

BOOL HasActiveParent(HWND hWindow); // below

// wchar_t-generic - registered/created through CWindow::RegisterUniversalClass/
// CreateEx's own LPCWSTR parameters, which resolve wide under _UNICODE.
#define WC_TOOLTIP L"SalamanderToolTip"

static void FillRectWithColor(HDC hDC, const RECT* rect, COLORREF color)
{
    HBRUSH hBrush = CreateSolidBrush(color);
    if (hBrush != NULL)
    {
        FillRect(hDC, rect, hBrush);
        DeleteObject(hBrush);
    }
}

//*****************************************************************************
//
// CToolTip
//

// replaced by GetTime() method
//#define TOOLTIP_SHOWDELAY 1000  // [ms] delay before opening tooltip when cursor is over an ID from one window
//#define TOOLTIP_HIDEDELAY   80  // [ms] (times 100) delay before hiding tooltip if nothing else removes it
#define TOOLTIP_KILLDELAY 300 // [ms] how long we wait before transitioning to Killed mode (for passing over separators)

CToolTip* ToolTip = NULL;

CToolTip::CToolTip(CObjectOrigin origin)
    : CWindow(origin)
{
    CALL_STACK_MESSAGE_NONE
    HNotifyWindow = NULL;
    LastID = 0xFFFFFFFF;
    Text[0] = 0;
    TextLen = 0;
    IsModal = FALSE;
    ExitASAP = FALSE;
    TimerID = 0;

    // the shared model's host: the cursor, the windows, the timers, this window
    ToolTipModel::Host host;
    host.cursor = [](int& x, int& y) {
        POINT p;
        GetCursorPos(&p);
        x = p.x;
        y = p.y;
    };
    host.ownerUnderCursor = [](std::uintptr_t owner) {
        POINT p;
        GetCursorPos(&p);
        return WindowFromPoint(p) == (HWND)owner;
    };
    host.ownerActive = [](std::uintptr_t owner) { return HasActiveParent((HWND)owner) != FALSE; };
    host.show = [this](std::uintptr_t owner, unsigned id, int x, int y, int& textLength) {
        HNotifyWindow = (HWND)owner;
        LastID = id;
        if (!Show(x, y, TRUE, FALSE, HNotifyWindow))
            return false;
        textLength = TextLen;
        return true;
    };
    host.hide = [this]() { Hide(); };
    host.shown = [this]() { return HWindow != NULL; };
    host.setTimer = [this](int ms) { MySetTimer((DWORD)ms); };
    host.killTimer = [this]() { MyKillTimer(); };
    host.doubleClickTime = []() { return (int)GetDoubleClickTime(); };
    Model = std::make_unique<ToolTipModel>(std::move(host));

    if (ToolTip != NULL)
        TRACE_E("ToolTip already exists!");
    else
        ToolTip = this;
}

CToolTip::~CToolTip()
{
    CALL_STACK_MESSAGE_NONE
    if (HWindow != NULL)
    {
        // cross thread boundary and hide tooltip in the thread where it was opened
        SendMessage(HWindow, WM_USER_HIDETOOLTIP, 0, 0);
    }
}

void CToolTip::SuppressToolTipOnCurrentMousePos()
{
    CALL_STACK_MESSAGE_NONE
    POINT p;
    GetCursorPos(&p);
    Model->SuppressAt(p.x, p.y);
}

static BOOL ToolTipRegistred = FALSE;

BOOL CToolTip::RegisterClass()
{
    CALL_STACK_MESSAGE1("CToolTip::Create()");
    if (!ToolTipRegistred)
    {
        if (!CWindow::RegisterUniversalClass(CS_SAVEBITS, 0, 0, NULL,
                                             LoadCursor(NULL, IDC_ARROW), (HBRUSH)NULL,
                                             NULL, WC_TOOLTIP, NULL))
        {
            TRACE_E("CToolTip RegisterUniversalClass failed");
            return FALSE;
        }
        ToolTipRegistred = TRUE;
    }
    return TRUE;
}

BOOL CToolTip::Create(HWND hParent)
{
    CALL_STACK_MESSAGE1("CToolTip::Create()");
    if (!ToolTipRegistred && !RegisterClass())
        return FALSE;

    if (HWindow != NULL)
    {
        if (IsWindowVisible(HWindow)) // if the window is already hidden, we won't warn because it's a delayed message delivery and the window would be destroyed next, see CToolTip::MessageLoop()
            TRACE_E("CToolTip::Create() Tooltip window already exists!");
        // cross thread boundary and hide tooltip in the thread where it was opened
        SendMessage(HWindow, WM_USER_HIDETOOLTIP, 0, 0);
    }

    if (hParent == NULL)
        TRACE_E("CToolTip::Create hParent==NULL!");
    CreateEx(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, // extended window style
             WC_TOOLTIP,                       // address of registered class name
             L"",                           // address of window name
             WS_POPUP | WS_BORDER,             // window style
             0, 0, 0, 0,
             hParent,   // handle of parent or owner window
             NULL,      // handle of menu or child-window identifier
             HInstance, // handle of application instance
             this);

    if (HWindow == NULL)
    {
        TRACE_E("CToolTip::Create() failed");
        return FALSE;
    }

    return TRUE;
}

DWORD
CToolTip::GetTime(BOOL init)
{
    // casy viz MSDN/TTM_SETDELAYTIME
    if (init)
        return GetDoubleClickTime();
    else
        return (GetDoubleClickTime() * 10) / 100;
}

// the only method I found for detecting cursor height
// is drawing the cursor mask into a DIB and then searching the bit field
BOOL GetCursorHeight(HCURSOR hCursor)
{
    if (hCursor == 0)
        return 0;

    HDC hMemDC = HANDLES(CreateCompatibleDC(NULL));
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 32;
    bi.bmiHeader.biHeight = 32;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 1; // each line will be represented by 32 bits
    bi.bmiHeader.biCompression = BI_RGB;
    bi.bmiHeader.biClrUsed = 0;
    bi.bmiHeader.biClrImportant = 0;
    void* bits;
    HBITMAP hDib = HANDLES(CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0));

    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hMemDC, hDib);
    DrawIconEx(hMemDC, 0, 0, hCursor, 0, 0, 0, NULL, DI_MASK | DI_DEFAULTSIZE);
    SelectObject(hMemDC, hOldBitmap);

    GdiFlush(); // Flush the GDI batch, so we can play with the bits

    // bitmap stored from the last scanline towards the zeroth
    int i;
    for (i = 0; i < 32; i++)
    {
        if (*((DWORD*)bits + i) != 0xffffffff)
            break;
    }

    HANDLES(DeleteObject(hDib));

    HANDLES(DeleteDC(hMemDC));

    ICONINFO ii;
    if (GetIconInfo(hCursor, &ii))
    {
        DeleteObject(ii.hbmMask);
        DeleteObject(ii.hbmColor);
    }
    else
        ii.yHotspot = 0;

    return 32 - i - ii.yHotspot;
}

void CToolTip::MessageLoop()
{
    CALL_STACK_MESSAGE1("CToolTip::MessageLoop()");
    SetCapture(HWindow);
    SetCursor(LoadCursor(NULL, IDC_ARROW));
    IsModal = TRUE;
    ExitASAP = FALSE;
    MSG msg;
    while (!ExitASAP && GetMessageW(&msg, NULL, 0, 0))
    {
        switch (msg.message)
        {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
        case WM_NCLBUTTONUP:
        case WM_NCRBUTTONDOWN:
        case WM_NCRBUTTONUP:
        case WM_NCMBUTTONDOWN:
        case WM_NCMBUTTONUP:
        case WM_SYSKEYDOWN:
        case WM_KEYDOWN:
        case WM_CANCELMODE:
        case WM_CAPTURECHANGED:
        case WM_ACTIVATEAPP:
        case WM_ACTIVATE:
        case WM_NCACTIVATE:
        case WM_KILLFOCUS:
        {
            ExitASAP = TRUE;
            break;
        }
        }
        if (!ExitASAP)
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (GetCapture() == HWindow)
        ReleaseCapture();

    ShowWindow(HWindow, SW_HIDE);
    IsModal = FALSE;

    // our window was captured, we received all messages
    // now we need to deliver the last message to the recipient
    if (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN ||
        msg.message == WM_MBUTTONDOWN)
    {
        HWND hWindow = WindowFromPoint(msg.pt);
        if (hWindow != NULL && hWindow != HWindow &&
            GetWindowThreadProcessId(hWindow, NULL) == SalGetCurrentThreadId()) // SendMessage(hWindow, WM_NCHITTEST to another thread caused deadlock
        {
            POINT p;
            p.x = GET_X_LPARAM(msg.lParam);
            p.y = GET_Y_LPARAM(msg.lParam);
            ClientToScreen(msg.hwnd, &p);
            LRESULT hit = SendMessage(hWindow, WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y));
            if (hit == HTCLIENT)
                ScreenToClient(hWindow, &p);
            else
            {
                switch (msg.message)
                {
                case WM_LBUTTONDOWN:
                    msg.message = WM_NCLBUTTONDOWN;
                    break;
                case WM_RBUTTONDOWN:
                    msg.message = WM_NCRBUTTONDOWN;
                    break;
                case WM_MBUTTONDOWN:
                    msg.message = WM_NCMBUTTONDOWN;
                    break;
                }
                msg.wParam = hit;
            }
            msg.lParam = MAKELPARAM(p.x, p.y);
            msg.hwnd = hWindow;

            // give the dialog an opportunity to set the default push button
            HWND hDialog = GetTopVisibleParent(hWindow);

            if (hDialog != NULL)
            {
                DWORD pid;
                GetWindowThreadProcessId(hDialog, &pid);
                // we must not deliver the message to another process,
                // otherwise Salamander would crash in USER32.DLL
                if (pid == gProcess->GetCurrentProcessId())
                {
                    if (hDialog == NULL || !IsDialogMessage(hDialog, &msg))
                    {
                        TranslateMessage(&msg);
                        DispatchMessageW(&msg);
                    }
                }
            }
        }
    }
    //IsModal = FALSE; // it's too late here, switching between two tooltips won't work afterwards, e.g. Config > Change Drive Menu dialog
    HNotifyWindow = NULL;
    LastID = 0;
    Model->Reset();
    Hide(); // IsModal is now FALSE, we can call Hide()
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB)
    {
        HWND hDialog = GetForegroundWindow();
        if (hDialog == NULL || !IsDialogMessage(hDialog, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

BOOL CToolTip::GetText()
{
    if (HNotifyWindow != NULL)
    {
        Text[0] = 0;
        SendMessage(HNotifyWindow, WM_USER_TTGETTEXTW, LastID, (LPARAM)Text);
        TextLen = (int)wcslen(Text);
    }
    if (TextLen == 0)
    {
        // we didn't receive text - hide the previous tooltip and exit
        if (HWindow != NULL)
            Hide();
        return FALSE;
    }
    return TRUE;
}

void CToolTip::GetNeededWindowSize(SIZE* sz)
{
    HDC hDC = HANDLES(GetDC(HWindow));
    SelectObject(hDC, TooltipFont);
    RECT tR;
    tR.left = 0;
    tR.top = 0;
    tR.right = 0;
    tR.bottom = 0;
    DrawTextW(hDC, Text, TextLen, &tR, DT_CALCRECT | DT_LEFT | DT_NOPREFIX | DT_EXPANDTABS);
    HANDLES(ReleaseDC(HWindow, hDC));
    // the text with its padding and the border (common/ui/ToolTipSpec.h)
    int width = 0, height = 0;
    ToolTipWindowSize(tR.right - tR.left, tR.bottom - tR.top, width, height);
    sz->cx = width;
    sz->cy = height;
}

BOOL CToolTip::Show(int x, int y, BOOL considerCursor, BOOL modal, HWND hParent)
{
    CALL_STACK_MESSAGE1("CToolTip::Show()");

    // extract text from window
    TextLen = 0;

    if (GetText())
    {
        // measure text
        SIZE sz;
        GetNeededWindowSize(&sz);

        const int cursorHeight = considerCursor ? GetCursorHeight(GetCursor()) : 0;
        if (HWindow != NULL)
            Hide(); // hide previous tooltip

        // ensure tooltip visibility on screen: below the cursor, above it when it does not fit
        // (common/ui/ToolTipSpec.h)
        RECT r, clipRect;
        r.left = x;
        r.right = x + 1;
        r.top = y + cursorHeight;
        r.bottom = r.top + 1;
        MultiMonGetClipRectByRect(&r, &clipRect, NULL);
        const ToolTipRect screen = {clipRect.left, clipRect.top, clipRect.right, clipRect.bottom};
        const int pointerX = x, pointerY = y;
        ToolTipPlace(pointerX, pointerY, cursorHeight, sz.cx, sz.cy, screen, x, y);

        Create(hParent);
        SetWindowPos(HWindow, NULL, x, y, sz.cx, sz.cy, SWP_SHOWWINDOW | SWP_NOACTIVATE);

        if (modal)
        {
            MessageLoop();
        }
    }
    else
        return FALSE;

    return TRUE;
}

void CToolTip::Hide()
{
    CALL_STACK_MESSAGE_NONE
    if (IsModal)
    {
        ExitASAP = TRUE;
    }
    else if (HWindow != NULL)
    {
        // cross thread boundary and hide tooltip in the thread where it was opened
        SendMessage(HWindow, WM_USER_HIDETOOLTIP, 0, 0);
    }
}

VOID CALLBACK ToolTipTimerProc(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime)
{
    if (MainWindow != NULL && MainWindow->ToolTip != NULL)
    {
        CToolTip* toolTip = MainWindow->ToolTip;
        //    if (toolTip->HWindow == NULL)
        //      toolTip->Create();

        toolTip->OnTimer();
    }
}

void CToolTip::MySetTimer(DWORD elapse)
{
    if (TimerID != 0)
        KillTimer(NULL, TimerID);
    TimerID = SetTimer(NULL, 0, elapse, ToolTipTimerProc);
}

void CToolTip::MyKillTimer()
{
    if (TimerID != 0)
        KillTimer(NULL, TimerID);
    TimerID = 0;
}

void CToolTip::ClearCurrentToolTip(HWND owner)
{
    if (owner != NULL && HNotifyWindow == owner)
        SetCurrentToolTip(NULL, 0, 0);
}

void CToolTip::SetCurrentToolTip(HWND hNotifyWindow, DWORD id, int showDelay)
{
    CALL_STACK_MESSAGE2("CToolTip::SetCurrentToolTip(, 0x%X)", id);
    if (IsModal)
        return; // during modal tooltip we don't accept this call
    const DWORD pos = GetMessagePos();
    Model->SetCurrent((std::uintptr_t)hNotifyWindow, id, GET_X_LPARAM(pos), GET_Y_LPARAM(pos), showDelay);
    HNotifyWindow = (HWND)Model->Owner();
    LastID = Model->Id();
}

BOOL HasActiveParent(HWND hWindow)
{
    CALL_STACK_MESSAGE_NONE
    HWND hIterator = hWindow;
    for (;;)
    {
        HWND hParent = GetParent(hIterator);
        if (hParent == NULL)
            return GetActiveWindow() == hIterator;
        if (hParent == GetForegroundWindow())
            return TRUE;
        hIterator = hParent;
    }
}

void CToolTip::OnTimer()
{
    CALL_STACK_MESSAGE1("CToolTip::OnTimer()");
    Model->OnTimer();
    HNotifyWindow = (HWND)Model->Owner();
    LastID = Model->Id();
}

LRESULT
CToolTip::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CToolTip::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam,
                        lParam);
    switch (uMsg)
    {
    case WM_USER_REFRESHTOOLTIP:
    {
        // we must preserve the existing window -- just stretch it for new text
        if (GetText())
        {
            SIZE sz;
            GetNeededWindowSize(&sz); // ignoring handling of overflow from screen
            SetWindowPos(HWindow, NULL, 0, 0, sz.cx, sz.cy, SWP_NOACTIVATE | SWP_NOMOVE);
            InvalidateRect(HWindow, NULL, TRUE);
            UpdateWindow(HWindow);
        }
        return 0;
    }

    case WM_ERASEBKGND:
    {
        // erase background and simultaneously draw text
        HDC hDC = (HDC)wParam;
        RECT r;
        GetClientRect(HWindow, &r);
        DarkModeColors colors;
        BOOL useDark = DarkMode_GetColors(&colors);
        if (useDark)
            FillRectWithColor(hDC, &r, colors.ToolTipBackground);
        else
            FillRect(hDC, &r, (HBRUSH)(COLOR_INFOBK + 1));
        HFONT hOldFont = (HFONT)SelectObject(hDC, TooltipFont);
        COLORREF oldTextColor = SetTextColor(hDC, useDark ? colors.ToolTipText : GetSysColor(COLOR_INFOTEXT));
        int oldBkMode = SetBkMode(hDC, TRANSPARENT);
        r.left += ToolTipTextX;
        r.top += ToolTipTextY;
        DrawTextW(hDC, Text, TextLen, &r, DT_LEFT | DT_NOPREFIX | DT_NOCLIP | DT_EXPANDTABS);
        SetBkMode(hDC, oldBkMode);
        SetTextColor(hDC, oldTextColor);
        SelectObject(hDC, hOldFont);
        return TRUE;
    }

    case WM_PAINT:
    {
        // do nothing - everything is handled in WM_ERASEBKGND
        PAINTSTRUCT ps;
        HANDLES(BeginPaint(HWindow, &ps));
        HANDLES(EndPaint(HWindow, &ps));
        return 0;
    }

    case WM_USER_HIDETOOLTIP:
    {
        DestroyWindow(HWindow);
        return 0;
    }

    case WM_DESTROY:
    {
        MyKillTimer();
        Model->Cancel();
        break;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}
