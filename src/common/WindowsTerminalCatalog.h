// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandShellFlow.h"

#include <string>
#include <utility>
#include <vector>

struct WindowsTerminalProfile
{
    std::wstring guid;
    std::wstring name;
    bool isDefault = false;
};

struct WindowsTerminalCatalog
{
    bool installed = false;
    bool settingsAvailable = false;
    std::wstring executablePath;
    std::wstring settingsPath;
    std::wstring defaultProfileGuid;
    std::vector<WindowsTerminalProfile> profiles;
    std::wstring parseError;
};

inline std::vector<ShellChoice> WindowsShellChoices(const WindowsTerminalCatalog& catalog,
                                                    const std::wstring& comSpecLabel,
                                                    const std::wstring& terminalDefaultLabel)
{
    std::vector<ShellChoice> choices;
    choices.push_back({ShellTarget{}, comSpecLabel});
    if (catalog.installed)
    {
        ShellTarget terminalDefault;
        terminalDefault.kind = ShellTargetKind::WindowsTerminalDefault;
        choices.push_back({std::move(terminalDefault), terminalDefaultLabel});
        for (const WindowsTerminalProfile& profile : catalog.profiles)
        {
            ShellTarget target;
            target.kind = ShellTargetKind::WindowsTerminalProfile;
            target.profileGuid = profile.guid;
            target.profileName = profile.name;
            choices.push_back({std::move(target), profile.name});
        }
    }
    return choices;
}
