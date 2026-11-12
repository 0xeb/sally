// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dialog_action_window.h"
#include "pictview.rh2"
namespace pictview
{
namespace
{
using Identity = sally::plugin_actions::DialogActionIdentity;
std::optional<Identity> ByCommand(const wchar_t* context, unsigned command)
{
    const auto action = DialogActionForCommand(context, command);
    return action ? std::optional<Identity>{{action->Id, action->Adapter, action->Command}} : std::nullopt;
}
std::optional<Identity> ByAdapter(const wchar_t* context, std::uint64_t adapter)
{
    const auto action = DialogActionForAdapter(context, adapter);
    return action ? std::optional<Identity>{{action->Id, action->Adapter, action->Command}} : std::nullopt;
}
}
bool DialogActionWindow::Initialize(HWND endpoint, const wchar_t* context, const wchar_t* paletteLabel,
    Snapshot snapshot, Availability available, Execution execute, bool fileDialog)
{
    return sally::plugin_actions::DialogActionWindow::Initialize(GetActionConnection(), endpoint, context, paletteLabel,
        CMD_COMMAND_PALETTE, ByCommand, ByAdapter, std::move(snapshot), std::move(available), std::move(execute), fileDialog);
}
}
