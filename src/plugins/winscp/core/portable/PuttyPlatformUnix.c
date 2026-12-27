// SPDX-FileCopyrightText: 1997-2026 Simon Tatham and contributors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
// Upstream network/selection sources remain unchanged. Standalone frontends
// exit instead of releasing their empty trees; a reloadable library owns them.
#include "../../putty/upstream/unix/network.c"
#include "../../putty/upstream/unix/uxsel.c"

bool winscp_platform_can_cleanup(void)
{
    return (!sktree || count234(sktree) == 0) && (!fds || count234(fds) == 0);
}
void winscp_platform_cleanup(void)
{
    assert(winscp_platform_can_cleanup());
    sk_cleanup();
    if (sktree) { freetree234(sktree); sktree = NULL; }
    if (fds) { freetree234(fds); fds = NULL; }
}
