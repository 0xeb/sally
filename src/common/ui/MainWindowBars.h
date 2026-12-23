// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "resource.rh2"
#include "texts.rh2"

#include <algorithm>
#include <optional>
#include <vector>

enum class MainBand
{
    Menu,
    TopToolBar,
    PluginsBar,
    UserMenuBar,
    HotPathsBar,
    DriveBar,
    DriveBar2
};

struct MainBandPlace
{
    int index = 0;
    bool lineBreak = true;
    int width = 1;
};

struct MainBars
{
    bool topToolBar = true;
    bool pluginsBar = false;
    bool userMenuBar = false;
    bool hotPathsBar = false;
    bool driveBar = true;
    bool driveBar2 = false;
    bool middleToolBar = false;
    bool commandLine = true;
    bool bottomToolBar = true;
    bool gripsVisible = true;
    bool userMenuLabels = true;
    MainBandPlace menu{0}, top{1}, plugins{2}, userMenu{3}, hotPaths{4}, drive{5};
    std::vector<MainBand> bands;
};

inline MainBandPlace* MainBandPlaceOf(MainBars& bars, MainBand band)
{
    switch (band)
    {
    case MainBand::Menu:
        return &bars.menu;
    case MainBand::TopToolBar:
        return &bars.top;
    case MainBand::PluginsBar:
        return &bars.plugins;
    case MainBand::UserMenuBar:
        return &bars.userMenu;
    case MainBand::HotPathsBar:
        return &bars.hotPaths;
    case MainBand::DriveBar:
        return &bars.drive;
    default:
        return nullptr;
    }
}

inline const MainBandPlace* MainBandPlaceOf(const MainBars& bars, MainBand band)
{
    return MainBandPlaceOf(const_cast<MainBars&>(bars), band);
}

inline bool MainBandInserted(const MainBars& bars, MainBand band)
{
    return std::find(bars.bands.begin(), bars.bands.end(), band) != bars.bands.end();
}

inline void MainBandRemove(MainBars& bars, MainBand band)
{
    bars.bands.erase(std::remove(bars.bands.begin(), bars.bands.end(), band), bars.bands.end());
}

inline void MainBandInsert(MainBars& bars, MainBand band, bool twoDriveBars = false)
{
    int count = static_cast<int>(bars.bands.size());
    if (band == MainBand::DriveBar && twoDriveBars)
    {
        bars.bands.push_back(MainBand::DriveBar);
        bars.bands.push_back(MainBand::DriveBar2);
        return;
    }
    if (band != MainBand::DriveBar && count >= 2 && MainBandInserted(bars, MainBand::DriveBar2))
        count -= 2;
    MainBandPlace& place = *MainBandPlaceOf(bars, band);
    if (place.index > count)
        place.index = count;
    bars.bands.insert(bars.bands.begin() + (place.index > 0 ? place.index : 0), band);
}

inline void MainBandsStore(MainBars& bars)
{
    auto indexOf = [&bars](MainBand band) {
        const auto at = std::find(bars.bands.begin(), bars.bands.end(), band);
        return at == bars.bands.end() ? -1 : static_cast<int>(at - bars.bands.begin());
    };
    bars.menu.index = indexOf(MainBand::Menu);
    for (MainBand band : {MainBand::TopToolBar, MainBand::PluginsBar, MainBand::UserMenuBar, MainBand::HotPathsBar})
        if (MainBandInserted(bars, band))
            MainBandPlaceOf(bars, band)->index = indexOf(band);
    if (MainBandInserted(bars, MainBand::DriveBar) && !MainBandInserted(bars, MainBand::DriveBar2))
        bars.drive.index = indexOf(MainBand::DriveBar);
}

