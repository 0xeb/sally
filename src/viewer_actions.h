// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <memory>
#include <functional>
namespace sally::plugin_actions { class DialogActionWindow; }
// The dialog must belong to a live viewer on this UI thread. Missing main action
// service keeps a host without it working; a connected registration failure fails closed.
std::function<bool()> ViewerEnumerationContinuation(HWND window);
bool InitializeViewerDialogActions(HWND window, unsigned resource,
    std::shared_ptr<sally::plugin_actions::DialogActionWindow>& actions, unsigned& forward);
