// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ShellProfileSettings.h"

namespace Sally::ShellProfiles
{
bool Available(const WindowsTerminalCatalog& catalog, const ShellTarget& target)
{
    if (target.kind == ShellTargetKind::ComSpec || target.kind == ShellTargetKind::Unassigned)
        return true;
    ShellTarget resolved;
    return catalog.installed && ResolveWindowsTerminalTarget(catalog, target, resolved);
}
}