inline void MainBarsStart(MainBars& bars, bool stored)
{
    bars.bands.clear();
    if (!stored)
    {
        MainBandInsert(bars, MainBand::Menu);
        if (bars.topToolBar)
        {
            MainBandInsert(bars, MainBand::TopToolBar);
            MainBandsStore(bars);
        }
        if (bars.driveBar)
            MainBandInsert(bars, MainBand::DriveBar, bars.driveBar2);
        else
            bars.driveBar2 = false;
        if (bars.pluginsBar)
        {
            MainBandInsert(bars, MainBand::PluginsBar);
            MainBandsStore(bars);
        }
        bars.userMenuBar = false;
        bars.hotPathsBar = false;
        return;
    }
    bool menuInserted = false;
    for (int idx = 0; idx < 10; idx++)
    {
        if (idx == bars.menu.index)
        {
            MainBandInsert(bars, MainBand::Menu);
            menuInserted = true;
        }
        if (idx == bars.top.index && bars.topToolBar)
            MainBandInsert(bars, MainBand::TopToolBar);
        if (idx == bars.plugins.index && bars.pluginsBar)
            MainBandInsert(bars, MainBand::PluginsBar);
        if (idx == bars.userMenu.index && bars.userMenuBar)
            MainBandInsert(bars, MainBand::UserMenuBar);
        if (idx == bars.hotPaths.index && bars.hotPathsBar)
            MainBandInsert(bars, MainBand::HotPathsBar);
        if (idx == bars.drive.index && bars.driveBar)
            MainBandInsert(bars, MainBand::DriveBar, bars.driveBar2);
    }
    if (!menuInserted)
    {
        bars.menu.index = 0;
        MainBandInsert(bars, MainBand::Menu);
    }
    bars.topToolBar = MainBandInserted(bars, MainBand::TopToolBar);
    bars.pluginsBar = MainBandInserted(bars, MainBand::PluginsBar);
    bars.userMenuBar = MainBandInserted(bars, MainBand::UserMenuBar);
    bars.hotPathsBar = MainBandInserted(bars, MainBand::HotPathsBar);
    bars.driveBar = MainBandInserted(bars, MainBand::DriveBar);
    bars.driveBar2 = MainBandInserted(bars, MainBand::DriveBar2);
}

inline bool MainBandHasGripper(const MainBars& bars, MainBand band)
{
    return bars.gripsVisible && band != MainBand::DriveBar2;
}

inline bool MainBandBreaks(const MainBars& bars, MainBand band)
{
    if (band == MainBand::DriveBar2)
        return false;
    if (band == MainBand::DriveBar && bars.driveBar2)
        return true;
    return MainBandPlaceOf(bars, band)->lineBreak;
}

namespace main_bars_detail
{
inline void ToggleBand(MainBars& bars, MainBand band, bool& shown)
{
    if (shown)
        MainBandRemove(bars, band);
    else
        MainBandInsert(bars, band);
    shown = !shown;
    MainBandsStore(bars);
}
}

inline void MainBarsToggleDriveBar(MainBars& bars, bool twoDriveBars)
{
    bool forceShow = true;
    const bool twoBarsVisible = bars.driveBar2;
    if (bars.driveBar)
    {
        forceShow = false;
        MainBandRemove(bars, MainBand::DriveBar);
        bars.driveBar = false;
    }
    if (bars.driveBar2)
    {
        forceShow = false;
        MainBandRemove(bars, MainBand::DriveBar2);
        bars.driveBar2 = false;
    }
    if (forceShow || twoBarsVisible != twoDriveBars)
    {
        MainBandInsert(bars, MainBand::DriveBar, twoDriveBars);
        bars.driveBar = true;
        bars.driveBar2 = twoDriveBars;
        MainBandsStore(bars);
    }
}

inline void MainBarsToggleGrips(MainBars& bars)
{
    bars.gripsVisible = !bars.gripsVisible;
    for (MainBand band : {MainBand::Menu, MainBand::TopToolBar, MainBand::PluginsBar, MainBand::UserMenuBar,
                          MainBand::HotPathsBar})
        if (MainBandInserted(bars, band))
        {
            MainBandRemove(bars, band);
            MainBandInsert(bars, band);
        }
    if (bars.driveBar && !bars.driveBar2)
    {
        MainBandRemove(bars, MainBand::DriveBar);
        MainBandInsert(bars, MainBand::DriveBar);
    }
}

