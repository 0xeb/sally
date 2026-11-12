// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "common/commands/KeyBindings.h"

namespace sally::commands
{
class CoreActionHost;
void ShowKeyboardEditor(HWND owner, CoreActionHost& host, const std::wstring& action = {},
    const std::vector<Chord>& reservedShellChords = {});
}
