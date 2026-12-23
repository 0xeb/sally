// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

namespace sally::ui
{
inline bool ExcludeClientFromWindowDC(HDC dc, const RECT& window, const RECT& clientOnScreen)
{
    return ExcludeClipRect(dc, clientOnScreen.left - window.left, clientOnScreen.top - window.top,
                          clientOnScreen.right - window.left, clientOnScreen.bottom - window.top) != ERROR;
}
}
