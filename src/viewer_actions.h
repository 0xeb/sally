// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <memory>
#include <functional>
namespace sally::plugin_actions { class DialogActionWindow; }
std::function<bool()> ViewerEnumerationContinuation(HWND window);
bool InitializeViewerDialogActions(HWND window, unsigned resource,
    std::shared_ptr<sally::plugin_actions::DialogActionWindow>& actions, unsigned& forward);
