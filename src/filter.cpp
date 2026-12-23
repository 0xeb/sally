// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "find_dialog_actions.h"

#include "darkmode.h"
#include "ui/IPrompter.h"
#include "common/ui/FilterDarkSkin.h"

#include <uxtheme.h>

// the values' names: common/FilterCriteria.h (SaveTo, LoadFrom)

static const UINT_PTR FILTER_DARK_SKIN_SUBCLASS_ID = 1;
// the skin's colours and geometry: common/ui/FilterDarkSkin.h, shared with the Qt frontend
static const COLORREF FILTER_DARK_LINE = RGB(FilterDarkLine.R, FilterDarkLine.G, FilterDarkLine.B);
static const COLORREF FILTER_DARK_FRAME = RGB(FilterDarkFrame.R, FilterDarkFrame.G, FilterDarkFrame.B);
static const COLORREF FILTER_DARK_BUTTON = RGB(FilterDarkButton.R, FilterDarkButton.G, FilterDarkButton.B);
static const COLORREF FILTER_DARK_SECTION_LINE = RGB(FilterDarkSectionLine.R, FilterDarkSectionLine.G, FilterDarkSectionLine.B);

static FilterDarkRect FilterDarkOf(const RECT& r)
{
    return {r.left, r.top, r.right, r.bottom};
}

static RECT RectOf(const FilterDarkRect& r)
{
    return {r.left, r.top, r.right, r.bottom};
}

enum CFilterDarkSkinKind
{
    fdskStaticLine,
    fdskEdit,
    fdskCombo,
    fdskUpDown,
    fdskDateTime
};

struct CFilterDarkSkinState
{
    LONG_PTR Style;
    LONG_PTR ExStyle;
    CFilterDarkSkinKind Kind;
};

static LRESULT CALLBACK FilterDarkSkinSubclassProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData);

static void FilterFillRectSolid(HDC hdc, const RECT* rect, COLORREF color)
{
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(DC_BRUSH));
    COLORREF oldColor = SetDCBrushColor(hdc, color);
    FillRect(hdc, rect, (HBRUSH)GetStockObject(DC_BRUSH));
    SetDCBrushColor(hdc, oldColor);
    SelectObject(hdc, oldBrush);
}

static void FilterDrawRectOutline(HDC hdc, const RECT* rect, COLORREF color)
{
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    COLORREF oldColor = SetDCPenColor(hdc, color);
    Rectangle(hdc, rect->left, rect->top, rect->right, rect->bottom);
    SetDCPenColor(hdc, oldColor);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
}

static void FilterDrawDownArrow(HDC hdc, const RECT* rect, COLORREF color)
{
    FilterDarkPoint p[3];
    FilterDarkDownArrow(FilterDarkOf(*rect), p);
    POINT arrow[3] = {{p[0].x, p[0].y}, {p[1].x, p[1].y}, {p[2].x, p[2].y}};

    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(DC_BRUSH));
    COLORREF oldPenColor = SetDCPenColor(hdc, color);
    COLORREF oldBrushColor = SetDCBrushColor(hdc, color);
    Polygon(hdc, arrow, 3);
    SetDCBrushColor(hdc, oldBrushColor);
    SetDCPenColor(hdc, oldPenColor);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
}

static void FilterDrawUpArrow(HDC hdc, const RECT* rect, COLORREF color)
{
    FilterDarkPoint p[3];
    FilterDarkUpArrow(FilterDarkOf(*rect), p);
    POINT arrow[3] = {{p[0].x, p[0].y}, {p[1].x, p[1].y}, {p[2].x, p[2].y}};

    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(DC_BRUSH));
    COLORREF oldPenColor = SetDCPenColor(hdc, color);
    COLORREF oldBrushColor = SetDCBrushColor(hdc, color);
    Polygon(hdc, arrow, 3);
    SetDCBrushColor(hdc, oldBrushColor);
    SetDCPenColor(hdc, oldPenColor);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
}

static void FilterDrawCheckMark(HDC hdc, const RECT* rect, COLORREF color)
{
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    COLORREF oldColor = SetDCPenColor(hdc, color);
    FilterDarkPoint p[3];
    FilterDarkCheckMark(FilterDarkOf(*rect), p);
    MoveToEx(hdc, p[0].x, p[0].y, NULL);
    LineTo(hdc, p[1].x, p[1].y);
    LineTo(hdc, p[2].x, p[2].y);
    SetDCPenColor(hdc, oldColor);
    SelectObject(hdc, oldPen);
}

