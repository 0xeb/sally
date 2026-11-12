// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CommandCatalog.h"

namespace sally::commands
{
enum class FileChoiceKind { View, Edit };
enum class FileChoiceScope { FindResults, MainPanel };
struct FileChoice
{
    FileChoiceKind Kind = FileChoiceKind::View;
    std::wstring Id, Label;
    std::uint32_t Handler = 0;
    std::uint64_t ProviderInstance = 0, ProviderGeneration = 0;
    std::wstring Provider = L"Sally";
    std::uint32_t NativeCommand = 0; // transport only; never part of the durable identity
    bool operator==(const FileChoice& other) const;
};
struct FileChoiceSnapshot
{
    std::uint64_t CatalogueGeneration = 0;
    std::uint64_t SourceRevision = 0;
    std::vector<FileChoice> Entries;
};
// Identity-only adapters have no competing numeric WM_COMMAND owner.
inline constexpr std::uint64_t FileChoiceAdapter = std::uint64_t{1} << 32;
std::wstring FileChoiceActionId(const std::wstring& findChoiceId, FileChoiceScope scope);
// Labels own literal paths/display names; only presentation adds menu markup.
std::wstring FileChoiceMenuText(const std::wstring& label);
std::wstring InternalViewerChoiceId();
std::wstring PluginViewerChoiceId(const std::wstring& owner);
std::wstring ExternalFileChoiceId(FileChoiceKind kind, const std::wstring& command,
    const std::wstring& arguments, const std::wstring& directory);
std::shared_ptr<CommandCatalog> AddFileChoiceActions(const CommandCatalog& base,
    const std::vector<FileChoice>& choices, std::uint32_t viewCommand, std::uint32_t editCommand,
    std::uint32_t viewCategory, std::uint32_t editCategory,
    FileChoiceScope scope = FileChoiceScope::FindResults);
}
