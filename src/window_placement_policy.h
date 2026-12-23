// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

RECT SanitizeWindowRect(RECT rect, const RECT* monitors, int monitorCount, int minW, int minH);

bool IsValidSavedWindowPlacement(const WINDOWPLACEMENT& placement);
