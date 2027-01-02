// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

struct ConfigMainWindowValues
{
    bool showSplashScreen = true;
    bool statusArea = false;
    bool titleBarShowPath = true;
    int titleBarMode = 0;
    bool useTitleBarPrefix = false;
    std::wstring titleBarPrefix = L"ADMIN";
};

inline bool ConfigMainWindowPrefixEnabled(bool useTitleBarPrefix)
{
    return useTitleBarPrefix;
}
