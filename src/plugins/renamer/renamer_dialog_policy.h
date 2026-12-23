// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

inline constexpr BOOL RenamerDefaultRemoveEmptiedDirectories = FALSE;

inline bool RenamerSysCommandAsksLikeExit(WPARAM sysCommand, bool criticalShutdown)
{
    return (sysCommand & 0xFFF0) == SC_CLOSE && !criticalShutdown;
}
