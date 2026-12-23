// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

struct ComboDarkColors
{
    COLORREF InputText;
    COLORREF DisabledText;
    COLORREF Highlight;
    COLORREF HighlightText;
};

BOOL ComboDarkGetEditChildRect(HWND combo, RECT* editRectInParent);

void ComboDarkDrawSelectedItem(HWND combo, HDC dc, const RECT& client, const RECT& dropButton,
                               const ComboDarkColors& colors);
