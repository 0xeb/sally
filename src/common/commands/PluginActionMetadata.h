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

PluginMetadataError ParsePluginActionMetadata(std::string_view json, PluginActionMetadata& result);

PluginMetadataError ValidatePluginActionMetadata(const PluginActionMetadata& metadata);

std::wstring PluginResourceActionId(const std::wstring& ownerKey, const std::wstring& localId);
std::wstring PluginResourceContextId(const std::wstring& ownerKey, const std::wstring& localId);

struct PluginActionSource
{
    std::wstring OwnerKey;
    PluginActionMetadata Metadata;
    std::uint64_t ProviderConnection = 0;
    std::wstring DisplayName;
};

std::shared_ptr<CommandCatalog> AddPluginResourceActions(const CommandCatalog& base, const std::vector<PluginActionSource>& sources);
}
