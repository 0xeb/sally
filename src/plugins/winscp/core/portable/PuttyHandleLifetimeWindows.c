// SPDX-FileCopyrightText: 1997-2026 Simon Tatham and contributors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
// Compile the pinned pipe implementation unchanged, retaining join handles and
// tracking each allocation until both its owner and worker have retired.
#include "putty.h"

typedef struct WinscpPipeOwner {
    void *data;
    unsigned workers;
    bool retired;
    struct WinscpPipeOwner *next;
} WinscpPipeOwner;
typedef struct WinscpPipeThread {
    HANDLE handle;
    WinscpPipeOwner *owner;
    struct WinscpPipeThread *next;
} WinscpPipeThread;
static WinscpPipeThread *pipe_threads;
static WinscpPipeOwner *pipe_owners;

static HANDLE WINAPI start_pipe_thread(LPSECURITY_ATTRIBUTES, SIZE_T,
    LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
static void *new_pipe_owner(size_t size);
static void free_pipe_owner(void *owner);
static void reap_pipe_threads(void);

#undef snew
#undef sfree
#define snew(type) ((type *)new_pipe_owner(sizeof(type)))
#define sfree free_pipe_owner
#define CreateThread start_pipe_thread
#define handle_free retire_pipe_owner
#include "../../putty/upstream/windows/handle-io.c"
#undef handle_free
#undef CreateThread
#undef snew
#undef sfree
#define snew(type) ((type *)snmalloc(1, sizeof(type), 0))
#define sfree safefree

static WinscpPipeOwner *find_pipe_owner(void *data)
{
    for (WinscpPipeOwner *at = pipe_owners; at; at = at->next)
        if (at->data == data) return at;
    unreachable("a pipe owner was not registered");
}
static void forget_pipe_owner(WinscpPipeOwner *owner)
{
    WinscpPipeOwner **at = &pipe_owners;
    while (*at != owner) { assert(*at); at = &(*at)->next; }
    *at = owner->next; sfree(owner);
}
static void *new_pipe_owner(size_t size)
{
    assert(size == sizeof(struct handle));
    WinscpPipeOwner *owner = snew(WinscpPipeOwner);
    owner->data = smalloc(size); owner->workers = 0; owner->retired = false;
    owner->next = pipe_owners; pipe_owners = owner;
    return owner->data;
}
static void free_pipe_owner(void *data)
{
    WinscpPipeOwner *owner = find_pipe_owner(data);
    owner->data = NULL; sfree(data);
    if (!owner->workers) forget_pipe_owner(owner);
}
static void reap_pipe_threads(void)
{
    WinscpPipeThread **at = &pipe_threads;
    while (*at) {
        WinscpPipeThread *thread = *at;
        if (WaitForSingleObject(thread->handle, 0) != WAIT_OBJECT_0) {
            at = &thread->next; continue;
        }
        *at = thread->next; CloseHandle(thread->handle);
        WinscpPipeOwner *owner = thread->owner;
        assert(owner->workers); --owner->workers; sfree(thread);
        if (!owner->workers) {
            if (!owner->data) forget_pipe_owner(owner);
            else if (owner->retired) {
                // EOF/error workers may return without the second ready
                // notification expected by upstream's moribund handshake.
                // Joining proves that no thread can touch this owner again.
                handle_destroy((struct handle *)owner->data);
            }
        }
    }
}
static HANDLE WINAPI start_pipe_thread(LPSECURITY_ATTRIBUTES security, SIZE_T stack,
    LPTHREAD_START_ROUTINE function, LPVOID context, DWORD flags, LPDWORD identifier)
{
    reap_pipe_threads();
    WinscpPipeOwner *owner = NULL;
    for (WinscpPipeOwner *at = pipe_owners; at; at = at->next)
        if (at->data && &((struct handle *)at->data)->u.g == context) { owner = at; break; }
    assert(owner);
    HANDLE thread = CreateThread(security, stack, function, context, flags, identifier);
    if (thread) {
        WinscpPipeThread *entry = snew(WinscpPipeThread);
        ++owner->workers; entry->owner = owner; entry->handle = thread;
        entry->next = pipe_threads; pipe_threads = entry;
    }
    // Both pinned callers only close a non-null return value. This adapter
    // owns the original handle instead, until joining the worker above.
    // Avoid a second handle and its fallible duplication entirely.
    return NULL;
}
void handle_free(struct handle *handle)
{
    WinscpPipeOwner *owner = find_pipe_owner(handle);
    owner->retired = true;
    if (!owner->workers) { handle_destroy(handle); return; }
    // Suppress client callbacks before cancellation makes a read ready.
    retire_pipe_owner(handle);
    for (WinscpPipeThread *at = pipe_threads; at; at = at->next)
        if (at->owner == owner) CancelSynchronousIo(at->handle);
}
bool winscp_handle_can_cleanup(void)
{
    reap_pipe_threads();
    return !pipe_owners && !pipe_threads;
}
HANDLE winscp_handle_ready_event(void) { return ready_event; }
void winscp_handle_cleanup(void)
{
    assert(winscp_handle_can_cleanup());
    if (ready_event != INVALID_HANDLE_VALUE) {
        assert(ready_head->next == ready_head && ready_head->prev == ready_head);
        CloseHandle(ready_event); ready_event = INVALID_HANDLE_VALUE;
        DeleteCriticalSection(ready_critsec);
    }
}
