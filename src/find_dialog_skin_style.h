// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

inline LONG_PTR MergeFindSkinStyle(LONG_PTR skinStyle, LONG_PTR currentStyle)
{
    const LONG_PTR dialogOwned = WS_VISIBLE | WS_DISABLED;
    return (skinStyle & ~dialogOwned) | (currentStyle & dialogOwned);
}
