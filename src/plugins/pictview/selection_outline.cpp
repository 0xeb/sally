// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "selection_outline.h"

namespace pictview
{

namespace
{

constexpr WORD HatchRows[8] = {0x000F, 0x001E, 0x003C, 0x0078, 0x00F0, 0x00E1, 0x00C3, 0x0087};

}

void DrawSelectionOutline(HDC dc, const RECT& rect, int phase)
{
    if (dc == nullptr || rect.right <= rect.left || rect.bottom <= rect.top)
        return;

    HBITMAP hatch = CreateBitmap(8, 8, 1, 1, HatchRows);
    if (hatch == nullptr)
        return;
    HBRUSH brush = CreatePatternBrush(hatch);
    if (brush == nullptr)
    {
        DeleteObject(hatch);
        return;
    }

    const COLORREF oldText = SetTextColor(dc, RGB(0, 0, 0));
    const COLORREF oldBack = SetBkColor(dc, RGB(255, 255, 255));

    POINT viewportOrigin = {};
    GetViewportOrgEx(dc, &viewportOrigin);
    const int step = ((phase % SelectionOutlinePhaseCount) + SelectionOutlinePhaseCount) % SelectionOutlinePhaseCount;
    POINT oldOrigin = {};
    SetBrushOrgEx(dc, (viewportOrigin.x + step) & 7, viewportOrigin.y & 7, &oldOrigin);

    FrameRect(dc, &rect, brush);

    SetBrushOrgEx(dc, oldOrigin.x, oldOrigin.y, nullptr);
    SetBkColor(dc, oldBack);
    SetTextColor(dc, oldText);
    DeleteObject(brush);
    DeleteObject(hatch);
}

}
