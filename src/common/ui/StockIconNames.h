// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

enum class StockIcon
{
    CompressedFolder,
    Computer,
    ControlPanel,
    Delete,
    Desktop,
    Document,
    Documents,
    DriveCdrom,
    DriveFixed,
    DriveNetwork,
    DriveNetworkDisconnected,
    DriveRamdisk,
    DriveRemovable,
    DriveSystem,
    EntireNetwork,
    Executable,
    Favorites,
    File,
    Folder,
    FolderOpen,
    Fonts,
    Network,
    NetworkNeighborhood,
    OverlayShared,
    OverlayShortcut,
    OverlaySlowFile,
    Printers,
    RecycleBin,
    RecycleBinEmpty,
    Search,
    Share,
    Workgroup,
};

inline const char* StockIconFileName(StockIcon icon)
{
    switch (icon)
    {
    case StockIcon::CompressedFolder:
        return "compressed-folder";
    case StockIcon::Computer:
        return "computer";
    case StockIcon::ControlPanel:
        return "control-panel";
    case StockIcon::Delete:
        return "delete";
    case StockIcon::Desktop:
        return "desktop";
    case StockIcon::Document:
        return "document";
    case StockIcon::Documents:
        return "documents";
    case StockIcon::DriveCdrom:
        return "drive-cdrom";
    case StockIcon::DriveFixed:
        return "drive-fixed";
    case StockIcon::DriveNetwork:
        return "drive-network";
    case StockIcon::DriveNetworkDisconnected:
        return "drive-network-disconnected";
    case StockIcon::DriveRamdisk:
        return "drive-ramdisk";
    case StockIcon::DriveRemovable:
        return "drive-removable";
    case StockIcon::DriveSystem:
        return "drive-system";
    case StockIcon::EntireNetwork:
        return "entire-network";
    case StockIcon::Executable:
        return "executable";
    case StockIcon::Favorites:
        return "favorites";
    case StockIcon::File:
        return "file";
    case StockIcon::Folder:
        return "folder";
    case StockIcon::FolderOpen:
        return "folder-open";
    case StockIcon::Fonts:
        return "fonts";
    case StockIcon::Network:
        return "network";
    case StockIcon::NetworkNeighborhood:
        return "network-neighborhood";
    case StockIcon::OverlayShared:
        return "overlay-shared";
    case StockIcon::OverlayShortcut:
        return "overlay-shortcut";
    case StockIcon::OverlaySlowFile:
        return "overlay-slow-file";
    case StockIcon::Printers:
        return "printers";
    case StockIcon::RecycleBin:
        return "recycle-bin";
    case StockIcon::RecycleBinEmpty:
        return "recycle-bin-empty";
    case StockIcon::Search:
        return "search";
    case StockIcon::Share:
        return "share";
    case StockIcon::Workgroup:
        return "workgroup";
    }
    return "";
}
