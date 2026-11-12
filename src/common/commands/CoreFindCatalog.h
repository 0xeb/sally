// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CommandCatalog.h"
#include <string_view>
namespace sally::commands
{
std::vector<Action> CoreFindActions();
inline constexpr unsigned FindListNew = 0xe8d0;
inline constexpr unsigned FindListRename = 0xe8d1;
inline constexpr unsigned FindListDelete = 0xe8d2;
inline constexpr unsigned FindListUp = 0xe8d3;
inline constexpr unsigned FindListDown = 0xe8d4;
struct CoreFindDialogAction
{
    const wchar_t* Context;
    const wchar_t* Id;
    unsigned Command, Label, Category;
};
const CoreFindDialogAction* CoreFindDialogCommand(std::wstring_view context, unsigned command);
// Only standard Find operations converge here; extension verbs remain external.
const wchar_t* CoreFindShellAction(std::wstring_view canonicalVerb);
}
