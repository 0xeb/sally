// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "thread_lifetime.h"
namespace pictview
{
ViewerThreadLifetime& ViewerThreads()
{
    static ViewerThreadLifetime threads;
    return threads;
}
}
