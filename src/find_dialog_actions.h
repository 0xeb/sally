// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "plugins/shared/actions/DialogActionWindow.h"
#include "common/commands/ActionDispatcher.h"
#include <array>

namespace sally::commands
{
class NativePluginActionService;
struct FindDialogActionSource;
std::shared_ptr<FindDialogActionSource> AttachFindDialogActionSource(HWND window,
    std::shared_ptr<NativePluginActionService> service,
    std::function<std::array<std::uint64_t, 8>()> capture, std::function<std::shared_ptr<void>()> hold,
    std::function<Origin()> revision = {});
void CloseFindDialogActionSource(std::shared_ptr<FindDialogActionSource>& source);
Origin FindDialogParentRevision(HWND window);
std::optional<Origin> FindDialogInvocationOrigin(HWND window, const plugin_actions::DialogActionWindow& actions);
bool InitializeFindDialogActions(HWND window, const wchar_t* context,
    std::shared_ptr<plugin_actions::DialogActionWindow>& actions, unsigned& forward,
    plugin_actions::DialogActionWindow::Snapshot snapshot = {},
    plugin_actions::DialogActionWindow::Availability available = {},
    plugin_actions::DialogActionWindow::Execution execute = {}, HWND list = nullptr);
}
