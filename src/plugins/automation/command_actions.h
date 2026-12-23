// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
#include "action_lifetime.h"
namespace sally::automation_actions
{
inline constexpr unsigned NewDirectory = 61001, EditDirectory = 61002, RemoveScriptDirectory = 61003,
    MoveUp = 61004, MoveDown = 61005, Browse = 40013, SallyDirectory = 40014, Environment = 40015,
    Palette = 61009, PaletteLabel = 4090;
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
}
