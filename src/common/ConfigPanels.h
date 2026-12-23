// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Panels page of the configuration (CCfgPagePanels, IDD_CFGPAGE_PANELS), toolkit-neutral: the
// settings it shows with native's defaults (CConfiguration's constructor) and the profile's names
// (main_window_config_persistence.cpp), and its two lists' order: "Show names:" keeps
// Configuration.FileNameFormat's old numbers, "Show sizes:" SIZE_FORMAT_*; a stored value the list
// does not know shows as its first row.

#include <array>
#include <cstddef>

struct ConfigPanelsValues
{
    bool hideHiddenSystem = false;   // NotHiddenSystemFiles, "Hide Hidden and System Files and Directories"
    bool includeDirs = false;        // IncludeDirs, "Select/Deselect Directories"
    int fileNameFormat = 4;          // FileNameFormat (4: as on the disk), "File Name Format"
    int sizeFormat = 0;              // SizeFormat (SIZE_FORMAT_BYTES), "Size Format"
    bool quickSearchEnterAlt = false; // QuickSearchEnterAlt, "Quick Search Enter Alt"
    bool shiftForHotPaths = true;    // ShiftForHotPaths, "Use Shift For GoTo HotPath"
    bool primaryContextMenu = true;  // PrimaryContextMenu, "Primary Context Menu"
    bool clickQuickRename = true;    // ClickQuickRename, "Click to Quick Rename"
    bool useDragDropMinTime = true;  // UseDragDropMinTime, "Use DragDrop Min Time"
    int dragDropMinTime = 500;       // DragDropMinTime (ms), "DragDrop Min Time"
    bool sortUsesLocale = true;      // SortUsesLocale, "Sort Uses Locale"
    bool sortDetectNumbers = true;   // SortDetectNumbers, "Sort Detects Numbers"
    bool sortNewerOnTop = false;     // SortNewerOnTop, "Sort Newer On Top"
    bool sortDirsByName = false;     // SortDirsByName, "Sort Dirs By Name"
    bool sortDirsByExt = false;      // SortDirsByExt, "Sort Dirs By Ext"

    friend bool operator==(const ConfigPanelsValues& a, const ConfigPanelsValues& b)
    {
        return a.hideHiddenSystem == b.hideHiddenSystem && a.includeDirs == b.includeDirs &&
               a.fileNameFormat == b.fileNameFormat && a.sizeFormat == b.sizeFormat &&
               a.quickSearchEnterAlt == b.quickSearchEnterAlt && a.shiftForHotPaths == b.shiftForHotPaths &&
               a.primaryContextMenu == b.primaryContextMenu && a.clickQuickRename == b.clickQuickRename &&
               a.useDragDropMinTime == b.useDragDropMinTime && a.dragDropMinTime == b.dragDropMinTime &&
               a.sortUsesLocale == b.sortUsesLocale && a.sortDetectNumbers == b.sortDetectNumbers &&
               a.sortNewerOnTop == b.sortNewerOnTop && a.sortDirsByName == b.sortDirsByName &&
               a.sortDirsByExt == b.sortDirsByExt;
    }
};

// "Show names:" rows: ONTHEDISK, EXPLORER, VC, PARTMIXEDCASE, LOWERCASE, UPPERCASE (Transfer's mangles)
constexpr std::array<int, 6> ConfigPanelsNameFormats = {4, 5, 6, 7, 2, 3};
// "Show sizes:" rows: SIZE_FORMAT_BYTES, SIZE_FORMAT_KB, SIZE_FORMAT_MIXED
constexpr std::array<int, 3> ConfigPanelsSizeFormats = {0, 1, 2};

// the row a stored value shows as (the first when the list does not know it), and back
template <std::size_t N> int ConfigPanelsRowOf(const std::array<int, N>& rows, int value)
{
    for (std::size_t i = 0; i < N; i++)
        if (rows[i] == value)
            return static_cast<int>(i);
    return 0;
}

template <std::size_t N> int ConfigPanelsValueOf(const std::array<int, N>& rows, int row)
{
    return rows[row >= 0 && row < static_cast<int>(N) ? static_cast<std::size_t>(row) : 0];
}

// CCfgPagePanels::EnableControls: the milliseconds only while the drag delay is on
inline bool ConfigPanelsDragDelayEnabled(bool useDragDropMinTime)
{
    return useDragDropMinTime;
}

// LoadConfig: the old "mixed case" (1) is read as "partially mixed case" (7)
inline int ConfigPanelsLoadedNameFormat(int stored)
{
    return stored == 1 ? 7 : stored;
}
