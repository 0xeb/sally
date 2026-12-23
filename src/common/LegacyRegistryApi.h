// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

LONG SalRegQueryValueExCompat(HKEY key, const wchar_t* valueName, DWORD* type, BYTE* data, DWORD* dataSize);

LONG SalRegQueryValueCompat(HKEY key, const wchar_t* subKey, wchar_t* data, LONG* dataSize);
