// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "command_actions.h"

struct CCompareOptions;

namespace sally::filecomp
{
bool RefreshEncodingActions(HWND window, class DialogActions* actions) noexcept;
inline bool RefreshEncodingActions(HWND window, class DialogActions& actions) noexcept { return RefreshEncodingActions(window, &actions); }
void AppendEncodingFields(plugin_actions::ActionState::Fields& fields, const CCompareOptions& options);

class DialogActions
{
public:
    plugin_actions::DialogActionWindow Window;
    bool Initialize(HWND window, const wchar_t* context, const wchar_t* label,
        plugin_actions::DialogActionWindow::Snapshot snapshot,
        plugin_actions::DialogActionWindow::Availability available = {});
    bool Route(unsigned command);
    bool Executing() const { return Forward != 0; }
    const wchar_t* ContextValue() const { return Context; }
private:
    HWND Owner = nullptr;
    const wchar_t* Context = nullptr;
    unsigned Forward = 0;
    bool Consumed = false;
};
}
