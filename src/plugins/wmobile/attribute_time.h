// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>

// The attribute dialog and RAPI writer exchange local wall-clock values.
// A single selection retains the times read from the device.
inline void SetMultiSelectionAttributeTimeDefaults(int count, SYSTEMTIME& modified,
                                                   SYSTEMTIME& created, SYSTEMTIME& accessed,
                                                   void(WINAPI* localClock)(LPSYSTEMTIME) = GetLocalTime)
{
    if (count > 1)
    {
        localClock(&modified);
        created = accessed = modified;
    }
}
