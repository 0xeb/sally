// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#define MAX_SHELL_ICON_OVERLAYS 31

inline bool ShellIconOverlayCapReached(int loadedCount)
{
    return loadedCount >= MAX_SHELL_ICON_OVERLAYS;
}
