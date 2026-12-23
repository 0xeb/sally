// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
namespace sally::wmobile_actions
{
inline constexpr unsigned SetCurrent = 532, Palette = 61000, PaletteLabel = 4090;
plugin_actions::ActionCallGate& Calls();
class AttributeCommands
{
public:
    plugin_actions::DialogActionWindow Window;
    bool Initialize(HWND owner, const wchar_t* paletteLabel);
};
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
}
