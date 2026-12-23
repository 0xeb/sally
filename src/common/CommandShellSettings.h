// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IRegistry.h"
#include "ShellTarget.h"

#include <array>
#include <cstddef>
#include <string>

namespace Sally::ShellProfiles
{
    using Shortcuts = std::array<ShellTarget, 3>;

    constexpr unsigned NumpadDivideKey = 0x6F;
    constexpr unsigned char HotKeyShift = 0x01, HotKeyControl = 0x02, HotKeyAlt = 0x04, HotKeyExtended = 0x08;

    Shortcuts EmptyShortcuts();
    ShellTargetKind DefaultKind();
    ShellTarget DefaultTarget();
    bool PersistableKind(DWORD kind);
    bool NamedKind(ShellTargetKind kind);
    bool SameTarget(const ShellTarget& left, const ShellTarget& right);
    int ShortcutForKey(unsigned key, bool control, bool shift, bool alt);
    WORD ShortcutHotKey(size_t slot, bool extended);
    ShellTarget LoadDefaultTarget(IRegistry* registry, HKEY key);
    RegistryResult SaveDefaultTarget(IRegistry* registry, HKEY key, const ShellTarget& target);
    Shortcuts LoadShortcuts(IRegistry* registry, HKEY key);
    RegistryResult SaveShortcuts(IRegistry* registry, HKEY key, const Shortcuts& shortcuts);
}
