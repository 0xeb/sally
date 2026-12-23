// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

namespace sally::registry
{

LONG QueryValueForEarlyStartupW(HKEY key, const wchar_t* valueName, DWORD* type,
                                BYTE* data, DWORD* dataBytes);

}
