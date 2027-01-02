// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConfigAppearance.h"
#include "ConfigChangeDrive.h"
#include "ConfigConfirmations.h"
#include "ConfigDrives.h"
#include "ConfigGeneral.h"
#include "ConfigHotPaths.h"
#include "ConfigMainWindow.h"
#include "ConfigPanels.h"
#include "ConfigRecycle.h"
#include "IRegistry.h"
#include "PaneCompareDirs.h"
#include "PaneFileList.h"
#include "find/FindIgnore.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace sally::config
{

void ReadGeneralSettings(IRegistry& registry, HKEY configKey, ConfigGeneralValues& values);
void WriteGeneralSettings(IRegistry& registry, HKEY configKey, const ConfigGeneralValues& values);

void ReadPanelsSettings(IRegistry& registry, HKEY configKey, ConfigPanelsValues& values);
void WritePanelsSettings(IRegistry& registry, HKEY configKey, const ConfigPanelsValues& values);

void ReadAppearanceSettings(IRegistry& registry, HKEY configKey, ConfigAppearanceValues& values);
void WriteAppearanceSettings(IRegistry& registry, HKEY configKey, const ConfigAppearanceValues& values);

void ReadMainWindowSettings(IRegistry& registry, HKEY configKey, ConfigMainWindowValues& values);
void WriteMainWindowSettings(IRegistry& registry, HKEY configKey, const ConfigMainWindowValues& values);

void ReadChangeDriveSettings(IRegistry& registry, HKEY configKey, ConfigChangeDriveValues& values);
void WriteChangeDriveSettings(IRegistry& registry, HKEY configKey, const ConfigChangeDriveValues& values);

void ReadRecycleSettings(IRegistry& registry, HKEY configKey, ConfigRecycleValues& values);
void WriteRecycleSettings(IRegistry& registry, HKEY configKey, const ConfigRecycleValues& values);

void ReadDrivesSettings(IRegistry& registry, HKEY root, HKEY configKey, DWORD configVersion,
                        bool caseInsensitivePaths,
                        const std::function<bool(std::wstring&)>& documentsDir,
                        ConfigDrivesValues& values);
void WriteDrivesSettings(IRegistry& registry, HKEY root, HKEY configKey, const ConfigDrivesValues& values);

void ReadConfirmationsSettings(IRegistry& registry, HKEY configKey, ConfigConfirmationsValues& values);
void WriteConfirmationsSettings(IRegistry& registry, HKEY configKey, const ConfigConfirmationsValues& values);

void ReadCompareDirsSettings(IRegistry& registry, HKEY configKey, PaneCompareDirsOptions& values);
void WriteCompareDirsSettings(IRegistry& registry, HKEY configKey, const PaneCompareDirsOptions& values);

void ReadMakeFileListSettings(IRegistry& registry, HKEY configKey, PaneFileListKept& values);
void WriteMakeFileListSettings(IRegistry& registry, HKEY configKey, const PaneFileListKept& values,
                               bool clearHistory);

bool ReadFindIgnoreSettings(IRegistry& registry, HKEY configKey, std::vector<sally::find::FindIgnoreEntry>& entries);
void WriteFindIgnoreSettings(IRegistry& registry, HKEY configKey,
                             const std::vector<sally::find::FindIgnoreEntry>& entries);

std::vector<std::pair<std::wstring, std::wstring>> ReadDefaultDirectoriesSettings(IRegistry& registry, HKEY root);

}
