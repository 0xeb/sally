// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
namespace sally::mmviewer
{
constexpr unsigned PaletteCommand = 61000;
struct ActionDefinition { const wchar_t* Id; std::uint64_t Adapter; unsigned Command, Label; bool Source; };
const ActionDefinition* ActionForCommand(unsigned command);
std::optional<plugin_actions::DialogActionIdentity> ContextCommand(const wchar_t* context, unsigned command);
std::optional<plugin_actions::DialogActionIdentity> ContextAdapter(const wchar_t* context, std::uint64_t adapter);
}
