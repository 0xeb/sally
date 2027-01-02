// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <cstddef>
#include <functional>

#include "common/ActivationIpcProtocol.h"
#include "common/CommandLineParser.h"

#define MAX_TL_ITEMS 500

#define TASKLIST_TODO_HIGHLIGHT 1
#define TASKLIST_TODO_BREAK 2
#define TASKLIST_TODO_TERMINATE 3
#define TASKLIST_TODO_ACTIVATE 4

#define TASKLIST_TODO_TIMEOUT 5000

#define PROCESS_STATE_STARTING 1
#define PROCESS_STATE_RUNNING 2
#define PROCESS_STATE_ENDING 3

#ifndef SALLY_EXCEPTION_BREAK
#define SALLY_EXCEPTION_BREAK 0xE0EA4322u
#endif

#pragma pack(push, enter_include_win32_tasklist_core)
#pragma pack(4)

struct CProcessListItem
{
    DWORD PID;
    SYSTEMTIME StartTime;
    DWORD IntegrityLevel;
    BYTE SID_MD5[16];
    DWORD ProcessState;
    UINT64 HMainWindow;
    DWORD SalmonPID;

    CProcessListItem()
    {
        ZeroMemory(this, sizeof(*this));
    }
};

struct CProcessList
{
    DWORD Magic;
    DWORD Version;
    DWORD StructSize;

    DWORD ItemsCount;
    DWORD ItemsStateUID;
    CProcessListItem Items[MAX_TL_ITEMS];

    DWORD Todo;
    DWORD TodoUID;
    DWORD TodoTimestamp;
    DWORD PID;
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

    void SetHooks(const Win32TaskListHooks& hooks);

    int GetItems(CProcessListItem* items, DWORD* itemsStateUID, BOOL* timeouted = nullptr);
    bool HasUnknownProfilePeer();
    BOOL FireEvent(DWORD todo, DWORD pid, BOOL* timeouted = nullptr);
    BOOL ActivateRunningInstance(const sally::cmdline::CommandLineRequest* request,
                                 const std::function<bool(HWND, DWORD)>& matchesProfile,
                                 BOOL* timeouted = nullptr);

    BOOL TakePendingActivationRequest(DWORD lastRequestUID,
                                      sally::cmdline::CommandLineRequest& request);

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
