// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/ActionCallGate.h"
#include "../shared/actions/ForwardedDialogAction.h"
namespace sally::archive_actions
{
inline constexpr unsigned PaletteCommand = 61000;
plugin_actions::ActionCallGate& Calls();
class Call : public plugin_actions::ActionCallGate::Lease
{
public:
    Call() : Lease(Calls()) {}
};
bool Release(bool force);
std::optional<plugin_actions::DialogActionIdentity> Command(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
class DialogActions : public plugin_actions::ForwardedDialogAction
{
public:
    bool Initialize(HWND, plugin_actions::DialogActionWindow::Snapshot);
};
}
