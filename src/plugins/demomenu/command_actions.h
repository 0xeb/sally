// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#pragma push_macro("new")
#undef new
#include "../shared/actions/ActionCallGate.h"
#include "../shared/actions/ActionConnection.h"
#pragma pop_macro("new")
namespace sally::demo_menu_actions
{
plugin_actions::ActionCallGate& Calls();
}
