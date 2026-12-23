// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

namespace pictview
{

constexpr int SelectionOutlinePhaseCount = 8;

void DrawSelectionOutline(HDC dc, const RECT& rect, int phase);

}
