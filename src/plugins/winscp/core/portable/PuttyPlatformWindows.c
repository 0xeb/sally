// SPDX-FileCopyrightText: 1997-2026 Simon Tatham and contributors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
// These unchanged platform sources are compiled together so the embedding
// adapter can release their private resources after the last backend closes.
#include "../../putty/upstream/windows/network.c"
#include "../../putty/upstream/windows/select-cli.c"
#include "../../putty/upstream/windows/handle-wait.c"

bool winscp_handle_can_cleanup(void);
HANDLE winscp_handle_ready_event(void);
void winscp_handle_cleanup(void);

bool winscp_platform_can_cleanup(void)
{
    const int waits = handlewaits_tree_real ? count234(handlewaits_tree_real) : 0;
    const bool own_ready_event = waits == 1 && ((HandleWait *)index234(handlewaits_tree_real, 0))->handle == winscp_handle_ready_event();
    return winscp_handle_can_cleanup() && (!sktree || count234(sktree) == 0) &&
        (!winselcli_sockets || count234(winselcli_sockets) == 0) &&
        (waits == 0 || own_ready_event);
}
void winscp_platform_cleanup(void)
{
    assert(winscp_platform_can_cleanup());
    if (handlewaits_tree_real && count234(handlewaits_tree_real)) delete_handle_wait(index234(handlewaits_tree_real, 0));
    winscp_handle_cleanup();
    if (handlewaits_tree_real) { freetree234(handlewaits_tree_real); handlewaits_tree_real = NULL; }
    if (winselcli_sockets) { freetree234(winselcli_sockets); winselcli_sockets = NULL; }
    if (winselcli_event != INVALID_HANDLE_VALUE && winselcli_event != NULL) CloseHandle(winselcli_event);
    winselcli_event = INVALID_HANDLE_VALUE;
    sk_cleanup(); winsock_module = NULL;
#ifndef NO_IPV6
    winsock2_module = wship6_module = NULL;
#endif
}
