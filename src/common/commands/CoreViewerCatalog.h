// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CommandCatalog.h"
#include <string_view>
namespace sally::commands
{
std::vector<Action> CoreViewerActions();
const wchar_t* CoreViewerActionId(unsigned command);
struct CoreViewerDialogAction
{
    const wchar_t* Context;
    const wchar_t* Id;
    unsigned Command;
    unsigned Label;
};
const CoreViewerDialogAction* CoreViewerDialogCommand(std::wstring_view context, unsigned command);
}