static void SetFilterWindowStyle(HWND hwnd, LONG_PTR style)
{
    if (hwnd == NULL || !IsWindow(hwnd))
        return;

    if (GetWindowLongPtr(hwnd, GWL_STYLE) == style)
        return;

    SetWindowLongPtr(hwnd, GWL_STYLE, style);
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static void SetFilterWindowExStyle(HWND hwnd, LONG_PTR exStyle)
{
    if (hwnd == NULL || !IsWindow(hwnd))
        return;

    if (GetWindowLongPtr(hwnd, GWL_EXSTYLE) == exStyle)
        return;

    SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle);
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

static BOOL GetFilterChildRectInDialog(HWND hDialog, int ctrlID, RECT* rect)
{
    if (hDialog == NULL || rect == NULL || !IsWindow(hDialog))
        return FALSE;

    HWND hChild = GetDlgItem(hDialog, ctrlID);
    if (hChild == NULL || !IsWindow(hChild))
        return FALSE;

    if (!GetWindowRect(hChild, rect))
        return FALSE;
    MapWindowPoints(NULL, hDialog, (POINT*)rect, 2);
    return TRUE;
}

static void PaintFilterDarkEditFrame(HWND hwnd)
{
    DarkModeColors colors;
    if (!DarkMode_GetColors(&colors))
        return;

    HDC hdc = GetWindowDC(hwnd);
    if (hdc == NULL)
        return;

    RECT window;
    GetWindowRect(hwnd, &window);
    OffsetRect(&window, -window.left, -window.top);

    RECT client;
    GetClientRect(hwnd, &client);
    MapWindowPoints(hwnd, NULL, (POINT*)&client, 2);
    RECT screenWindow;
    GetWindowRect(hwnd, &screenWindow);
    OffsetRect(&client, -screenWindow.left, -screenWindow.top);

    int savedDC = SaveDC(hdc);
    ExcludeClipRect(hdc, client.left, client.top, client.right, client.bottom);
    FilterFillRectSolid(hdc, &window, colors.InputBackground);
    RestoreDC(hdc, savedDC);

    FilterDrawRectOutline(hdc, &window, FILTER_DARK_FRAME);
    ReleaseDC(hwnd, hdc);
}

static BOOL PaintFilterDarkStaticLine(HWND hwnd, HDC paintDC)
{
    DarkModeColors colors;
    if (!DarkMode_GetColors(&colors))
        return FALSE;

    PAINTSTRUCT ps;
    HDC hdc = paintDC;
    if (hdc == NULL)
        hdc = BeginPaint(hwnd, &ps);
    if (hdc == NULL)
        return FALSE;

    RECT client;
    GetClientRect(hwnd, &client);
    FilterFillRectSolid(hdc, &client, colors.DialogBackground);
    int y = FilterDarkLineY(FilterDarkOf(client));

    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    COLORREF oldColor = SetDCPenColor(hdc, FILTER_DARK_LINE);
    MoveToEx(hdc, client.left, y, NULL);
    LineTo(hdc, client.right, y);
    SetDCPenColor(hdc, oldColor);
    SelectObject(hdc, oldPen);

    if (paintDC == NULL)
        EndPaint(hwnd, &ps);
    return TRUE;
}

static BOOL GetFilterComboText(HWND hwnd, LPWSTR text, int textLen)
{
    if (text == NULL || textLen <= 0)
        return FALSE;

    text[0] = 0;
    int curSel = (int)SendMessage(hwnd, CB_GETCURSEL, 0, 0);
    if (curSel >= 0)
    {
        SendMessage(hwnd, CB_GETLBTEXT, curSel, (LPARAM)text);
        text[textLen - 1] = 0;
        return text[0] != 0;
    }

    GetWindowTextW(hwnd, text, textLen);
    text[textLen - 1] = 0;
    return text[0] != 0;
}

static BOOL PaintFilterDarkCombo(HWND hwnd, HDC paintDC)
{
    DarkModeColors colors;
    if (!DarkMode_GetColors(&colors))
        return FALSE;

    PAINTSTRUCT ps;
    HDC hdc = paintDC;
    if (hdc == NULL)
        hdc = BeginPaint(hwnd, &ps);
    if (hdc == NULL)
        return FALSE;

    RECT client;
    GetClientRect(hwnd, &client);
    FilterFillRectSolid(hdc, &client, colors.InputBackground);

    RECT button = RectOf(FilterDarkButtonRect(FilterDarkOf(client), GetSystemMetrics(SM_CXVSCROLL)));
    RECT textRect = RectOf(FilterDarkTextRect(FilterDarkOf(client), FilterDarkOf(button)));

    HFONT hFont = (HFONT)SendMessage(hwnd, WM_GETFONT, 0, 0);
    HFONT hOldFont = NULL;
    if (hFont != NULL)
        hOldFont = (HFONT)SelectObject(hdc, hFont);

    wchar_t text[256];
    GetFilterComboText(hwnd, text, _countof(text));

    int oldBkMode = SetBkMode(hdc, TRANSPARENT);
    COLORREF oldTextColor = SetTextColor(hdc, IsWindowEnabled(hwnd) ? colors.InputText : colors.DisabledText);
    DrawTextW(hdc, text, -1, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetTextColor(hdc, oldTextColor);
    SetBkMode(hdc, oldBkMode);
    if (hOldFont != NULL)
        SelectObject(hdc, hOldFont);

    if (button.right > button.left && button.bottom > button.top)
    {
        FilterFillRectSolid(hdc, &button, FILTER_DARK_BUTTON);
        HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
        COLORREF oldColor = SetDCPenColor(hdc, FILTER_DARK_LINE);
        MoveToEx(hdc, button.left, button.top, NULL);
        LineTo(hdc, button.left, button.bottom);
        SetDCPenColor(hdc, oldColor);
        SelectObject(hdc, oldPen);
        FilterDrawDownArrow(hdc, &button, IsWindowEnabled(hwnd) ? colors.InputText : colors.DisabledText);
    }

    FilterDrawRectOutline(hdc, &client, FILTER_DARK_FRAME);

    if (paintDC == NULL)
        EndPaint(hwnd, &ps);
    return TRUE;
}

static BOOL PaintFilterDarkUpDown(HWND hwnd, HDC paintDC)
{
    DarkModeColors colors;
    if (!DarkMode_GetColors(&colors))
        return FALSE;

    PAINTSTRUCT ps;
    HDC hdc = paintDC;
    if (hdc == NULL)
        hdc = BeginPaint(hwnd, &ps);
    if (hdc == NULL)
        return FALSE;

    RECT client;
    GetClientRect(hwnd, &client);
    FilterFillRectSolid(hdc, &client, FILTER_DARK_BUTTON);

    int midY = (client.top + client.bottom) / 2;
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    COLORREF oldColor = SetDCPenColor(hdc, FILTER_DARK_LINE);
    MoveToEx(hdc, client.left, midY, NULL);
    LineTo(hdc, client.right, midY);
    SetDCPenColor(hdc, oldColor);
    SelectObject(hdc, oldPen);

    RECT up = client;
    up.bottom = midY;
    RECT down = client;
    down.top = midY;
    COLORREF arrowColor = IsWindowEnabled(hwnd) ? colors.InputText : colors.DisabledText;
    FilterDrawUpArrow(hdc, &up, arrowColor);
    FilterDrawDownArrow(hdc, &down, arrowColor);
    FilterDrawRectOutline(hdc, &client, FILTER_DARK_FRAME);

    if (paintDC == NULL)
        EndPaint(hwnd, &ps);
    return TRUE;
}

static BOOL GetFilterDateTimeText(HWND hwnd, LPWSTR text, int textLen, BOOL* hasValue)
{
    if (text == NULL || textLen <= 0)
        return FALSE;

    text[0] = 0;
    if (hasValue != NULL)
        *hasValue = FALSE;

    SYSTEMTIME st;
    LRESULT state = DateTime_GetSystemtime(hwnd, &st);
    if (state != GDT_VALID)
        return FALSE;

    if (hasValue != NULL)
        *hasValue = TRUE;

    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    BOOL ok;
    if ((style & DTS_UPDOWN) != 0)
        ok = SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &st, NULL, text, textLen) != 0;
    else
        ok = SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &st, NULL, text, textLen) != 0;
    if (!ok)
        text[0] = 0;
    text[textLen - 1] = 0;
    return ok;
}

