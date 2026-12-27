// SPDX-FileCopyrightText: 1997-2026 Simon Tatham and contributors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
// Compile the unchanged event facilities with an explicit library lifetime.
#include "../../putty/upstream/callback.c"
#include "../../putty/upstream/timing.c"

bool winscp_event_can_cleanup(void)
{
    return !cbcurr && !cbhead && (!timer_contexts || count234(timer_contexts) == 0);
}
void winscp_event_cleanup(void)
{
    assert(winscp_event_can_cleanup());
    if (timers) {
        struct timer *timer;
        while ((timer = delpos234(timers, 0)) != NULL) sfree(timer);
        freetree234(timers); timers = NULL;
    }
    if (timer_contexts) { freetree234(timer_contexts); timer_contexts = NULL; }
    now = 0; notify_frontend = NULL; notify_ctx = NULL;
}