inline bool MainBarsToggle(MainBars& bars, unsigned command)
{
    switch (command)
    {
    case CM_TOGGLETOPTOOLBAR:
        main_bars_detail::ToggleBand(bars, MainBand::TopToolBar, bars.topToolBar);
        return true;
    case CM_TOGGLEPLUGINSBAR:
        main_bars_detail::ToggleBand(bars, MainBand::PluginsBar, bars.pluginsBar);
        return true;
    case CM_TOGGLEUSERMENUTOOLBAR:
        main_bars_detail::ToggleBand(bars, MainBand::UserMenuBar, bars.userMenuBar);
        return true;
    case CM_TOGGLEHOTPATHSBAR:
        main_bars_detail::ToggleBand(bars, MainBand::HotPathsBar, bars.hotPathsBar);
        return true;
    case CM_TOGGLEDRIVEBAR:
    case CM_TOGGLEDRIVEBAR2:
        MainBarsToggleDriveBar(bars, command == CM_TOGGLEDRIVEBAR2);
        return true;
    case CM_TOGGLEMIDDLETOOLBAR:
        bars.middleToolBar = !bars.middleToolBar;
        return true;
    case CM_TOGGLEBOTTOMTOOLBAR:
        bars.bottomToolBar = !bars.bottomToolBar;
        return true;
    case CM_TOGGLEEDITLINE:
        bars.commandLine = !bars.commandLine;
        return true;
    case CM_TOGGLE_GRIPS:
        MainBarsToggleGrips(bars);
        return true;
    case CM_TOGGLE_UMLABELS:
        bars.userMenuLabels = !bars.userMenuLabels;
        return true;
    default:
        return false;
    }
}

inline std::optional<bool> MainBarsChecked(const MainBars& bars, unsigned command)
{
    switch (command)
    {
    case CM_TOGGLETOPTOOLBAR:
        return bars.topToolBar;
    case CM_TOGGLEPLUGINSBAR:
        return bars.pluginsBar;
    case CM_TOGGLEMIDDLETOOLBAR:
        return bars.middleToolBar;
    case CM_TOGGLEUSERMENUTOOLBAR:
        return bars.userMenuBar;
    case CM_TOGGLEHOTPATHSBAR:
        return bars.hotPathsBar;
    case CM_TOGGLEDRIVEBAR:
        return bars.driveBar && !bars.driveBar2;
    case CM_TOGGLEDRIVEBAR2:
        return bars.driveBar && bars.driveBar2;
    case CM_TOGGLEEDITLINE:
        return bars.commandLine;
    case CM_TOGGLEBOTTOMTOOLBAR:
        return bars.bottomToolBar;
    case CM_TOGGLE_UMLABELS:
        return bars.userMenuLabels;
    case CM_TOGGLE_GRIPS:
        return !bars.gripsVisible;
    default:
        return std::nullopt;
    }
}

struct MainBarsMenuRow
{
    bool separator = false;
    unsigned textId = 0;
    unsigned command = 0;
    bool checked = false;
    bool greyed = false;
};

enum class MainBarsMenuOwner
{
    Rebar,
    TopToolBar,
    PluginsBar,
    UserMenuBar,
    HotPathsBar,
    MiddleToolBar,
    CommandLine,
    BottomToolBar
};

inline unsigned MainBarsCustomizeCommand(MainBarsMenuOwner owner)
{
    switch (owner)
    {
    case MainBarsMenuOwner::TopToolBar:
        return CM_CUSTOMIZETOP;
    case MainBarsMenuOwner::PluginsBar:
        return CM_CUSTOMIZEPLUGINS;
    case MainBarsMenuOwner::MiddleToolBar:
        return CM_CUSTOMIZEMIDDLE;
    case MainBarsMenuOwner::UserMenuBar:
        return CM_CUSTOMIZEUM;
    case MainBarsMenuOwner::HotPathsBar:
        return CM_CUSTOMIZEHP;
    default:
        return 0;
    }
}