static BOOL PaintFilterDarkDateTime(HWND hwnd, HDC paintDC)
{
    DarkModeColors colors;
    if (!DarkMode_GetColors(&colors))
        return FALSE;

    PAINTSTRUCT ps;
    HDC hdc = paintDC;
    if (hdc == NULL)
        hdc = BeginPaint(hwnd, &ps);
    if (hdc == NULL)
        return FALSE;

    RECT client;
    GetClientRect(hwnd, &client);
    FilterFillRectSolid(hdc, &client, colors.InputBackground);

    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    RECT button = RectOf(FilterDarkButtonRect(FilterDarkOf(client), GetSystemMetrics(SM_CXVSCROLL)));
    RECT textRect = RectOf(FilterDarkTextRect(FilterDarkOf(client), FilterDarkOf(button)));

    BOOL hasValue = FALSE;
    if ((style & DTS_SHOWNONE) != 0)
    {
        RECT check = RectOf(FilterDarkCheckRect(FilterDarkOf(client)));
        FilterFillRectSolid(hdc, &check, colors.InputBackground);
        FilterDrawRectOutline(hdc, &check, FILTER_DARK_FRAME);

        wchar_t probe[8];
        GetFilterDateTimeText(hwnd, probe, _countof(probe), &hasValue);
        if (hasValue)
            FilterDrawCheckMark(hdc, &check, IsWindowEnabled(hwnd) ? colors.InputText : colors.DisabledText);
        textRect.left = check.right + 4;
    }

    wchar_t text[128];
    GetFilterDateTimeText(hwnd, text, _countof(text), &hasValue);

    HFONT hFont = (HFONT)SendMessage(hwnd, WM_GETFONT, 0, 0);
    HFONT hOldFont = NULL;
    if (hFont != NULL)
        hOldFont = (HFONT)SelectObject(hdc, hFont);

    int oldBkMode = SetBkMode(hdc, TRANSPARENT);
    COLORREF oldTextColor = SetTextColor(hdc, IsWindowEnabled(hwnd) ? colors.InputText : colors.DisabledText);
    DrawTextW(hdc, text, -1, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetTextColor(hdc, oldTextColor);
    SetBkMode(hdc, oldBkMode);
    if (hOldFont != NULL)
        SelectObject(hdc, hOldFont);

    if (button.right > button.left && button.bottom > button.top)
    {
        FilterFillRectSolid(hdc, &button, FILTER_DARK_BUTTON);
        HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
        COLORREF oldColor = SetDCPenColor(hdc, FILTER_DARK_LINE);
        MoveToEx(hdc, button.left, button.top, NULL);
        LineTo(hdc, button.left, button.bottom);
        if ((style & DTS_UPDOWN) != 0)
        {
            int midY = (button.top + button.bottom) / 2;
            MoveToEx(hdc, button.left, midY, NULL);
            LineTo(hdc, button.right, midY);
        }
        SetDCPenColor(hdc, oldColor);
        SelectObject(hdc, oldPen);

        COLORREF arrowColor = IsWindowEnabled(hwnd) ? colors.InputText : colors.DisabledText;
        if ((style & DTS_UPDOWN) != 0)
        {
            RECT up = button;
            up.bottom = (button.top + button.bottom) / 2;
            RECT down = button;
            down.top = up.bottom;
            FilterDrawUpArrow(hdc, &up, arrowColor);
            FilterDrawDownArrow(hdc, &down, arrowColor);
        }
        else
            FilterDrawDownArrow(hdc, &button, arrowColor);
    }

    FilterDrawRectOutline(hdc, &client, FILTER_DARK_FRAME);

    if (paintDC == NULL)
        EndPaint(hwnd, &ps);
    return TRUE;
}

static void PaintFilterDarkFrame(HWND hwnd)
{
    DarkModeColors colors;
    if (!DarkMode_GetColors(&colors))
        return;

    HDC hdc = GetWindowDC(hwnd);
    if (hdc == NULL)
        return;

    RECT rect;
    GetWindowRect(hwnd, &rect);
    OffsetRect(&rect, -rect.left, -rect.top);
    FilterDrawRectOutline(hdc, &rect, FILTER_DARK_FRAME);
    ReleaseDC(hwnd, hdc);
}

static void SetFilterDateTimeCalendarColors(HWND hwnd, BOOL useDark)
{
    if (hwnd == NULL || !IsWindow(hwnd))
        return;

    DarkModeColors colors;
    DarkMode_GetColors(&colors);
    SendMessage(hwnd, DTM_SETMCCOLOR, MCSC_BACKGROUND, useDark ? colors.DialogBackground : CLR_DEFAULT);
    SendMessage(hwnd, DTM_SETMCCOLOR, MCSC_MONTHBK, useDark ? colors.InputBackground : CLR_DEFAULT);
    SendMessage(hwnd, DTM_SETMCCOLOR, MCSC_TEXT, useDark ? colors.InputText : CLR_DEFAULT);
    SendMessage(hwnd, DTM_SETMCCOLOR, MCSC_TITLEBK, useDark ? FILTER_DARK_BUTTON : CLR_DEFAULT);
    SendMessage(hwnd, DTM_SETMCCOLOR, MCSC_TITLETEXT, useDark ? colors.InputText : CLR_DEFAULT);
    SendMessage(hwnd, DTM_SETMCCOLOR, MCSC_TRAILINGTEXT, useDark ? colors.DisabledText : CLR_DEFAULT);
}

static void ApplyFilterDarkSkin(HWND hwnd, CFilterDarkSkinKind kind)
{
    if (hwnd == NULL || !IsWindow(hwnd))
        return;

    DWORD_PTR data = 0;
    CFilterDarkSkinState* state = NULL;
    if (GetWindowSubclass(hwnd, FilterDarkSkinSubclassProc, FILTER_DARK_SKIN_SUBCLASS_ID, &data))
        state = (CFilterDarkSkinState*)data;
    else
    {
        state = new CFilterDarkSkinState;
        if (state == NULL)
            return;
        state->Style = GetWindowLongPtr(hwnd, GWL_STYLE);
        state->ExStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
        state->Kind = kind;
        if (!SetWindowSubclass(hwnd, FilterDarkSkinSubclassProc, FILTER_DARK_SKIN_SUBCLASS_ID, (DWORD_PTR)state))
        {
            delete state;
            return;
        }
    }

    state->Kind = kind;
    BOOL useDark = DarkMode_ShouldUseDark();
    LONG_PTR style = state->Style;
    LONG_PTR exStyle = state->ExStyle;
    if (useDark && kind != fdskStaticLine)
    {
        style &= ~WS_BORDER;
        exStyle &= ~(WS_EX_CLIENTEDGE | WS_EX_STATICEDGE);
    }

    SetFilterWindowStyle(hwnd, style);
    SetFilterWindowExStyle(hwnd, exStyle);

    if (kind == fdskStaticLine)
        ShowWindow(hwnd, useDark ? SW_HIDE : SW_SHOWNA);

    if (kind != fdskStaticLine)
        SetWindowTheme(hwnd, useDark ? L"" : NULL, NULL);

    if (kind == fdskCombo)
    {
        COMBOBOXINFO cbi = {0};
        cbi.cbSize = sizeof(cbi);
        if (GetComboBoxInfo(hwnd, &cbi) && cbi.hwndList != NULL && IsWindow(cbi.hwndList))
            SetWindowTheme(cbi.hwndList, useDark ? L"DarkMode_Explorer" : NULL, NULL);
    }
    else if (kind == fdskDateTime)
        SetFilterDateTimeCalendarColors(hwnd, useDark);

    RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}

static BOOL PaintFilterCriteriaDialogSectionLines(HWND hDialog, HDC paintDC)
{
    if (!DarkMode_ShouldUseDark())
        return FALSE;

    HDC hdc = paintDC;
    if (hdc == NULL)
        hdc = GetDC(hDialog);
    if (hdc == NULL)
        return FALSE;

    int lineIDs[] = {IDC_STATIC_2, IDC_STATIC_4, IDC_STATIC_6, IDC_STATIC_8};
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    COLORREF oldColor = SetDCPenColor(hdc, FILTER_DARK_SECTION_LINE);
    for (int i = 0; i < _countof(lineIDs); i++)
    {
        RECT rect;
        if (!GetFilterChildRectInDialog(hDialog, lineIDs[i], &rect))
            continue;

        int y = FilterDarkLineY(FilterDarkOf(rect));
        MoveToEx(hdc, rect.left, y, NULL);
        LineTo(hdc, rect.right, y);
    }
    SetDCPenColor(hdc, oldColor);
    SelectObject(hdc, oldPen);

    if (paintDC == NULL)
        ReleaseDC(hDialog, hdc);
    return TRUE;
}

static void ApplyFilterCriteriaDialogTheme(HWND hDialog)
{
    if (hDialog == NULL || !IsWindow(hDialog))
        return;

    DarkMode_ApplyTitleBar(hDialog);
    DarkMode_ApplyListTreeThemeRecursive(hDialog);

    int lineIDs[] = {IDC_STATIC_2, IDC_STATIC_4, IDC_STATIC_6, IDC_STATIC_8};
    for (int i = 0; i < _countof(lineIDs); i++)
        ApplyFilterDarkSkin(GetDlgItem(hDialog, lineIDs[i]), fdskStaticLine);

    int editIDs[] = {IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMAX_VALUE, IDC_FFA_TIMEDURING_VALUE};
    for (int i = 0; i < _countof(editIDs); i++)
        ApplyFilterDarkSkin(GetDlgItem(hDialog, editIDs[i]), fdskEdit);

    int upDownIDs[] = {IDC_FFA_SIZEMIN_UPDOWN, IDC_FFA_SIZEMAX_UPDOWN, IDC_FFA_TIMEDURING_UPDOWN};
    for (int i = 0; i < _countof(upDownIDs); i++)
        ApplyFilterDarkSkin(GetDlgItem(hDialog, upDownIDs[i]), fdskUpDown);

    int comboIDs[] = {IDC_FFA_SIZEMIN_UNITS, IDC_FFA_SIZEMAX_UNITS, IDC_FFA_TIMEDURING_UNITS};
    for (int i = 0; i < _countof(comboIDs); i++)
        ApplyFilterDarkSkin(GetDlgItem(hDialog, comboIDs[i]), fdskCombo);

    int dateTimeIDs[] = {IDC_FFA_FROM_DATE, IDC_FFA_FROM_TIME, IDC_FFA_TO_DATE, IDC_FFA_TO_TIME};
    for (int i = 0; i < _countof(dateTimeIDs); i++)
        ApplyFilterDarkSkin(GetDlgItem(hDialog, dateTimeIDs[i]), fdskDateTime);

    InvalidateRect(hDialog, NULL, TRUE);
    RedrawWindow(hDialog, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}

static void RedrawFilterCriteriaDialogSkin(HWND hDialog)
{
    if (hDialog == NULL || !DarkMode_ShouldUseDark())
        return;

    int controlIDs[] = {
        IDC_STATIC_2, IDC_STATIC_4, IDC_STATIC_6, IDC_STATIC_8,
        IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMAX_VALUE, IDC_FFA_TIMEDURING_VALUE,
        IDC_FFA_SIZEMIN_UPDOWN, IDC_FFA_SIZEMAX_UPDOWN, IDC_FFA_TIMEDURING_UPDOWN,
        IDC_FFA_SIZEMIN_UNITS, IDC_FFA_SIZEMAX_UNITS, IDC_FFA_TIMEDURING_UNITS,
        IDC_FFA_FROM_DATE, IDC_FFA_FROM_TIME, IDC_FFA_TO_DATE, IDC_FFA_TO_TIME};

    for (int i = 0; i < _countof(controlIDs); i++)
    {
        HWND hCtrl = GetDlgItem(hDialog, controlIDs[i]);
        if (hCtrl != NULL && IsWindow(hCtrl))
            RedrawWindow(hCtrl, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
    }
}

static LRESULT CALLBACK FilterDarkSkinSubclassProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    CFilterDarkSkinState* state = (CFilterDarkSkinState*)dwRefData;
    CFilterDarkSkinKind kind = state != NULL ? state->Kind : fdskEdit;

    switch (uMsg)
    {
    case WM_NCPAINT:
    {
        if (DarkMode_ShouldUseDark() && kind != fdskStaticLine)
        {
            if (kind == fdskEdit)
                PaintFilterDarkEditFrame(hwnd);
            else
                PaintFilterDarkFrame(hwnd);
            return 0;
        }
        break;
    }

    case WM_PAINT:
    {
        if (DarkMode_ShouldUseDark())
        {
            switch (kind)
            {
            case fdskStaticLine:
                if (PaintFilterDarkStaticLine(hwnd, NULL))
                    return 0;
                break;

            case fdskCombo:
                if (PaintFilterDarkCombo(hwnd, NULL))
                    return 0;
                break;

            case fdskUpDown:
                if (PaintFilterDarkUpDown(hwnd, NULL))
                    return 0;
                break;

            case fdskDateTime:
                if (PaintFilterDarkDateTime(hwnd, NULL))
                    return 0;
                break;

            case fdskEdit:
            {
                LRESULT ret = DefSubclassProc(hwnd, uMsg, wParam, lParam);
                PaintFilterDarkEditFrame(hwnd);
                return ret;
            }
            }
        }
        break;
    }

    case WM_PRINTCLIENT:
    {
        if (DarkMode_ShouldUseDark())
        {
            switch (kind)
            {
            case fdskStaticLine:
                if (PaintFilterDarkStaticLine(hwnd, (HDC)wParam))
                    return 0;
                break;

            case fdskCombo:
                if (PaintFilterDarkCombo(hwnd, (HDC)wParam))
                    return 0;
                break;

            case fdskUpDown:
                if (PaintFilterDarkUpDown(hwnd, (HDC)wParam))
                    return 0;
                break;

            case fdskDateTime:
                if (PaintFilterDarkDateTime(hwnd, (HDC)wParam))
                    return 0;
                break;

            default:
                break;
            }
        }
        break;
    }

    case WM_ERASEBKGND:
    {
        DarkModeColors colors;
        if (DarkMode_GetColors(&colors))
        {
            RECT client;
            GetClientRect(hwnd, &client);
            FilterFillRectSolid((HDC)wParam, &client, kind == fdskStaticLine ? colors.DialogBackground : colors.InputBackground);
            return TRUE;
        }
        break;
    }

    case WM_CTLCOLORLISTBOX:
    {
        HBRUSH hBrush = DarkMode_GetDialogCtlColorBrush(uMsg, (HDC)wParam, (HWND)lParam);
        if (hBrush != NULL)
            return (LRESULT)hBrush;
        break;
    }

    case WM_ENABLE:
    case WM_SETTEXT:
    case WM_SIZE:
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
    case CB_SETCURSEL:
    case CB_ADDSTRING:
    case CB_DELETESTRING:
    case CB_RESETCONTENT:
    case DTM_SETSYSTEMTIME:
    {
        LRESULT ret = DefSubclassProc(hwnd, uMsg, wParam, lParam);
        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
        return ret;
    }

    case WM_NCDESTROY:
    {
        RemoveWindowSubclass(hwnd, FilterDarkSkinSubclassProc, uIdSubclass);
        delete state;
        break;
    }
    }

    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

//****************************************************************************
//
// CFilterCriteria
//
// Reset, PrepareForTest, Test and the description are SalFilterCriteria's (common/FilterCriteria.h)

std::wstring CFilterCriteria::GetAdvancedDescription(BOOL& dirty)
{
    SalFilterCriteriaTexts texts;
    texts.options = LoadStrW(IDS_FFA_OPTIONS);
    texts.attributes = LoadStrW(IDS_FFA_ATTRIBUTES);
    texts.size = LoadStrW(IDS_FFA_SIZE);
    texts.date = LoadStrW(IDS_FFA_DATE);
    texts.time = LoadStrW(IDS_FFA_TIME);
    texts.none = LoadStrW(IDS_FFA_NONE);
    return Description(texts, dirty);
}

BOOL CFilterCriteria::Save(HKEY hKey)
{
    // space optimization in the Registry: we store only "non-default values"; before saving, it is
    // necessary to clear the key where we will store the data (the values in common/FilterCriteria.h,
    // the Qt frontend's too)
    if (gRegistry != NULL)
        SaveTo(*gRegistry, hKey);
    return TRUE;
}

BOOL CFilterCriteria::Load(HKEY hKey)
{
    if (gRegistry != NULL)
        LoadFrom(*gRegistry, hKey);
    NeedPrepare = TRUE;
    return TRUE;
}

//****************************************************************************
//
// CFilterCriteriaDialog
//

CFilterCriteriaDialog::CFilterCriteriaDialog(HWND hParent, CFilterCriteria* data, BOOL enableDirectory)
    : CCommonDialog(HLanguage, IDD_FINDADVANCED, IDD_FINDADVANCED, hParent)
{
    Draft = *data;
    OriginalData = data;
    Data = &Draft;
    EnableDirectory = enableDirectory;
}

BOOL QuadWordEditLineTransfer(CTransferInfo* ti, int ctrlID, CQuadWord& value)
{
    BOOL ret = TRUE;
    HWND HWindow;
    wchar_t buff[50];
    if (ti->GetControl(HWindow, ctrlID))
    {
        switch (ti->Type)
        {
        case ttDataToWindow:
        {
            SendMessage(HWindow, EM_LIMITTEXT, 21, 0);
            SendMessage(HWindow, WM_SETTEXT, 0, (LPARAM)_ui64tow(value.Value, buff, 10));
            break;
        }

        case ttDataFromWindow:
        {
            SendMessage(HWindow, WM_GETTEXT, 22, (LPARAM)buff);
            value.Value = _wcstoui64(buff, NULL, 10);
            break;
        }
        }
    }
    return ret;
}

BOOL AttributeCheckBox(CTransferInfo* ti, int ctrlID, DWORD attribute, DWORD* attrMask, DWORD* attrValue)
{
    BOOL ret = TRUE;
    HWND HWindow;
    if (ti->GetControl(HWindow, ctrlID))
    {
        switch (ti->Type)
        {
        case ttDataToWindow:
        {
            int value = 2; // indeterminate state
            if (((*attrMask) & attribute) != 0)
            {
                if (((*attrValue) & attribute) != 0)
                    value = 1; // checked
                else
                    value = 0; // unchecked
            }
            SendMessage(HWindow, BM_SETCHECK, value, 0);
            break;
        }

        case ttDataFromWindow:
        {
            int value = (int)SendMessage(HWindow, BM_GETCHECK, 0, 0);
            if (value == 2)
            {
                *attrMask &= ~attribute;
                *attrValue &= ~attribute; // just for the form
            }
            else
            {
                *attrMask |= attribute;
                if (value == 1)
                    *attrValue |= attribute;
                else
                    *attrValue &= ~attribute;
            }

            break;
        }
        }
    }
    return ret;
}

void CFilterCriteriaDialog::FillUnits(int editID, int comboID, int* units, BOOL appendSizes)
{
    HWND hEdit = GetDlgItem(HWindow, editID);
    HWND hCombo = GetDlgItem(HWindow, comboID);

    // extract the control value from the edit line
    wchar_t buff[100];
    wchar_t buff2[100];
    SendMessageW(hEdit, WM_GETTEXT, 22, (LPARAM)buff);
    buff[21] = 0;
    CQuadWord editValue;
    editValue.Value = StrToUInt64W(buff, (int)wcslen(buff));

    BOOL dirty = FALSE; // if we keep it clean
    SendMessage(hCombo, WM_SETREDRAW, FALSE, 0);
    int curSel = (int)SendMessage(hCombo, CB_GETCURSEL, 0, 0);

    int origCount = (int)SendMessage(hCombo, CB_GETCOUNT, 0, 0);

    int i;
    for (i = 0; units[i] != -1; i++)
    {
        ExpandPluralStringW(buff, 100, LoadStrW(units[i]), 1, &editValue);

        if (curSel >= 0 && !dirty && i == curSel)
        {
            SendMessageW(hCombo, CB_GETLBTEXT, i, (LPARAM)buff2);
            if (wcscmp(buff, buff2) != 0)
                dirty = TRUE;
        }

        SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)buff);
    }

    for (i = 0; i < origCount; i++)
        SendMessage(hCombo, CB_DELETESTRING, 0, 0);

    if (appendSizes)
    {
        int sizes[] = {IDS_SIZE_KB, IDS_SIZE_MB, IDS_SIZE_GB, IDS_SIZE_TB, IDS_SIZE_PB, IDS_SIZE_EB, 0};
        for (i = 0; sizes[i] != 0; i++)
            SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM)LoadStrW(sizes[i]));
    }

    SendMessage(hCombo, CB_SETCURSEL, curSel, 0);
    SendMessage(hCombo, WM_SETREDRAW, TRUE, 0);
    if (dirty)
        InvalidateRect(hCombo, NULL, FALSE);
}

