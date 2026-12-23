// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "SalWin32Posix.h"
BOOL PathCompactPathW(HDC dc, LPWSTR path, UINT width);
#define PathCompactPath PathCompactPathW
