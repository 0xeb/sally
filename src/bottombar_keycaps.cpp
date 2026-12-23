// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SALLY_BOTTOMBAR_KEYCAPS_STANDALONE
#include "precomp.h"
#endif

#include "bottombar_keycaps.h"
#include "common/ui/BottomBarSpec.h"

#include <stdio.h>

namespace
{
const int LEGACY_CAP_CX = 17;
const int LEGACY_CAP_CY = 13;
}

SIZE CalcBottomBarKeyCapSize(HDC hDC, HFONT hFont)
{
    SIZE size;
    size.cx = LEGACY_CAP_CX;
    size.cy = LEGACY_CAP_CY;
    if (hDC == NULL)
        return size;
    static_assert(LEGACY_CAP_CX == 17 && LEGACY_CAP_CY == 13, "common/ui/BottomBarSpec.h's minimum");

    HFONT hOldFont = hFont != NULL ? (HFONT)SelectObject(hDC, hFont) : NULL;
    RECT r = {0, 0, 0, 0};
    DrawTextW(hDC, L"F12", 3, &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    if (hOldFont != NULL)
        SelectObject(hDC, hOldFont);

    const BottomBarCapSize cap = BottomBarKeyCapSize(r.right - r.left, r.bottom - r.top);
    size.cx = cap.cx;
    size.cy = cap.cy;
    return size;
}

void DrawBottomBarKeyCap(HDC hDC, const RECT* rect, const wchar_t* keyText,
                         COLORREF fill, COLORREF textColor, COLORREF outline)
{
    if (hDC == NULL || rect == NULL || keyText == NULL)
        return;

    HBRUSH hBrush = CreateSolidBrush(fill);
    if (hBrush != NULL)
    {
        FillRect(hDC, rect, hBrush);
        DeleteObject(hBrush);
    }
    HBRUSH hOutline = CreateSolidBrush(outline);
    if (hOutline != NULL)
    {
        FrameRect(hDC, rect, hOutline);
        DeleteObject(hOutline);
    }

    const int oldBkMode = SetBkMode(hDC, TRANSPARENT);
    const COLORREF oldText = SetTextColor(hDC, textColor);
    RECT textRect = *rect;
    DrawTextW(hDC, keyText, -1, &textRect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);
    SetTextColor(hDC, oldText);
    SetBkMode(hDC, oldBkMode);
}
