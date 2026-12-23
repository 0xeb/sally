// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>

#include "common/Win32TaskListCore.h"

//
// ****************************************************************************

// TRUE = first running instance of version 3.0 or newer
// determined based on mutex in the global namespace, so it is visible with mutexes
// from other sessions (remote desktop, fast user switching)
extern BOOL FirstInstance_3_or_later;

class CTaskList
{
protected:
    Win32TaskListCore Core;

public:
    CTaskList();
    ~CTaskList();

    BOOL Init();

    // fills task-list items; items - array of at least MAX_TL_ITEMS CProcessListItem structs, returns item count
    // 'items' may be NULL if we only care about 'itemsStateUID'
    // returns "version" of process list; version increases with every list change (item added/removed)
    // used by dialog as info to refresh the list; 'itemsStateUID' can be NULL
    // if 'timeouted' is not NULL, sets whether failure was caused by timeout waiting for shared memory
    int GetItems(CProcessListItem* items, DWORD* itemsStateUID, BOOL* timeouted = NULL);
    // Older peers cannot advertise which registry root they own. Destructive profile
    // operations fail closed while one might be using a named profile.
    bool HasUnknownProfilePeer();

    // asks process 'pid' to perform action per 'todo' (except TASKLIST_TODO_ACTIVATE)
    // if 'timeouted' is not NULL, sets whether failure was caused by timeout waiting for shared memory
    BOOL FireEvent(DWORD todo, DWORD pid, BOOL* timeouted = NULL);

    // if 'timeouted' is not NULL, sets whether failure was caused by timeout waiting for shared memory
    BOOL ActivateRunningInstance(const sally::cmdline::CommandLineRequest* request,
                                 BOOL* timeouted = NULL);

    // Main-thread handoff from the control thread. Copies dynamic owners while
    // holding the private lock, acknowledges only a fresh, unexpired request.
    BOOL TakePendingActivationRequest(DWORD lastRequestUID,
                                      sally::cmdline::CommandLineRequest& request);

    // finds us in process list and sets 'ProcessState' and 'HMainWindow'; returns TRUE on success, otherwise FALSE
    // if 'timeouted' is not NULL, sets whether failure was caused by timeout waiting for shared memory
    BOOL SetProcessState(DWORD processState, HWND hMainWindow, BOOL* timeouted = NULL);

    // Releases the dynamic activation-request owner while the main thread is still running.
    // ~CTaskList also does this, but 'TaskList' is a compiler-group global and is therefore
    // destroyed AFTER the heap leak checker in common/heap.cpp has taken its final checkpoint.
    void ReleasePendingRequest();
};

extern CTaskList TaskList;
