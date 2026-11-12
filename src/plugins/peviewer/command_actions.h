// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
namespace sally::peviewer
{
constexpr unsigned PaletteCommand = 61000;
std::optional<plugin_actions::DialogActionIdentity> ActionForCommand(const wchar_t*, unsigned command);
std::optional<plugin_actions::DialogActionIdentity> ActionForAdapter(const wchar_t*, std::uint64_t adapter);
}
