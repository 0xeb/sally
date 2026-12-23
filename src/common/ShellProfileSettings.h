// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandShellSettings.h"
#include "WindowsTerminalService.h"

namespace Sally::ShellProfiles
{
    bool Available(const WindowsTerminalCatalog& catalog, const ShellTarget& target);
}