void CFilterCriteriaDialog::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CFilterCriteriaDialog::Transfer()");

    // Attributes
    AttributeCheckBox(&ti, IDC_FFA_ATTRARCHIVE, FILE_ATTRIBUTE_ARCHIVE, &Data->AttributesMask, &Data->AttributesValue);
    AttributeCheckBox(&ti, IDC_FFA_ATTRREADONLY, FILE_ATTRIBUTE_READONLY, &Data->AttributesMask, &Data->AttributesValue);
    AttributeCheckBox(&ti, IDC_FFA_ATTRHIDDEN, FILE_ATTRIBUTE_HIDDEN, &Data->AttributesMask, &Data->AttributesValue);
    AttributeCheckBox(&ti, IDC_FFA_ATTRSYSTEM, FILE_ATTRIBUTE_SYSTEM, &Data->AttributesMask, &Data->AttributesValue);
    AttributeCheckBox(&ti, IDC_FFA_ATTRCOMPRESSED, FILE_ATTRIBUTE_COMPRESSED, &Data->AttributesMask, &Data->AttributesValue);
    AttributeCheckBox(&ti, IDC_FFA_ATTRENCRYPTED, FILE_ATTRIBUTE_ENCRYPTED, &Data->AttributesMask, &Data->AttributesValue);
    AttributeCheckBox(&ti, IDC_FFA_ATTRDIRECTORY, FILE_ATTRIBUTE_DIRECTORY, &Data->AttributesMask, &Data->AttributesValue);

    // Size Min/Max
    ti.CheckBox(IDC_FFA_SIZEMIN, Data->UseMinSize);
    QuadWordEditLineTransfer(&ti, IDC_FFA_SIZEMIN_VALUE, Data->MinSize);
    if (ti.Type == ttDataToWindow)
        SendDlgItemMessage(HWindow, IDC_FFA_SIZEMIN_UNITS, CB_SETCURSEL, (WPARAM)Data->MinSizeUnits, 0);
    else
        Data->MinSizeUnits = (CFilterCriteriaSizeUnitsEnum)SendDlgItemMessage(HWindow, IDC_FFA_SIZEMIN_UNITS, CB_GETCURSEL, 0, 0);
    ti.CheckBox(IDC_FFA_SIZEMAX, Data->UseMaxSize);
    QuadWordEditLineTransfer(&ti, IDC_FFA_SIZEMAX_VALUE, Data->MaxSize);
    if (ti.Type == ttDataToWindow)
        SendDlgItemMessage(HWindow, IDC_FFA_SIZEMAX_UNITS, CB_SETCURSEL, (WPARAM)Data->MaxSizeUnits, 0);
    else
        Data->MaxSizeUnits = (CFilterCriteriaSizeUnitsEnum)SendDlgItemMessage(HWindow, IDC_FFA_SIZEMAX_UNITS, CB_GETCURSEL, 0, 0);

    // Date & Time
    int mode = Data->TimeMode;
    ti.RadioButton(IDC_FFA_TIMEIGNORE, fctmIgnore, mode);
    ti.RadioButton(IDC_FFA_TIMEDURING, fctmDuring, mode);
    ti.RadioButton(IDC_FFA_TIMEFROMTO, fctmFromTo, mode);
    Data->TimeMode = (CFilterCriteriaTimeModeEnum)mode;

    QuadWordEditLineTransfer(&ti, IDC_FFA_TIMEDURING_VALUE, Data->DuringTime);
    if (ti.Type == ttDataToWindow)
        SendDlgItemMessage(HWindow, IDC_FFA_TIMEDURING_UNITS, CB_SETCURSEL, (WPARAM)Data->DuringTimeUnits, 0);
    else
        Data->DuringTimeUnits = (CFilterCriteriaTimeUnitsEnum)SendDlgItemMessage(HWindow, IDC_FFA_TIMEDURING_UNITS, CB_GETCURSEL, 0, 0);

    if (ti.Type == ttDataToWindow)
    {
        SYSTEMTIME st;
        SalFileTimeToSystemTime((FILETIME*)&Data->From, &st);
        DateTime_SetSystemtime(GetDlgItem(HWindow, IDC_FFA_FROM_DATE),
                               Data->UseFromDate ? GDT_VALID : GDT_NONE, &st);
        DateTime_SetSystemtime(GetDlgItem(HWindow, IDC_FFA_FROM_TIME),
                               Data->UseFromTime ? GDT_VALID : GDT_NONE, &st);
        SalFileTimeToSystemTime((FILETIME*)&Data->To, &st);
        DateTime_SetSystemtime(GetDlgItem(HWindow, IDC_FFA_TO_DATE),
                               Data->UseToDate ? GDT_VALID : GDT_NONE, &st);
        DateTime_SetSystemtime(GetDlgItem(HWindow, IDC_FFA_TO_TIME),
                               Data->UseToTime ? GDT_VALID : GDT_NONE, &st);
    }
    else
    {
        SYSTEMTIME st;
        SYSTEMTIME st2;

        Data->UseFromDate = DateTime_GetSystemtime(GetDlgItem(HWindow, IDC_FFA_FROM_DATE), &st) == GDT_VALID;
        Data->UseFromTime = DateTime_GetSystemtime(GetDlgItem(HWindow, IDC_FFA_FROM_TIME), &st2) == GDT_VALID;
        if (Data->UseFromTime)
        {
            st.wHour = st2.wHour;
            st.wMinute = st2.wMinute;
            st.wSecond = st2.wSecond;
        }
        else
        {
            st.wHour = 0;
            st.wMinute = 0;
            st.wSecond = 0;
        }
        st.wMilliseconds = 0;
        if (!SalSystemTimeToFileTime(&st, (FILETIME*)&Data->From))
            Data->From = (unsigned __int64)0; // error for validation

        Data->UseToDate = DateTime_GetSystemtime(GetDlgItem(HWindow, IDC_FFA_TO_DATE), &st) == GDT_VALID;
        Data->UseToTime = DateTime_GetSystemtime(GetDlgItem(HWindow, IDC_FFA_TO_TIME), &st2) == GDT_VALID;
        if (Data->UseToTime)
        {
            st.wHour = st2.wHour;
            st.wMinute = st2.wMinute;
            st.wSecond = st2.wSecond;
        }
        else
        {
            st.wHour = 0;
            st.wMinute = 0;
            st.wSecond = 0;
        }
        st.wMilliseconds = 0;
        if (!SalSystemTimeToFileTime(&st, (FILETIME*)&Data->To))
            Data->To = (unsigned __int64)0; // error for validation
    }

    if (ti.Type == ttDataToWindow)
        EnableControls();
    else
    {
        Data->NeedPrepare = TRUE;
        // Validate temporarily redirects Data to its own copy. Only the actual
        // accepted transfer may commit this dialog's draft to the caller.
        if (Data == &Draft && ti.IsGood())
            *OriginalData = Draft;
    }
}

