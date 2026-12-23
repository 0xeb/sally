// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

namespace sally::unicode
{
inline bool ShouldSyncUnicodeComboSelection(UINT notifyCode, BOOL isDropdownOpen)
{
    if (notifyCode == CBN_SELENDOK)
        return true;
    if (notifyCode == CBN_SELCHANGE && isDropdownOpen)
        return true;
    return false;
}
}
