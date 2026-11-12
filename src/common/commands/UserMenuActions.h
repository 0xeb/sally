// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CommandCatalog.h"

namespace sally::commands
{
enum class UserMenuNode { Command, SubmenuBegin, SubmenuEnd, Separator };
struct UserMenuChoice
{
    UserMenuNode Type = UserMenuNode::Command;
    std::wstring Id, Label, Command, Arguments, Directory;
    bool ThroughShell = false, CloseShell = false, UseWindow = false;
    bool operator==(const UserMenuChoice& other) const;
};
struct UserMenuFile
{
    std::wstring Path, Name;
    bool IsDirectory = false;
};
inline constexpr std::uint64_t UserMenuChoiceAdapter = std::uint64_t{1} << 33;
// Execution identity excludes labels, icons, hierarchy and runtime ordinals.
// Arguments/templates are case-sensitive opaque text, not Windows path keys.
enum class UserMenuScope { FindResults, MainPanel };
std::wstring UserMenuChoiceId(const UserMenuChoice& choice, UserMenuScope scope = UserMenuScope::FindResults);
std::shared_ptr<CommandCatalog> AddUserMenuActions(const CommandCatalog& base,
    const std::vector<UserMenuChoice>& rows, std::uint32_t command, std::uint32_t category,
    UserMenuScope scope = UserMenuScope::FindResults);
}
