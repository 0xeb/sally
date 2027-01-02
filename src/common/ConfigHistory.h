// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

struct ConfigHistoryValues
{
    bool saveHistory = true;
    bool saveWorkDirs = false;
    bool enableCmdLineHistory = true;
    bool saveCmdLineHistory = true;
};

struct ConfigHistoryEnabled
{
    bool workDirs = true, saveCmdLine = true;
};

inline ConfigHistoryEnabled ConfigHistoryEnable(ConfigHistoryValues& values)
{
    ConfigHistoryEnabled enabled;
    enabled.workDirs = values.saveHistory;
    if (!values.saveHistory)
        values.saveWorkDirs = false;
    enabled.saveCmdLine = values.saveHistory && values.enableCmdLineHistory;
    if (!enabled.saveCmdLine)
        values.saveCmdLineHistory = false;
    return enabled;
}
