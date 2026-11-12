// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "dialog_action_endpoint.h"
#include "dialog_command_state.h"
#include "../shared/actions/DialogActionWindow.h"

namespace pictview
{
class DialogActionWindow : public sally::plugin_actions::DialogActionWindow
{
public:
    bool Initialize(HWND endpoint, const wchar_t* context, const wchar_t* paletteLabel,
        Snapshot snapshot, Availability available, Execution execute, bool fileDialog = false);
};
}