void CFilterCriteriaDialog::Validate(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CFilterCriteriaDialog::Validate()");

    // we store a pointer to the data
    CFilterCriteria* oldData = Data;
    // and we switch to a temporary copy
    CFilterCriteria data = *Data;
    Data = &data;

    TransferData(ttDataFromWindow);

    // Size Min/Max

    if (ti.IsGood() && Data->UseMinSize)
    {
        // the value converted to bytes must fit into unsigned __int64
        CQuadWord limit;
        MaxSizeForUnits(&limit, Data->MinSizeUnits);
        if (Data->MinSize > limit)
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_SIZE_LIMIT_16EB));
            ti.ErrorOn(IDC_FFA_SIZEMIN_VALUE);
        }
    }

    if (ti.IsGood() && Data->UseMaxSize)
    {
        // the value converted to bytes must fit into unsigned __int64
        CQuadWord limit;
        MaxSizeForUnits(&limit, Data->MaxSizeUnits);
        if (Data->MaxSize > limit)
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_SIZE_LIMIT_16EB));
            ti.ErrorOn(IDC_FFA_SIZEMAX_VALUE);
        }
    }

    if (ti.IsGood() && Data->UseMinSize && Data->UseMaxSize)
    {
        // if the user sets both limits, the maximum must not be lower than the minimum
        CQuadWord minSizeBytes;
        CQuadWord maxSizeBytes;
        SizeToBytes(&minSizeBytes, &Data->MinSize, Data->MinSizeUnits);
        SizeToBytes(&maxSizeBytes, &Data->MaxSize, Data->MaxSizeUnits);
        if (maxSizeBytes < minSizeBytes)
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_SIZE_MAX_MIN));
            ti.ErrorOn(IDC_FFA_SIZEMAX_VALUE);
        }
    }

    if (Data->TimeMode == fctmDuring)
    {
        // the value must be at least 1
        if (ti.IsGood() && Data->DuringTime.Value < 1)
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_TIME_MIN));
            ti.ErrorOn(IDC_FFA_TIMEDURING_VALUE);
        }

        if (ti.IsGood())
        {
            // the value must not exceed the defined limit
            unsigned __int64 limit;
            MaxTimeForUnits(&limit, Data->DuringTimeUnits);
            if (Data->DuringTime.Value > limit)
            {
                gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_TIME_MAX));
                ti.ErrorOn(IDC_FFA_TIMEDURING_VALUE);
            }
        }

        if (ti.IsGood())
        {
            // verify that in PrepareForTest the time was successfully converted to an existing date
            Data->PrepareForTest();
            if (!Data->UseMinTime)
            {
                gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_INVALIDDATE));
                ti.ErrorOn(IDC_FFA_TIMEDURING_VALUE);
            }
        }
    }

    if (Data->TimeMode == fctmFromTo)
    {
        // FROM
        if (ti.IsGood() && !Data->UseFromDate && !Data->UseToDate)
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_SPECIFY_DATE));
            ti.ErrorOn(IDC_FFA_FROM_DATE);
        }

        if (ti.IsGood() && Data->UseFromTime && Data->From == (unsigned __int64)0)
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_INVALIDDATE));
            ti.ErrorOn(IDC_FFA_FROM_DATE);
        }

        // TO
        if (ti.IsGood() && Data->UseToTime && Data->To == (unsigned __int64)0)
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_INVALIDDATE));
            ti.ErrorOn(IDC_FFA_TO_DATE);
        }

        if (ti.IsGood() && Data->UseFromDate && Data->UseToDate)
        {
            Data->PrepareForTest();
            if (Data->MinTime > Data->MaxTime)
            {
                gPrompter->ShowError(LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_TIME_MAX_MIN));
                ti.ErrorOn(IDC_FFA_TO_DATE);
            }
        }
    }

    // return to the original date
    Data = oldData;
}

