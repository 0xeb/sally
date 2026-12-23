// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

COLORREF ResolvePanelColor(int colorIndex, DWORD storedColor, bool darkMode, bool customScheme);

void ResolvePanelPalette(const DWORD* stored, DWORD* effective, bool darkMode, bool customScheme);

COLORREF ResolveHighlightTextColor(COLORREF foreground, COLORREF background, bool darkMode);
