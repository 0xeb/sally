// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <cstddef>
#include <functional>

#include "common/ActivationIpcProtocol.h"
#include "common/CommandLineParser.h"

// Shared memory layout for Sally v2 process discovery and control across all Sally
// instances (native and Qt) in the local session.
#define MAX_TL_ITEMS 500 // maximum number of items in shared memory, cannot be changed!

#define TASKLIST_TODO_HIGHLIGHT 1 // the window of the process given in 'PID' should be highlighted
#define TASKLIST_TODO_BREAK 2     // the process given in 'PID' should be broken
#define TASKLIST_TODO_TERMINATE 3 // the process given in 'PID' should be terminated
#define TASKLIST_TODO_ACTIVATE 4  // the process given in 'PID' should be activated

#define TASKLIST_TODO_TIMEOUT 5000 // 5 seconds for processes to process todo

#define PROCESS_STATE_STARTING 1 // our process is starting, main window does not exist yet
#define PROCESS_STATE_RUNNING 2  // our process is running, we have a main window
#define PROCESS_STATE_ENDING 3   // our process is ending, we no longer have a main window

#ifndef SALLY_EXCEPTION_BREAK
#define SALLY_EXCEPTION_BREAK 0xE0EA4322u
#endif

#pragma pack(push, enter_include_win32_tasklist_core)
#pragma pack(4)

// WARNING: x64 and x86 processes communicate via this structure; keep fixed-width fields only.
struct CProcessListItem
{
    DWORD PID;            // ProcessID, unique during process lifetime, then can be reused
    SYSTEMTIME StartTime; // when the process started (local time)
    DWORD IntegrityLevel; // process Integrity Level, distinguishes privilege levels
    BYTE SID_MD5[16];     // MD5 of process user SID, distinguishes users
    DWORD ProcessState;   // Sally state, see PROCESS_STATE_xxx
    UINT64 HMainWindow;   // (x64 friendly) main window handle, if already/still exists
    DWORD SalmonPID;      // ProcessID of Salmon, so the breaking process can allow SetForegroundWindow

    CProcessListItem()
    {
        ZeroMemory(this, sizeof(*this));
    }
};

// Sally v2 process discovery/control record. Fixed list remains pointer-free;
// variable activation text lives in a request-sized mapping referenced by ActivationRequest.
struct CProcessList
{
    DWORD Magic;
    DWORD Version;
    DWORD StructSize;

    DWORD ItemsCount;    // number of valid items in Items array
    DWORD ItemsStateUID; // "version" of Items list; increases with each change
    CProcessListItem Items[MAX_TL_ITEMS];

    DWORD Todo;                           // one of TASKLIST_TODO_* values
    DWORD TodoUID;                        // order of sent request, increases for each request
    DWORD TodoTimestamp;                  // GetTickCount() value when Todo request was created
    DWORD PID;                            // PID for which to perform Todo action
    CActivationRequestRef ActivationRequest;
};

static_assert(sizeof(CProcessListItem) == 56,
              "process-list item must be identical in x86 and x64");
static_assert(offsetof(CProcessListItem, HMainWindow) == 44,
              "process-list handle offset drift");
static_assert(offsetof(CProcessList, Items) == 20,
              "process-list item-array offset drift");
static_assert(offsetof(CProcessList, ActivationRequest) == 28036,
              "activation-reference offset drift");
static_assert(sizeof(CProcessList) == 28068,
              "process-list control ABI drift");

#pragma pack(pop, enter_include_win32_tasklist_core)

struct Win32TaskListHooks
{
    DWORD (*getSalmonPid)(void* ctx) = nullptr;
    void (*onHighlight)(void* ctx) = nullptr;
    void (*onBreak)(void* ctx) = nullptr;
    void (*onActivationPending)(void* ctx) = nullptr;
    HANDLE extraWaitEvent = nullptr;
    void (*onExtraWaitEvent)(void* ctx) = nullptr;
    void* context = nullptr;
};

class Win32TaskListCore
{
public:
    Win32TaskListCore();
    ~Win32TaskListCore();

    Win32TaskListCore(const Win32TaskListCore&) = delete;
    Win32TaskListCore& operator=(const Win32TaskListCore&) = delete;

    static CProcessListItem MakeCurrentItem(DWORD salmonPid = 0);
    [[noreturn]] static void TerminateCurrentProcess(UINT exitCode);

    BOOL Init(const Win32TaskListHooks& hooks, BOOL* firstInstanceOut = nullptr);
    void Shutdown();
    BOOL IsInitialized() const { return ok_; }

    // Update callbacks after Init (e.g. once the main frame is constructed).
    void SetHooks(const Win32TaskListHooks& hooks);

    int GetItems(CProcessListItem* items, DWORD* itemsStateUID, BOOL* timeouted = nullptr);
    bool HasUnknownProfilePeer();
    BOOL FireEvent(DWORD todo, DWORD pid, BOOL* timeouted = nullptr);
    BOOL ActivateRunningInstance(const sally::cmdline::CommandLineRequest* request,
                                 const std::function<bool(HWND, DWORD)>& matchesProfile,
                                 BOOL* timeouted = nullptr);

    // Native main-thread handoff: copies and acknowledges a fresh, unexpired request immediately.
    BOOL TakePendingActivationRequest(DWORD lastRequestUID,
                                      sally::cmdline::CommandLineRequest& request);

    // Conditional main-thread handoff (Qt): invokes 'take(request)' outside the lock and
    // acknowledges only when 'take' returns true (leaving busy requests pending for retry).
    BOOL TryConsumePendingActivationRequest(
        DWORD& lastRequestUID,
        const std::function<bool(const sally::cmdline::CommandLineRequest&)>& take);
    BOOL HasPendingActivationRequest(DWORD lastRequestUID);

    BOOL SetProcessState(DWORD processState, HWND hMainWindow, BOOL* timeouted = nullptr);
    BOOL SetSalmonPid(DWORD salmonPid, BOOL* timeouted = nullptr);
    void ReleasePendingRequest();

private:
    BOOL RemoveKilledItems(BOOL* changed);
    static DWORD WINAPI ControlThreadProc(void* param);

    HANDLE fmo_ = nullptr;
    CProcessList* processList_ = nullptr;
    HANDLE fmoMutex_ = nullptr;
    HANDLE event_ = nullptr;
    HANDLE eventProcessed_ = nullptr;
    HANDLE activationDispatchMutex_ = nullptr;
    HANDLE firstInstanceMutex_ = nullptr;
    HANDLE terminateEvent_ = nullptr;
    HANDLE controlThread_ = nullptr;
    BOOL ok_ = FALSE;

    CRITICAL_SECTION hooksCS_{};
    Win32TaskListHooks hooks_{};

    CRITICAL_SECTION commandLineParamsCS_{};
    sally::cmdline::CommandLineRequest* pendingCommandLineRequest_ = nullptr;
    HANDLE commandLineParamsProcessed_ = nullptr;
};