inline std::vector<MainBarsMenuRow> MainBarsContextMenuRows(const MainBars& bars, MainBarsMenuOwner owner)
{
    std::vector<MainBarsMenuRow> rows;
    auto item = [&rows, &bars](unsigned textId, unsigned command) {
        MainBarsMenuRow row;
        row.textId = textId;
        row.command = command;
        row.checked = MainBarsChecked(bars, command).value_or(false);
        rows.push_back(row);
    };
    auto separator = [&rows] {
        MainBarsMenuRow row;
        row.separator = true;
        rows.push_back(row);
    };
    item(IDS_TOPTOOLBAR, CM_TOGGLETOPTOOLBAR);
    item(IDS_PLUGINSBAR, CM_TOGGLEPLUGINSBAR);
    item(IDS_UMTOOLBAR, CM_TOGGLEUSERMENUTOOLBAR);
    item(IDS_HPTOOLBAR, CM_TOGGLEHOTPATHSBAR);
    item(IDS_DRIVEBAR, CM_TOGGLEDRIVEBAR);
    item(IDS_DRIVEBAR2, CM_TOGGLEDRIVEBAR2);
    item(IDS_MIDDLETOOLBAR, CM_TOGGLEMIDDLETOOLBAR);
    item(IDS_COMMANDLINE, CM_TOGGLEEDITLINE);
    item(IDS_BOTTOMTOOLBAR, CM_TOGGLEBOTTOMTOOLBAR);
    separator();
    item(IDS_GRIPSINTOOLBAR, CM_TOGGLE_GRIPS);
    item(IDS_SHOWLABELS, CM_TOGGLE_UMLABELS);
    if (const unsigned customize = MainBarsCustomizeCommand(owner))
    {
        separator();
        MainBarsMenuRow row;
        row.textId = IDS_CUSTOMIZE;
        row.command = customize;
        rows.push_back(row);
    }
    return rows;
}

struct PanelLines
{
    bool directoryLine = true;
    bool headerLine = true;
    bool statusLine = true;
};

inline bool PanelHeaderLineShown(const PanelLines& lines, bool detailed)
{
    return detailed && lines.headerLine;
}

inline int PanelLinesCommandPanel(unsigned command)
{
    switch (command)
    {
    case CM_LEFTDIRLINE:
    case CM_LEFTHEADER:
    case CM_LEFTSTATUS:
        return 0;
    case CM_RIGHTDIRLINE:
    case CM_RIGHTHEADER:
    case CM_RIGHTSTATUS:
        return 1;
    default:
        return -1;
    }
}

inline bool PanelLinesToggle(PanelLines& lines, unsigned command)
{
    switch (command)
    {
    case CM_LEFTDIRLINE:
    case CM_RIGHTDIRLINE:
        lines.directoryLine = !lines.directoryLine;
        return true;
    case CM_LEFTHEADER:
    case CM_RIGHTHEADER:
        lines.headerLine = !lines.headerLine;
        return true;
    case CM_LEFTSTATUS:
    case CM_RIGHTSTATUS:
        lines.statusLine = !lines.statusLine;
        return true;
    default:
        return false;
    }
}

struct PanelLineRowState
{
    bool checked = false;
    bool enabled = true;
};

inline std::optional<PanelLineRowState> PanelLinesRowState(const PanelLines& lines, bool detailed, unsigned command)
{
    switch (command)
    {
    case CM_LEFTDIRLINE:
    case CM_RIGHTDIRLINE:
        return PanelLineRowState{lines.directoryLine, true};
    case CM_LEFTHEADER:
    case CM_RIGHTHEADER:
        return PanelLineRowState{PanelHeaderLineShown(lines, detailed), detailed};
    case CM_LEFTSTATUS:
    case CM_RIGHTSTATUS:
        return PanelLineRowState{lines.statusLine, true};
    default:
        return std::nullopt;
    }
}

inline std::vector<MainBarsMenuRow> PanelLinesMenuRows(const PanelLines& lines, bool detailed, int panel)
{
    const bool left = panel == 0;
    std::vector<MainBarsMenuRow> rows;
    auto item = [&](unsigned textId, unsigned command) {
        const PanelLineRowState state = *PanelLinesRowState(lines, detailed, command);
        MainBarsMenuRow row;
        row.textId = textId;
        row.command = command;
        row.checked = state.checked;
        row.greyed = !state.enabled;
        rows.push_back(row);
    };
    item(IDS_DIRECTORYLINE, left ? CM_LEFTDIRLINE : CM_RIGHTDIRLINE);
    item(IDS_HEADERLINE, left ? CM_LEFTHEADER : CM_RIGHTHEADER);
    item(IDS_INFORMATIONLINE, left ? CM_LEFTSTATUS : CM_RIGHTSTATUS);
    MainBarsMenuRow separator;
    separator.separator = true;
    rows.push_back(separator);
    MainBarsMenuRow customize;
    customize.textId = IDS_CUSTOMIZEPANEL;
    customize.command = left ? CM_CUSTOMIZELEFT : CM_CUSTOMIZERIGHT;
    rows.push_back(customize);
    return rows;
}
