// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandCatalog.h"
#include <memory>
#include <optional>
#include <string_view>

namespace sally::commands
{
struct PluginActionContext
{
    std::wstring Id;
    std::wstring Parent;
};

struct PluginResourceAction
{
    Action Definition;
    std::vector<std::uint32_t> AliasResources;
    // Alternative to an endpoint adapter. Context "main" and default scope
    // "main.panel" map to the host, never a provider-owned window context.
    // The stable profile identity stays plugin.menu.<owner>.command-<signed id>.
    std::optional<std::int32_t> MenuCommand;
};

struct PluginActionMetadata
{
    std::vector<PluginActionContext> Contexts;
    std::vector<PluginResourceAction> Actions;
};

enum class PluginMetadataError
{
    None, TooLarge, InvalidJson, UnsupportedVersion, InvalidSchema,
    InvalidIdentity, DuplicateIdentity, InvalidContext, InvalidBinding, InvalidResource
};

// Named UTF-8 byte-protocol adapter for the declarative RCDATA resource. Stable
// IDs are ASCII; visible strings are localized resource references. No DLL code
// executes here and no byte-encoded text escapes into the owned core model.
PluginMetadataError ParsePluginActionMetadata(std::string_view json, PluginActionMetadata& result);

// Structural validation is also shared by in-memory/dynamic metadata adapters.
PluginMetadataError ValidatePluginActionMetadata(const PluginActionMetadata& metadata);

std::wstring PluginResourceActionId(const std::wstring& ownerKey, const std::wstring& localId);
std::wstring PluginResourceContextId(const std::wstring& ownerKey, const std::wstring& localId);

struct PluginActionSource
{
    std::wstring OwnerKey;
    PluginActionMetadata Metadata;
    // Host-only mapping identity, never persisted or passed through the C ABI.
    // Zero denotes static data-only discovery; a live source must match the
    // configured owner's current connection before its dynamic rows are reused.
    std::uint64_t ProviderConnection = 0;
    std::wstring DisplayName; // copied configured plugin name, never the DLL identity
};

// Each resource has local IDs. The host scopes them by the same canonical DLL
// identity used for legacy menus, then copies contexts and actions into a new
// catalogue. The input/base remain intact if any source fails validation.
std::shared_ptr<CommandCatalog> AddPluginResourceActions(const CommandCatalog& base, const std::vector<PluginActionSource>& sources);
}
