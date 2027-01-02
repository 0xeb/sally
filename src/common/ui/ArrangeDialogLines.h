// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <vector>

namespace sally::ui
{
inline BOOL CALLBACK FindHorizLines(HWND hwnd, LPARAM lParam)
{
    RECT r;
    GetClientRect(hwnd, &r);
    if (r.bottom == 0)
    {
        LONG style = GetWindowLongW(hwnd, GWL_STYLE);
        if ((style & SS_TYPEMASK) == SS_ETCHEDHORZ)
        {
            wchar_t className[300];
            if (GetClassNameW(hwnd, className, _countof(className)) && _wcsicmp(className, L"Static") == 0)
                ((std::vector<HWND>*)lParam)->push_back(hwnd);
        }
    }
    return TRUE;
}

inline BOOL CALLBACK FindGroupBoxes(HWND hwnd, LPARAM lParam)
{
    LONG style = GetWindowLongW(hwnd, GWL_STYLE);
    if ((style & BS_TYPEMASK) == BS_GROUPBOX)
    {
        wchar_t className[300];
        if (GetClassNameW(hwnd, className, _countof(className)) && _wcsicmp(className, L"Button") == 0)
            ((std::vector<HWND>*)lParam)->push_back(hwnd);
    }
    return TRUE;
}

struct CDataForFindHorizLineLabel
{
    HWND Line;
    RECT LineRect;
    HWND Label;
    BOOL IsCheckOrRadioBox;
    BOOL NoPrefix;
    BOOL MoreLabels;
};

inline BOOL CALLBACK FindHorizLineLabel(HWND hwnd, LPARAM lParam)
{
    CDataForFindHorizLineLabel* data = (CDataForFindHorizLineLabel*)lParam;
    if (data->Line != hwnd)
    {
        RECT r;
        GetWindowRect(hwnd, &r);
        if (r.top <= data->LineRect.top && r.bottom >= data->LineRect.bottom)
        {
            if (r.left < data->LineRect.left && r.right < data->LineRect.right)
            {
                wchar_t className[300];
                if (GetClassNameW(hwnd, className, _countof(className)))
                {
                    LONG style = GetWindowLongW(hwnd, GWL_STYLE);
                    if (_wcsicmp(className, L"Static") == 0)
                    {
                        if ((style & SS_TYPEMASK) == SS_LEFT ||
                            (style & SS_TYPEMASK) == SS_SIMPLE ||
                            (style & SS_TYPEMASK) == SS_LEFTNOWORDWRAP)
                        {
                            data->IsCheckOrRadioBox = FALSE;
                            data->NoPrefix = (style & SS_NOPREFIX) != 0;
                            if (data->Label != nullptr)
                                data->MoreLabels = TRUE;
                            else
                                data->Label = hwnd;
                        }
                    }
                    else
                    {
                        if (_wcsicmp(className, L"Button") == 0)
                        {
                            if (((style & BS_TYPEMASK) == BS_CHECKBOX ||
                                 (style & BS_TYPEMASK) == BS_AUTOCHECKBOX ||
                                 (style & BS_TYPEMASK) == BS_AUTO3STATE ||
                                 (style & BS_TYPEMASK) == BS_3STATE ||
                                 (style & BS_TYPEMASK) == BS_RADIOBUTTON ||
                                 (style & BS_TYPEMASK) == BS_AUTORADIOBUTTON) &&
                                (style & BS_PUSHLIKE) == 0)
                            {
                                data->IsCheckOrRadioBox = TRUE;
                                data->NoPrefix = FALSE;
                                if (data->Label != nullptr)
                                    data->MoreLabels = TRUE;
                                else
                                    data->Label = hwnd;
                            }
                        }
                    }
                }
            }
        }
    }
    return TRUE;
}

struct CDataForFindGroupBoxLabel
{
    HWND GroupBox;
    RECT GroupBoxRect;
    HWND Label;
    BOOL MoreLabels;
};

inline BOOL CALLBACK FindGroupBoxLabel(HWND hwnd, LPARAM lParam)
{
    CDataForFindGroupBoxLabel* data = (CDataForFindGroupBoxLabel*)lParam;
    if (data->GroupBox != hwnd)
    {
        RECT r;
        GetWindowRect(hwnd, &r);
        if (r.top <= data->GroupBoxRect.top && r.bottom >= data->GroupBoxRect.top &&
            r.left >= data->GroupBoxRect.left && r.right <= data->GroupBoxRect.right)
        {
            wchar_t className[300];
            if (GetClassNameW(hwnd, className, _countof(className)) &&
                _wcsicmp(className, L"Button") == 0)
            {
                LONG style = GetWindowLongW(hwnd, GWL_STYLE);
                if (((style & BS_TYPEMASK) == BS_CHECKBOX ||
                     (style & BS_TYPEMASK) == BS_AUTOCHECKBOX ||
                     (style & BS_TYPEMASK) == BS_AUTO3STATE ||
                     (style & BS_TYPEMASK) == BS_3STATE ||
                     (style & BS_TYPEMASK) == BS_RADIOBUTTON ||
                     (style & BS_TYPEMASK) == BS_AUTORADIOBUTTON) &&
                    (style & BS_PUSHLIKE) == 0)
                {
                    if (data->Label != nullptr)
                        data->MoreLabels = TRUE;
                    else
                        data->Label = hwnd;
                }
            }
        }
    }
    return TRUE;
}

template <class Unexpected>
void ArrangeDialogLines(HWND hWindow, Unexpected&& unexpected)
{
    std::vector<HWND> horizLines;
    EnumChildWindows(hWindow, FindHorizLines, (LPARAM)&horizLines);

    HDC hDC = GetDC(hWindow);
    int spaceWidth = -1;
    RECT windowRect;
    GetWindowRect(hWindow, &windowRect);
    for (size_t i = 0; i < horizLines.size(); i++)
    {
        CDataForFindHorizLineLabel data;
        data.Line = horizLines[i];
        data.Label = nullptr;
        data.MoreLabels = FALSE;
        data.IsCheckOrRadioBox = FALSE;
        data.NoPrefix = FALSE;
        GetWindowRect(data.Line, &data.LineRect);
        EnumChildWindows(hWindow, FindHorizLineLabel, (LPARAM)&data);
        if (data.Label != nullptr)
        {
            if (data.MoreLabels)
                unexpected("unexpected situation: more labels for one horizontal line!");
            else
            {
                HFONT hFont = (HFONT)SendMessageW(data.Label, WM_GETFONT, 0, 0);
                HFONT hOldFont = (HFONT)SelectObject(hDC, hFont);
                if (spaceWidth == -1)
                {
                    SIZE sz;
                    GetTextExtentPoint32W(hDC, L" ", 1, &sz);
                    spaceWidth = sz.cx;
                }
                RECT labelRect;
                GetWindowRect(data.Label, &labelRect);
                WCHAR text[1000];
                GetWindowTextW(data.Label, text, _countof(text));
                int textLen = (int)wcslen(text);
                if (textLen > 0 && text[textLen - 1] == ' ')
                    text[--textLen] = 0;
                DWORD dtFlags = DT_CALCRECT | DT_LEFT | DT_SINGLELINE | (data.NoPrefix ? DT_NOPREFIX : 0);
                RECT txtR = labelRect;
                txtR.right -= txtR.left;
                txtR.bottom -= txtR.top;
                txtR.left = txtR.top = 0;
                DrawTextW(hDC, text, textLen, &txtR, dtFlags);
                SelectObject(hDC, hOldFont);

                POINT p;
                p.x = labelRect.left;
                p.y = labelRect.top;
                ScreenToClient(hWindow, &p);
                POINT p2;
                p2.x = data.LineRect.left;
                p2.y = data.LineRect.top;
                ScreenToClient(hWindow, &p2);

                if (labelRect.right + 5 * spaceWidth < data.LineRect.left)
                    unexpected("unexpected situation: horizontal line begins more than five spaces behind label, ignoring label...");
                else
                {
                    if (data.IsCheckOrRadioBox)
                    {
                        LOGFONTW lf;
                        GetObjectW(hFont, sizeof(LOGFONTW), &lf);
                        int boxSize = -lf.lfHeight < 13 ? 16 :
                                          -lf.lfHeight < 16 ? 20
                                                            :
                                          -lf.lfHeight < 21 ? 25
                                                            : 27;
                        if (p2.x + (data.LineRect.right - data.LineRect.left) > p.x + boxSize + txtR.right + 2 * spaceWidth)
                        {
                            MoveWindow(data.Label, p.x, p.y, boxSize + txtR.right + spaceWidth, labelRect.bottom - labelRect.top, TRUE);
                            MoveWindow(data.Line, p.x + boxSize + txtR.right + 2 * spaceWidth, p2.y,
                                       p2.x + (data.LineRect.right - data.LineRect.left) - (p.x + boxSize + txtR.right + 2 * spaceWidth),
                                       data.LineRect.bottom - data.LineRect.top, TRUE);
                        }
                    }
                    else
                    {
                        if (p2.x + (data.LineRect.right - data.LineRect.left) > p.x + txtR.right + 2 * spaceWidth)
                        {
                            MoveWindow(data.Label, p.x, p.y, txtR.right + spaceWidth, labelRect.bottom - labelRect.top, TRUE);
                            MoveWindow(data.Line, p.x + txtR.right + 2 * spaceWidth, p2.y,
                                       p2.x + (data.LineRect.right - data.LineRect.left) - (p.x + txtR.right + 2 * spaceWidth),
                                       data.LineRect.bottom - data.LineRect.top, TRUE);
                        }
                    }
                }
            }
        }
        else
        {
            POINT p;
            p.x = data.LineRect.left;
            p.y = data.LineRect.top;
            ScreenToClient(hWindow, &p);
            RECT rect = {0, 0, 20, 1};
            MapDialogRect(hWindow, &rect);
            if (p.x > rect.right)
                unexpected("label not found, but line begins more than 20 dlg-units from left side of dialog!");
        }
    }

    horizLines.clear();
    EnumChildWindows(hWindow, FindGroupBoxes, (LPARAM)&horizLines);
    for (size_t i = 0; i < horizLines.size(); i++)
    {
        CDataForFindGroupBoxLabel data;
        data.GroupBox = horizLines[i];
        data.Label = nullptr;
        data.MoreLabels = FALSE;
        GetWindowRect(data.GroupBox, &data.GroupBoxRect);
        EnumChildWindows(hWindow, FindGroupBoxLabel, (LPARAM)&data);
        if (data.Label != nullptr)
        {
            if (data.MoreLabels)
                unexpected("unexpected situation: more labels for one group box!");
            else
            {
                HFONT hFont = (HFONT)SendMessageW(data.Label, WM_GETFONT, 0, 0);
                HFONT hOldFont = (HFONT)SelectObject(hDC, hFont);
                if (spaceWidth == -1)
                {
                    SIZE sz;
                    GetTextExtentPoint32W(hDC, L" ", 1, &sz);
                    spaceWidth = sz.cx;
                }
                RECT labelRect;
                GetWindowRect(data.Label, &labelRect);
                WCHAR text[1000];
                GetWindowTextW(data.Label, text, _countof(text));
                int textLen = (int)wcslen(text);
                if (textLen > 0 && text[textLen - 1] == ' ')
                    text[--textLen] = 0;
                DWORD dtFlags = DT_CALCRECT | DT_LEFT | DT_SINGLELINE;
                RECT txtR = labelRect;
                txtR.right -= txtR.left;
                txtR.bottom -= txtR.top;
                txtR.left = txtR.top = 0;
                DrawTextW(hDC, text, textLen, &txtR, dtFlags);
                SelectObject(hDC, hOldFont);

                POINT p;
                p.x = labelRect.left;
                p.y = labelRect.top;
                ScreenToClient(hWindow, &p);
                LOGFONTW lf;
                GetObjectW(hFont, sizeof(LOGFONTW), &lf);
                int boxSize = -lf.lfHeight < 13 ? 16 :
                                  -lf.lfHeight < 16 ? 20
                                                    :
                                  -lf.lfHeight < 21 ? 25
                                                    : 27;
                MoveWindow(data.Label, p.x, p.y, boxSize + txtR.right + 2 * spaceWidth, labelRect.bottom - labelRect.top, TRUE);
            }
        }
    }
    ReleaseDC(hWindow, hDC);
}
}
