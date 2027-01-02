// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstddef>

struct ConfigPanelsValues
{
    bool hideHiddenSystem = false;
    bool includeDirs = false;
    int fileNameFormat = 4;
    int sizeFormat = 0;
    bool quickSearchEnterAlt = false;
    bool shiftForHotPaths = true;
    bool primaryContextMenu = true;
    bool clickQuickRename = true;
    bool useDragDropMinTime = true;
    int dragDropMinTime = 500;
    bool sortUsesLocale = true;
    bool sortDetectNumbers = true;
    bool sortNewerOnTop = false;
    bool sortDirsByName = false;
    bool sortDirsByExt = false;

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

constexpr std::array<int, 6> ConfigPanelsNameFormats = {4, 5, 6, 7, 2, 3};
constexpr std::array<int, 3> ConfigPanelsSizeFormats = {0, 1, 2};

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

inline bool ConfigPanelsDragDelayEnabled(bool useDragDropMinTime)
{
    return useDragDropMinTime;
}

inline int ConfigPanelsLoadedNameFormat(int stored)
{
    return stored == 1 ? 7 : stored;
}
