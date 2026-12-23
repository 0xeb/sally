// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainToolBarSpec.h"
#include "common/ConfigChangeDrive.h"
#include "common/IVolumes.h"
#include "common/PathModel.h"
#include "common/ui/StockIconNames.h"

#include <string>
#include <vector>

namespace sally::qt
{
std::vector<QtDriveBarSpec::Item> DriveBarItemsFromVolumes(const std::vector<VolumeEntry>& volumes,
                                                           const std::wstring& currentPath, PathFlavor flavor,
                                                           const std::wstring& localDisk = std::wstring());
std::vector<QtDriveBarSpec::Item> DriveItemsShown(const std::vector<QtDriveBarSpec::Item>& volumes,
                                                  const ConfigChangeDriveValues& config, PathFlavor flavor);
std::vector<QtDriveBarSpec::Item> DriveBarItemsShown(const std::vector<QtDriveBarSpec::Item>& drives,
                                                     const ConfigChangeDriveValues& config,
                                                     const QtDriveBarSpec::Item& documents);
std::wstring DriveMenuRowText(const QtDriveBarSpec::Item& item, const std::wstring& freeSpace);
int DriveBarHolderIndex(const std::vector<QtDriveBarSpec::Item>& items, const std::wstring& path, PathFlavor flavor);
StockIcon DriveBarIconIdForPath(const std::vector<QtDriveBarSpec::Item>& items, const std::wstring& path, PathFlavor flavor);
}
