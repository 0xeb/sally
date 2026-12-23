// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <commctrl.h>

#include <cstddef>

#include "StockIcons.h"

template <std::size_t N>
int StockIconResourceId(const StockIconEntry (&table)[N], StockIcon icon)
{
    for (const StockIconEntry& entry : table)
    {
        if (entry.Icon == icon)
            return entry.ResourceId;
    }
    return 0;
}

template <std::size_t N>
HICON LoadStockIconFromModule(HINSTANCE module, const StockIconEntry (&table)[N], StockIcon icon, int size)
{
    const int resourceId = StockIconResourceId(table, icon);
    HICON loaded = NULL;
    if (resourceId == 0 ||
        FAILED(LoadIconWithScaleDown(module, MAKEINTRESOURCEW(resourceId), size, size, &loaded)))
        return NULL;
    return loaded;
}
