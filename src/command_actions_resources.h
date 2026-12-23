// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/commands/PluginActionMetadata.h"
#include "common/SalStringSource.h"
#include <windows.h>
#include <filesystem>
#include <map>
#include <string>

namespace sally::commands
{
enum class PluginResourceStatus
{
    Loaded, Missing, FileError, InvalidMetadata, MissingString, InvalidString
};

struct PluginResourceResult
{
    PluginResourceStatus Status = PluginResourceStatus::Missing;
    PluginMetadataError MetadataError = PluginMetadataError::None;
    std::uint32_t SystemError = 0;
};

PluginResourceResult ReadPluginActionResources(const std::wstring& path, std::uint16_t language, PluginActionMetadata& result,
                                               SalLanguageCatalogProvider catalogs = nullptr);

PluginResourceResult ReadPluginActionResourcesCapturing(const std::wstring& path, std::uint16_t language, PluginActionMetadata& result,
                                                        SalLanguageCatalogProvider catalogs, bool& declared, std::string& declaration,
                                                        std::map<std::uint32_t, std::wstring>& texts);

void PluginActionCatalogPaths(const std::wstring& path, std::uint16_t language, std::filesystem::path& english,
                              std::filesystem::path& translated);

PluginResourceStatus ResolvePluginActionResourceText(HMODULE module, std::uint16_t language,
                                                     PluginActionMetadata& metadata, std::size_t firstAction = 0, const ISalStringSource* catalog = nullptr,
                                                     std::map<std::uint32_t, std::wstring>* resolved = nullptr);
}
