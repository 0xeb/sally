// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CommandCatalog.h"

namespace sally::commands
{
struct SavedFindDefinition
{
    std::wstring Named, Location, Content;
    std::vector<std::uint64_t> Values;
};
struct SavedFindAction
{
    std::wstring Id, Label;
    bool AutoLoad = false;
};
inline constexpr std::uint64_t SavedFindActionAdapter = std::uint64_t{1} << 34;
// Content identity survives renaming/reordering and old-host profile round trips
// without adding fields to the legacy preset records. Changed definitions retain
// their old assignments as unknown records instead of silently retargeting them.
std::wstring SavedFindActionId(const SavedFindDefinition& definition);
std::shared_ptr<CommandCatalog> AddSavedFindActions(const CommandCatalog& base,
    const std::vector<SavedFindAction>& rows, std::uint32_t category);
}
