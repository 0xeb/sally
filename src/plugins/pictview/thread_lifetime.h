// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/ThreadLifetime.h"
namespace pictview
{
using ViewerThreadLifetime = sally::plugin_actions::ViewerThreadLifetime;
ViewerThreadLifetime& ViewerThreads();
}
