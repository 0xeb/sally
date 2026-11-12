// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
namespace sally::filecomp
{
inline constexpr unsigned PaletteCommand = 61000;
inline constexpr unsigned CloseMessage = WM_APP + 0x305;
struct ActionDefinition
{
    const wchar_t* Id;
    std::uint64_t Adapter;
    unsigned Command;
    unsigned Label;
};
const ActionDefinition* ActionForCommand(unsigned command);
std::optional<plugin_actions::DialogActionIdentity> ContextCommand(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> ContextAdapter(const wchar_t*, std::uint64_t);
}
