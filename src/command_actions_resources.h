// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/commands/PluginActionMetadata.h"
#include <windows.h>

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

// Native resource adapter: maps a DLL as data/image resources only. Neither
// DllMain, legacy connection nor optional bridge code runs during discovery.
// The result owns metadata and localized UTF-16 before the mapping is released.
// Failure leaves the caller's previous metadata intact. Missing is compatible
// with SDK 109 plugins that have no optional resource.
PluginResourceResult ReadPluginActionResources(const std::wstring& path, std::uint16_t language, PluginActionMetadata& result);

// The caller pins an already loaded module. Existing owned text wins; resolving
// only newly added rows avoids duplicating the static declaration's aliases.
PluginResourceStatus ResolvePluginActionResourceText(HMODULE module, std::uint16_t language,
    PluginActionMetadata& metadata, std::size_t firstAction = 0);
}
