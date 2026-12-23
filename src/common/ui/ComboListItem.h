// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandLineSpec.h"

inline CommandLineRect ComboDarkItemRect(const CommandLineRect& client, const CommandLineRect& button)
{
    CommandLineRect item = client;
    item.left += 3;
    item.right = button.right > button.left ? button.left - 1 : client.right - 1;
    item.top += 1;
    item.bottom -= 1;
    return item;
}

inline CommandLineRect ComboListTextRect(int cx, int cy, int scrollWidth)
{
    return {3, 3, cx - 2 - scrollWidth - 1, cy - 3};
}
