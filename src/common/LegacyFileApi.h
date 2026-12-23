// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

DWORD SalSetFilePointerCompat(HANDLE file, LONG distanceLow, PLONG distanceHigh, DWORD moveMethod);

DWORD SalGetFileSizeCompat(HANDLE file, LPDWORD sizeHigh);
