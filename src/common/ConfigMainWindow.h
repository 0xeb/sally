// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Main Window page of the configuration (CCfgPageMainWindow, IDD_CFGPAGE_MAINWINDOW), toolkit-neutral:
// its settings with native's defaults and the profile's names.

#include <string>

struct ConfigMainWindowValues
{
    bool showSplashScreen = true;   // ShowSplashScreen, "Show Splash Screen"
    bool statusArea = false;        // StatusArea, "Status Area"
    bool titleBarShowPath = true;   // TitleBarShowPath, "Title bar show path"
    int titleBarMode = 0;           // TitleBarMode (TITLE_BAR_MODE_DIRECTORY 0, COMPOSITE 1, FULLPATH 2), "Title bar mode"
    bool useTitleBarPrefix = false; // UseTitleBarPrefix, "Title bar prefix"
    std::wstring titleBarPrefix = L"ADMIN"; // TitleBarPrefix, "Title bar prefix text"
};

// CCfgPageMainWindow::EnableControls: the prefix's text only while the prefix is used
inline bool ConfigMainWindowPrefixEnabled(bool useTitleBarPrefix)
{
    return useTitleBarPrefix;
}
