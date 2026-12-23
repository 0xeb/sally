// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The General page of the configuration (CCfgPageGeneral, IDD_CFGPAGE_GENERAL), toolkit-neutral: the
// settings it shows with native's defaults (CConfiguration's constructor) and the profile's names
// (main_window_config_persistence.cpp), and its one check: the Compare Directories time tolerance.

#include <climits>
#include <cwchar>
#include <string>

struct ConfigGeneralValues
{
    bool autoSave = true;            // AutoSave, "Save Configuration On Exit"
    bool clearReadOnly = true;       // ClearReadOnly, "Clear Readonly Attribute"
    bool onlyOneInstance = false;    // OnlyOneInstance, "Only One Instance"
    bool minBeepWhenDone = true;     // MinBeepWhenDone, "Use Speeker Beep"
    bool closeShell = false;         // CloseShell, "Close Shell Window"
    bool useTimeResolution = true;   // UseTimeResolution, "Use Time Resolution"
    int timeResolution = 2;          // TimeResolution (s), "Time Resolution"
    bool ignoreDstShifts = false;    // IgnoreDSTShifts, "Ignore DST Shifts"
    bool quickRenameSelectAll = false; // QuickRenameSelectAll, "Quick Rename Select All"
    bool editNewSelectAll = true;    // EditNewSelectAll, "Edit New File Select All"
    bool netwareFastDirMove = false; // NetwareFastDirMove, "Netware Fast Dir Move"
    bool useAsyncCopyAlg = true;     // UseAsyncCopyAlg, "Async Copy Alg On Network"
    bool reloadEnvVariables = true;  // ReloadEnvVariables, "Reload Environment Variables"
    bool suggestPathNames = true;    // SuggestPathNames, "Suggest Path Names"
    // UpdateCheckMode, "Update Check Mode": native's default every week (2); a build without the
    // update check (no salupdate) keeps Never (0)
    int updateCheckMode = 2;
};

// "Check for updates:" rows, Sally::Update::UpdateCheckMode's order: Never, Every day, Every week,
// Every month, Every three months, Every six months, On every startup
constexpr int ConfigGeneralUpdateModes = 7;

inline bool ConfigGeneralKnownUpdateMode(int mode)
{
    return mode >= 0 && mode < ConfigGeneralUpdateModes;
}

// CCfgPageGeneral::Validate: with "ignore time differences up to" checked, 0 to 3600 seconds
// ("Time resolution must be in range 0 to 3600 s"); unchecked, the number is not looked at
inline bool ConfigGeneralTimeResolutionValid(bool useTimeResolution, int seconds)
{
    return !useTimeResolution || (seconds >= 0 && seconds <= 3600);
}

// CTransferInfo::EditLine of a number (a page's edits): a sign, then digits only, else "Invalid number."
// (the dialog stays, the edit focused); a number past the int's range is none either
inline bool ConfigEditLineNumber(const std::wstring& text, int& value)
{
    const std::wstring limited = text.substr(0, 15); // EM_LIMITTEXT 15
    size_t i = !limited.empty() && (limited[0] == L'-' || limited[0] == L'+') ? 1 : 0;
    for (; i < limited.size(); i++)
        if (limited[i] < L'0' || limited[i] > L'9')
            return false;
    const long long number = std::wcstoll(limited.c_str(), nullptr, 10); // 15 characters: no overflow
    if (number < INT_MIN || number > INT_MAX)
        return false;
    value = static_cast<int>(number);
    return true;
}
