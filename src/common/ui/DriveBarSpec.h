// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainFramePalette.h"
#include "StockIconNames.h"
#include "ToolBarLayout.h"

enum class DriveKind
{
    Unknown = 0,
    NoRootDir = 1,
    Removable = 2,
    Fixed = 3,
    Remote = 4,
    CdRom = 5,
    RamDisk = 6,
};

inline StockIcon DriveBarDriveIcon(DriveKind kind, bool accessible, bool holdsWindowsDirectory)
{
    switch (kind)
    {
    case DriveKind::Removable:
        return StockIcon::DriveRemovable;
    case DriveKind::Remote:
        return accessible ? StockIcon::DriveNetwork : StockIcon::DriveNetworkDisconnected;
    case DriveKind::CdRom:
        return StockIcon::DriveCdrom;
    case DriveKind::RamDisk:
        return StockIcon::DriveRamdisk;
    default:
        return kind == DriveKind::Fixed && holdsWindowsDirectory ? StockIcon::DriveSystem : StockIcon::DriveFixed;
    }
}

inline int DriveBarNeededHeight(int toolBarNeededHeight, int iconSize)
{
    const int minimum = ToolBarImageMargin + iconSize + ToolBarImageMargin;
    return toolBarNeededHeight < minimum ? minimum : toolBarNeededHeight;
}

struct DriveBarBandWidths
{
    int first = 0;
    int second = 0;
};

inline DriveBarBandWidths ComputeDriveBarBandWidths(int leftPanelWidth, int rightPanelWidth, int splitBarWidth)
{
    return {leftPanelWidth + splitBarWidth / 2 - 1, rightPanelWidth};
}

inline bool ToolBarDitherIsHighlight(int x, int y, int itemTop)
{
    return ((x + y - itemTop) & 1) != 0;
}

constexpr SalRgb ToolBarDarkDitherFace = {50, 50, 50};
constexpr SalRgb ToolBarDarkDitherHighlight = {75, 75, 78};

constexpr SalRgb ToolBarDarkFrameBorder = {62, 62, 66};
constexpr SalRgb ToolBarDarkFrameShadow = {28, 28, 28};
constexpr SalRgb ToolBarDarkFrameLight = {62, 62, 66};
