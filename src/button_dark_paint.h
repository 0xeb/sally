// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <windows.h>

// Shared native painting used by the core and plugin theme adapters.
struct ButtonDarkColors
{
    COLORREF DialogBackground;
    COLORREF DialogText;
    COLORREF DisabledText;
    COLORREF Border;
};

BOOL ButtonDarkIsCheckOrRadioStyle(LONG_PTR style);
BOOL ButtonDarkPaintGroupBox(HWND window, HDC dc, const ButtonDarkColors& colors);
BOOL ButtonDarkPaintCheckRadio(HWND window, HDC dc, const ButtonDarkColors& colors, BOOL hot);