void CFilterCriteriaDialog::EnableControls()
{
    CALL_STACK_MESSAGE1("CFilterCriteriaDialog::EnableControls()");
    BOOL checked;
    HWND hFocus = GetFocus();

    BOOL minOrMax = FALSE;

    // Size Min
    checked = IsDlgButtonChecked(HWindow, IDC_FFA_SIZEMIN) == BST_CHECKED;
    minOrMax |= checked;
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_SIZEMIN_VALUE), checked);
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_SIZEMIN_UPDOWN), checked);
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_SIZEMIN_UNITS), checked);

    // Size Max
    checked = IsDlgButtonChecked(HWindow, IDC_FFA_SIZEMAX) == BST_CHECKED;
    minOrMax |= checked;
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_SIZEMAX_VALUE), checked);
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_SIZEMAX_UPDOWN), checked);
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_SIZEMAX_UNITS), checked);

    if (minOrMax)
        CheckDlgButton(HWindow, IDC_FFA_ATTRDIRECTORY, BST_INDETERMINATE);
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_ATTRDIRECTORY), EnableDirectory && !minOrMax);

    // Time mode (Ignore/During/FromTo)
    CFilterCriteriaTimeModeEnum timeMode = fctmIgnore;
    if (IsDlgButtonChecked(HWindow, IDC_FFA_TIMEDURING) == BST_CHECKED)
        timeMode = fctmDuring;
    if (IsDlgButtonChecked(HWindow, IDC_FFA_TIMEFROMTO) == BST_CHECKED)
        timeMode = fctmFromTo;

    // mode During
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_TIMEDURING_VALUE), timeMode == fctmDuring);
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_TIMEDURING_UPDOWN), timeMode == fctmDuring);
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_TIMEDURING_UNITS), timeMode == fctmDuring);

    // mode From To
    SYSTEMTIME st;
    // from
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_FROM_DATE), timeMode == fctmFromTo);
    BOOL enabledFrom = (timeMode == fctmFromTo) &&
                       DateTime_GetSystemtime(GetDlgItem(HWindow, IDC_FFA_FROM_DATE), &st) == GDT_VALID;
    if (timeMode == fctmFromTo && !enabledFrom)
    {
        DateTime_GetSystemtime(GetDlgItem(HWindow, IDC_FFA_FROM_TIME), &st);
        DateTime_SetSystemtime(GetDlgItem(HWindow, IDC_FFA_FROM_TIME), GDT_NONE, &st);
    }
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_FROM_TIME), enabledFrom);

    // to
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_TO_DATE), timeMode == fctmFromTo);
    BOOL enabledTo = (timeMode == fctmFromTo) &&
                     DateTime_GetSystemtime(GetDlgItem(HWindow, IDC_FFA_TO_DATE), &st) == GDT_VALID;
    if (timeMode == fctmFromTo && !enabledTo)
    {
        DateTime_GetSystemtime(GetDlgItem(HWindow, IDC_FFA_TO_TIME), &st);
        DateTime_SetSystemtime(GetDlgItem(HWindow, IDC_FFA_TO_TIME), GDT_NONE, &st);
    }
    EnableWindow(GetDlgItem(HWindow, IDC_FFA_TO_TIME), enabledTo);

    // if the user pressed the Reset button via hot key, it could
    // disable the control that currently has focus; we handle it
    if (hFocus != NULL && !IsWindowEnabled(hFocus))
        SendMessage(HWindow, WM_NEXTDLGCTL, (WPARAM)GetDlgItem(HWindow, IDC_FFA_SIZEMIN), TRUE);

    RedrawFilterCriteriaDialogSkin(HWindow);
}

