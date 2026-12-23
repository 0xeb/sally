// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

SIZE CalcBottomBarKeyCapSize(HDC hDC, HFONT hFont);

void DrawBottomBarKeyCap(HDC hDC, const RECT* rect, const wchar_t* keyText,
                         COLORREF fill, COLORREF textColor, COLORREF outline);
