// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

class CSalamanderRegistryAbstract;

namespace pictview
{

inline constexpr int MaxSelectionRatio = 999;
inline constexpr int MaxThumbnailMegapixels = 100000;
inline bool IsValidSelectionRatio(int value) { return value >= 1 && value <= MaxSelectionRatio; }
inline bool IsValidThumbnailMegapixels(int value) { return value >= 0 && value <= MaxThumbnailMegapixels; }

DWORD LoadedConfigurationVersion();

std::vector<std::wstring> GetOfferedCodecExtensions();
void SetOfferedCodecExtensions(const std::vector<std::wstring>& extensions);

void LoadViewerPreferencesConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);
void SaveViewerPreferencesConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);
void LoadCopyToConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);
void SaveCopyToConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);
void LoadRecentHistoryConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);
void SaveRecentHistoryConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry, bool saveEntries = true);
void LoadHistogramConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);
void SaveHistogramConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);
void LoadMetadataDetailsConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);
void SaveMetadataDetailsConfiguration(HKEY regKey, CSalamanderRegistryAbstract* registry);

}