INT_PTR
CFilterCriteriaDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CFilterCriteriaDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    if (uMsg == WM_DESTROY && NamedDialogActions) { NamedDialogActions->Close(); NamedDialogActions.reset(); }
    if (uMsg == WM_COMMAND && NamedDialogActions && NamedDialogForward != LOWORD(wParam) && NamedDialogActions->Route(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_PAINT:
    {
        INT_PTR ret = CCommonDialog::DialogProc(uMsg, wParam, lParam);
        PaintFilterCriteriaDialogSectionLines(HWindow, NULL);
        return ret;
    }

    case WM_PRINTCLIENT:
    {
        INT_PTR ret = CCommonDialog::DialogProc(uMsg, wParam, lParam);
        PaintFilterCriteriaDialogSectionLines(HWindow, (HDC)wParam);
        return ret;
    }

    case WM_INITDIALOG:
    {
        // attach the UpDown control to the edit line
        int resID[] = {IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMAX_VALUE, IDC_FFA_TIMEDURING_VALUE, -1};
        int upDownID[] = {IDC_FFA_SIZEMIN_UPDOWN, IDC_FFA_SIZEMAX_UPDOWN, IDC_FFA_TIMEDURING_UPDOWN};
        int i;
        for (i = 0; resID[i] != -1; i++)
        {
            HWND hEdit = GetDlgItem(HWindow, resID[i]);
            HWND hWnd = CreateUpDownControl(WS_VISIBLE | WS_CHILD | WS_BORDER | UDS_SETBUDDYINT |
                                                UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS,
                                            0, 0, 0, 0, HWindow, upDownID[i], HInstance,
                                            hEdit, 10000, i == 2 ? 1 : 0, 0);
            // move the UpDown control in the z-order right after the edit line, otherwise
            // on a slow machine the dialog display looked odd
            // (the UpDown was drawn after all the other controls)
            SetWindowPos(hWnd, hEdit, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        }
        if (!EnableDirectory)
            EnableWindow(GetDlgItem(HWindow, IDC_FFA_ATTRDIRECTORY), FALSE);

        ApplyFilterCriteriaDialogTheme(HWindow);
        if (!sally::commands::InitializeFindDialogActions(HWindow, L"core.find.criteria", NamedDialogActions, NamedDialogForward)) EndDialog(HWindow, IDCANCEL);
        break;
    }

    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORLISTBOX:
    {
        HBRUSH hBrush = DarkMode_GetDialogCtlColorBrush(uMsg, (HDC)wParam, (HWND)lParam);
        if (hBrush != NULL)
            return (INT_PTR)hBrush;
        break;
    }

    case WM_COMMAND:
    {
        // a change on some combo box
        if (HIWORD(wParam) == BN_CLICKED || HIWORD(wParam) == CBN_SELCHANGE)
            EnableControls();

        // a change in controlling edit line
        if (HIWORD(wParam) == EN_UPDATE)
        {
            int sizeUnits[] = {IDS_FFA_BYTES,
                               -1};

            int timeUnits[] = {IDS_FFA_SECONDS,
                               IDS_FFA_MINUTES,
                               IDS_FFA_HOURS,
                               IDS_FFA_DAYS,
                               IDS_FFA_WEEKS,
                               IDS_FFA_MONTHS,
                               IDS_FFA_YEARS,
                               -1};

            if (LOWORD(wParam) == IDC_FFA_SIZEMIN_VALUE)
            {
                // size min
                FillUnits(IDC_FFA_SIZEMIN_VALUE, IDC_FFA_SIZEMIN_UNITS, sizeUnits, TRUE);
            }
            if (LOWORD(wParam) == IDC_FFA_SIZEMAX_VALUE)
            {
                // size max
                FillUnits(IDC_FFA_SIZEMAX_VALUE, IDC_FFA_SIZEMAX_UNITS, sizeUnits, TRUE);
            }
            if (LOWORD(wParam) == IDC_FFA_TIMEDURING_VALUE)
            {
                // date during
                FillUnits(IDC_FFA_TIMEDURING_VALUE, IDC_FFA_TIMEDURING_UNITS, timeUnits, FALSE);
            }
        }

        if (LOWORD(wParam) == IDC_FFA_DEFAULTVALS)
        {
            Data->Reset();
            TransferData(ttDataToWindow);
            return 0;
        }
        break;
    }

    case WM_NOTIFY:
    {
        LPNMHDR nmh = (LPNMHDR)lParam;
        if (nmh->code == DTN_DATETIMECHANGE)
            EnableControls();
        break;
    }

    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
    {
        ApplyFilterCriteriaDialogTheme(HWindow);
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}
