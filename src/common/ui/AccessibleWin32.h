// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "AccessibleSpec.h"

#include <windows.h>

bool SalAccessibleGetObject(HWND hwnd, WPARAM wParam, LPARAM lParam, SalAccessibleProvider* provider,
                            LRESULT& result);
void SalAccessibleWindowGone(HWND hwnd);
void SalAccessibleNotifyChanged(HWND hwnd, int childIndex);

inline SalAccessibleRect SalAccessibleClientRect(HWND hwnd)
{
    RECT r = {0, 0, 0, 0};
    GetClientRect(hwnd, &r);
    return {r.left, r.top, r.right, r.bottom};
}
