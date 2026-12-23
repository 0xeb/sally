// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <string>

enum class ShellTargetKind : DWORD
{
    ComSpec = 0,
    WindowsTerminalDefault = 1,
    WindowsTerminalProfile = 2,
    SystemTerminal = 3,
    Terminal = 4,
    Unassigned = 5,
};

struct ShellTarget
{
    ShellTargetKind kind = ShellTargetKind::ComSpec;
    std::wstring profileGuid;
    std::wstring profileName;
};
