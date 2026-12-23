// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The History page of the configuration (CCfgPageHistory, IDD_CFGPAGE_HISTORY), toolkit-neutral: its
// four settings with native's defaults and the profile's names, and EnableControls' rule.

struct ConfigHistoryValues
{
    bool saveHistory = true;          // SaveHistory, "Save History"
    bool saveWorkDirs = false;        // SaveWorkDirs, "Save Working Dirs" (the list is large)
    bool enableCmdLineHistory = true; // EnableCmdLineHistory, "Enable CmdLine History"
    bool saveCmdLineHistory = true;   // SaveCmdLineHistory, "Save CmdLine History"
};

// CCfgPageHistory::EnableControls: "Save List of Working Directories" only with "Save history" (unchecked
// without it); "Save Command line history" only with both "Save history" and "Enable Command line
// history" (unchecked without them)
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
