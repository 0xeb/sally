// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <climits>
#include <cwchar>
#include <string>

struct ConfigGeneralValues
{
    bool autoSave = true;
    bool clearReadOnly = true;
    bool onlyOneInstance = false;
    bool minBeepWhenDone = true;
    bool closeShell = false;
    bool useTimeResolution = true;
    int timeResolution = 2;
    bool ignoreDstShifts = false;
    bool quickRenameSelectAll = false;
    bool editNewSelectAll = true;
    bool netwareFastDirMove = false;
    bool useAsyncCopyAlg = true;
    bool reloadEnvVariables = true;
    bool suggestPathNames = true;
    int updateCheckMode = 2;
};

constexpr int ConfigGeneralUpdateModes = 7;

inline bool ConfigGeneralKnownUpdateMode(int mode)
{
    return mode >= 0 && mode < ConfigGeneralUpdateModes;
}

inline bool ConfigGeneralTimeResolutionValid(bool useTimeResolution, int seconds)
{
    return !useTimeResolution || (seconds >= 0 && seconds <= 3600);
}

inline bool ConfigEditLineNumber(const std::wstring& text, int& value)
{
    const std::wstring limited = text.substr(0, 15);
    size_t i = !limited.empty() && (limited[0] == L'-' || limited[0] == L'+') ? 1 : 0;
    for (; i < limited.size(); i++)
        if (limited[i] < L'0' || limited[i] > L'9')
            return false;
    const long long number = std::wcstoll(limited.c_str(), nullptr, 10);
    if (number < INT_MIN || number > INT_MAX)
        return false;
    value = static_cast<int>(number);
    return true;
}
