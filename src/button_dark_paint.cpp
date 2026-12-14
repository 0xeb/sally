// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// Extracted from the core dark-mode adapter. Standalone Win32 code is compiled
// into both the core and plugins, without a module-specific precompiled header.
#include "button_dark_paint.h"
#include <algorithm>
#include <cstring>
#include <uxtheme.h>
#include <vssym32.h>

#pragma comment(lib, "uxtheme.lib")

static void FillRectSolid(HDC dc, const RECT* bounds, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    if (brush != NULL)
    {
        FillRect(dc, bounds, brush);
        DeleteObject(brush);
    }
}

static BOOL IsRadioButtonStyle(LONG_PTR style)
{
    switch (style & BS_TYPEMASK)
    {
    case BS_RADIOBUTTON:
    case BS_AUTORADIOBUTTON:
        return TRUE;
    }
    return FALSE;
}

static BOOL IsCheckButtonStyle(LONG_PTR style)
{
    switch (style & BS_TYPEMASK)
    {
    case BS_CHECKBOX:
    case BS_AUTOCHECKBOX:
    case BS_3STATE:
    case BS_AUTO3STATE:
        return TRUE;
    }
    return FALSE;
}

BOOL ButtonDarkIsCheckOrRadioStyle(LONG_PTR style)
{
    return (style & BS_PUSHLIKE) == 0 && (IsCheckButtonStyle(style) || IsRadioButtonStyle(style));
}

static DWORD GetGroupBoxTextFlags(HWND hwnd)
{
    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    DWORD flags = DT_SINGLELINE | DT_VCENTER;

    if ((style & BS_CENTER) == BS_CENTER)
        flags |= DT_CENTER;
    else if ((style & BS_RIGHT) == BS_RIGHT)
        flags |= DT_RIGHT;
    else
        flags |= DT_LEFT;

    LRESULT uiState = SendMessage(hwnd, WM_QUERYUISTATE, 0, 0);
    if ((uiState & UISF_HIDEACCEL) != 0)
        flags |= DT_HIDEPREFIX;

    return flags;
}

BOOL ButtonDarkPaintGroupBox(HWND hwnd, HDC paintDC, const ButtonDarkColors& colors)
{
    PAINTSTRUCT ps;
    HDC hdc = paintDC;
    if (hdc == NULL)
        hdc = BeginPaint(hwnd, &ps);
    if (hdc == NULL)
        return FALSE;

    RECT client;
    GetClientRect(hwnd, &client);
    if (client.right > client.left && client.bottom > client.top)
    {
        HFONT hFont = (HFONT)SendMessage(hwnd, WM_GETFONT, 0, 0);
        if (hFont == NULL)
            hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

        HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);
        int oldBkMode = SetBkMode(hdc, TRANSPARENT);
        COLORREF oldTextColor = SetTextColor(hdc, IsWindowEnabled(hwnd) ? colors.DialogText : colors.DisabledText);
        COLORREF oldBkColor = SetBkColor(hdc, colors.DialogBackground);

        TEXTMETRICW tm;
        memset(&tm, 0, sizeof(tm));
        GetTextMetricsW(hdc, &tm);
        int frameTop = (std::max<LONG>)(1, (tm.tmHeight + 1) / 2);

        HPEN hPen = CreatePen(PS_SOLID, 1, colors.Border);
        HPEN hOldPen = NULL;
        if (hPen != NULL)
            hOldPen = (HPEN)SelectObject(hdc, hPen);

        RECT frame = client;
        frame.top = (std::min<LONG>)(frame.bottom - 1, frameTop);
        frame.right--;
        frame.bottom--;
        if (frame.right > frame.left && frame.bottom > frame.top)
        {
            MoveToEx(hdc, frame.left, frame.top, NULL);
            LineTo(hdc, frame.right, frame.top);
            LineTo(hdc, frame.right, frame.bottom);
            LineTo(hdc, frame.left, frame.bottom);
            LineTo(hdc, frame.left, frame.top);
        }

        if (hOldPen != NULL)
            SelectObject(hdc, hOldPen);
        if (hPen != NULL)
            DeleteObject(hPen);

        int textLen = GetWindowTextLengthW(hwnd);
        if (textLen > 0)
        {
            wchar_t* text = new wchar_t[textLen + 1];
            if (text != NULL)
            {
                int copied = GetWindowTextW(hwnd, text, textLen + 1);
                if (copied > 0)
                {
                    DWORD textFlags = GetGroupBoxTextFlags(hwnd);
                    DWORD calcFlags = (textFlags & ~(DWORD)(DT_CENTER | DT_RIGHT)) | DT_LEFT | DT_CALCRECT;
                    RECT textCalc = {0, 0, (std::max<LONG>)(0, client.right - client.left), tm.tmHeight + tm.tmExternalLeading + 4};
                    DrawTextW(hdc, text, copied, &textCalc, calcFlags);

                    int textWidth = textCalc.right - textCalc.left;
                    int textHeight = (std::max<LONG>)(tm.tmHeight, textCalc.bottom - textCalc.top);
                    int margin = (std::max<LONG>)(7, tm.tmAveCharWidth);
                    int pad = (std::max<LONG>)(2, tm.tmAveCharWidth / 2);
                    int maxTextWidth = (std::max<LONG>)(0, client.right - client.left - 2 * margin);
                    if (textWidth > maxTextWidth)
                        textWidth = maxTextWidth;

                    int textLeft = margin;
                    if ((textFlags & DT_CENTER) != 0)
                        textLeft = (client.right - client.left - textWidth) / 2;
                    else if ((textFlags & DT_RIGHT) != 0)
                        textLeft = client.right - margin - textWidth;
                    textLeft = (std::max<LONG>)(margin, textLeft);

                    RECT gap = {
                        (std::max<LONG>)(client.left, textLeft - pad),
                        client.top,
                        (std::min<LONG>)(client.right, textLeft + textWidth + pad),
                        (std::min<LONG>)(client.bottom, (std::max<LONG>)(textHeight, frameTop + 2))};
                    HBRUSH hBrush = CreateSolidBrush(colors.DialogBackground);
                    if (hBrush != NULL)
                    {
                        FillRect(hdc, &gap, hBrush);
                        DeleteObject(hBrush);
                    }

                    RECT textRect = {
                        textLeft,
                        client.top,
                        (std::min<LONG>)(client.right - margin, textLeft + textWidth),
                        gap.bottom};
                    DrawTextW(hdc, text, copied, &textRect, textFlags);
                }
                delete[] text;
            }
        }

        SetBkColor(hdc, oldBkColor);
        SetTextColor(hdc, oldTextColor);
        SetBkMode(hdc, oldBkMode);
        if (hOldFont != NULL)
            SelectObject(hdc, hOldFont);
    }

    if (paintDC == NULL)
        EndPaint(hwnd, &ps);
    return TRUE;
}

