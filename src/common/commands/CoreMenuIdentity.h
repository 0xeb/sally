// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../../resource.rh2"

namespace sally::commands
{
    inline const wchar_t* StableMainMenuId(unsigned command)
    {
        switch (command)
        {
#define CORE_MENU_ACTION(commandId, actionId) case commandId: return actionId;
#include "CoreMenuActions.inc"
#undef CORE_MENU_ACTION
        default: return nullptr;
        }
    }
}
