// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#pragma push_macro("new")
#undef new
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
#pragma pop_macro("new")

namespace sally::undelete_actions
{
inline constexpr unsigned Palette = 61900, PaletteLabel = 4090;
plugin_actions::ActionCallGate& Calls();
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
}

// Every native owner retains admission through its C++ frame, including progress
// dialogs with protected cancellation and no independently executable commands.
class CActionDialog : public CDialog
{
public:
    using CDialog::CDialog;
    INT_PTR Execute() { return Admission ? CDialog::Execute() : -1; }
    HWND Create() { return Admission ? CDialog::Create() : nullptr; }

protected:
    sally::plugin_actions::ActionCallGate::Lease Admission{sally::undelete_actions::Calls()};
    sally::plugin_actions::DialogActionWindow Commands;
    unsigned ForwardedAction = 0;
    SallyActionStatusV1 ActionResult = SALLY_ACTION_OK;
    void InitializeActions();
    bool RouteAction(UINT message, WPARAM command);
    sally::plugin_actions::ActionState::Fields ActionSnapshot();
    INT_PTR DialogProc(UINT message, WPARAM command, LPARAM parameter) override;
};