static DWORD GetCheckRadioTextFlags(HWND hwnd)
{
    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    DWORD flags = 0;

    if ((style & BS_CENTER) == BS_CENTER)
        flags |= DT_CENTER;
    else if ((style & BS_RIGHT) == BS_RIGHT)
        flags |= DT_RIGHT;
    else
        flags |= DT_LEFT;

    if ((style & BS_MULTILINE) != 0)
        flags |= DT_WORDBREAK;
    else
    {
        flags |= DT_SINGLELINE | DT_END_ELLIPSIS;
        LONG_PTR vAlign = style & BS_VCENTER;
        if (vAlign == BS_BOTTOM)
            flags |= DT_BOTTOM;
        else if (vAlign != BS_TOP)
            flags |= DT_VCENTER;
    }

#ifdef BS_NOPREFIX
    if ((style & BS_NOPREFIX) != 0)
        flags |= DT_NOPREFIX;
    else
#endif
    {
        LRESULT uiState = SendMessage(hwnd, WM_QUERYUISTATE, 0, 0);
        if ((uiState & UISF_HIDEACCEL) != 0)
            flags |= DT_HIDEPREFIX;
    }

    return flags;
}

static int GetCheckRadioThemeState(HWND hwnd, LONG_PTR style, BOOL hot)
{
    BOOL enabled = IsWindowEnabled(hwnd);
    BOOL pressed = (SendMessage(hwnd, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
    LRESULT checkState = SendMessage(hwnd, BM_GETCHECK, 0, 0);
    int stateOffset = 0;

    if (!enabled)
        stateOffset = 3;
    else if (pressed)
        stateOffset = 2;
    else if (hot)
        stateOffset = 1;

    if (IsRadioButtonStyle(style))
        return (checkState == BST_CHECKED ? RBS_CHECKEDNORMAL : RBS_UNCHECKEDNORMAL) + stateOffset;

    if (checkState == BST_INDETERMINATE)
        return CBS_MIXEDNORMAL + stateOffset;
    if (checkState == BST_CHECKED)
        return CBS_CHECKEDNORMAL + stateOffset;
    return CBS_UNCHECKEDNORMAL + stateOffset;
}

BOOL ButtonDarkPaintCheckRadio(HWND hwnd, HDC paintDC, const ButtonDarkColors& colors, BOOL hot)
{
    if (!ButtonDarkIsCheckOrRadioStyle(GetWindowLongPtr(hwnd, GWL_STYLE)))
        return FALSE;

    PAINTSTRUCT ps;
    HDC hdc = paintDC;
    if (hdc == NULL)
        hdc = BeginPaint(hwnd, &ps);
    if (hdc == NULL)
        return FALSE;

    RECT client;
    GetClientRect(hwnd, &client);
    FillRectSolid(hdc, &client, colors.DialogBackground);

    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    HFONT hFont = (HFONT)SendMessage(hwnd, WM_GETFONT, 0, 0);
    if (hFont == NULL)
        hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    HFONT hOldFont = (HFONT)SelectObject(hdc, hFont);
    int oldBkMode = SetBkMode(hdc, TRANSPARENT);
    COLORREF oldTextColor = SetTextColor(hdc, IsWindowEnabled(hwnd) ? colors.DialogText : colors.DisabledText);
    COLORREF oldBkColor = SetBkColor(hdc, colors.DialogBackground);

    TEXTMETRICW tm;
    memset(&tm, 0, sizeof(tm));
    GetTextMetricsW(hdc, &tm);

    BOOL radio = IsRadioButtonStyle(style);
    int part = radio ? BP_RADIOBUTTON : BP_CHECKBOX;
    int state = GetCheckRadioThemeState(hwnd, style, hot);
    SIZE glyphSize = {GetSystemMetrics(SM_CXMENUCHECK), GetSystemMetrics(SM_CYMENUCHECK)};
    HTHEME hTheme = OpenThemeData(hwnd, L"Button");
    if (hTheme != NULL)
    {
        SIZE themeSize = {0};
        if (SUCCEEDED(GetThemePartSize(hTheme, hdc, part, state, NULL, TS_TRUE, &themeSize)) &&
            themeSize.cx > 0 && themeSize.cy > 0)
            glyphSize = themeSize;
    }
    if (glyphSize.cx <= 0)
        glyphSize.cx = (std::max<LONG>)(12, tm.tmHeight);
    if (glyphSize.cy <= 0)
        glyphSize.cy = (std::max<LONG>)(12, tm.tmHeight);

    int margin = (std::max<LONG>)(2, tm.tmAveCharWidth / 2);
    int spacing = (std::max<LONG>)(4, tm.tmAveCharWidth / 2);
    int height = client.bottom - client.top;
    LONG_PTR vAlign = style & BS_VCENTER;
    int glyphTop = client.top + (height - glyphSize.cy) / 2;
    if (vAlign == BS_TOP)
        glyphTop = client.top;
    else if (vAlign == BS_BOTTOM)
        glyphTop = client.bottom - glyphSize.cy;

    RECT glyphRect = {0};
    glyphRect.top = glyphTop;
    glyphRect.bottom = glyphTop + glyphSize.cy;

    RECT textRect = client;
    textRect.top = client.top;
    textRect.bottom = client.bottom;

    BOOL glyphOnRight = (style & BS_LEFTTEXT) != 0;
    if (glyphOnRight)
    {
        glyphRect.right = client.right - margin;
        glyphRect.left = glyphRect.right - glyphSize.cx;
        textRect.left = client.left + margin;
        textRect.right = (std::max<LONG>)(textRect.left, glyphRect.left - spacing);
    }
    else
    {
        glyphRect.left = client.left + margin;
        glyphRect.right = glyphRect.left + glyphSize.cx;
        textRect.left = (std::min<LONG>)(client.right, glyphRect.right + spacing);
        textRect.right = client.right - margin;
    }

    BOOL glyphDrawn = FALSE;
    if (hTheme != NULL)
    {
        glyphDrawn = SUCCEEDED(DrawThemeBackground(hTheme, hdc, part, state, &glyphRect, NULL));
        CloseThemeData(hTheme);
    }
    if (!glyphDrawn)
    {
        UINT glyphState = radio ? DFCS_BUTTONRADIO : DFCS_BUTTONCHECK;
        LRESULT checkState = SendMessage(hwnd, BM_GETCHECK, 0, 0);
        if (!radio && checkState == BST_INDETERMINATE)
            glyphState = DFCS_BUTTON3STATE | DFCS_CHECKED;
        else if (checkState == BST_CHECKED)
            glyphState |= DFCS_CHECKED;
        if (!IsWindowEnabled(hwnd))
            glyphState |= DFCS_INACTIVE;
        if ((SendMessage(hwnd, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0)
            glyphState |= DFCS_PUSHED;
        DrawFrameControl(hdc, &glyphRect, DFC_BUTTON, glyphState);
    }

    int textLen = GetWindowTextLengthW(hwnd);
    if (textLen > 0 && textRect.right > textRect.left && textRect.bottom > textRect.top)
    {
        wchar_t* text = new wchar_t[textLen + 1];
        if (text != NULL)
        {
            int copied = GetWindowTextW(hwnd, text, textLen + 1);
            if (copied > 0)
                DrawTextW(hdc, text, copied, &textRect, GetCheckRadioTextFlags(hwnd));
            delete[] text;
        }
    }

    if (GetFocus() == hwnd || (SendMessage(hwnd, BM_GETSTATE, 0, 0) & BST_FOCUS) != 0)
    {
        RECT focusRect = textRect;
        if (focusRect.right <= focusRect.left || focusRect.bottom <= focusRect.top)
            focusRect = glyphRect;
        InflateRect(&focusRect, 1, 1);
        IntersectRect(&focusRect, &focusRect, &client);
        if (focusRect.right > focusRect.left && focusRect.bottom > focusRect.top)
            DrawFocusRect(hdc, &focusRect);
    }

    SetBkColor(hdc, oldBkColor);
    SetTextColor(hdc, oldTextColor);
    SetBkMode(hdc, oldBkMode);
    if (hOldFont != NULL)
        SelectObject(hdc, hOldFont);

    if (paintDC == NULL)
        EndPaint(hwnd, &ps);
    return TRUE;
}
