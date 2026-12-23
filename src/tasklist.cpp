// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "configuration_profiles.h"

#include "mainwnd.h"
#include "tasklist.h"
#include "plugins.h"
extern "C"
{
#include "shexreg.h"
}
#include "salshlib.h"

#pragma warning(disable : 4074)
#pragma init_seg(compiler) // perform initialization as early as possible

#define NOHANDLES(function) function // defense against HANDLES macro contamination in source code via CheckHnd

CTaskList TaskList;

BOOL FirstInstance_3_or_later = FALSE;

const char* FIRST_SALAMANDER_MUTEX_NAME = "SallyFirstInstance";         // introduced since AS 2.52 beta 1
const wchar_t* LOADSAVE_REGISTRY_MUTEX_NAME = SAL_REG_MUTEX_LOADSAVE_W; // introduced since AS 2.52 beta 1

// handle of the main window (avoid reading MainWindow directly from the control thread)
HWND HSafeMainWindow = NULL;

void RaiseBreakException()
{
#ifndef CALLSTK_DISABLE
    CCallStack stack;
#endif
    RaiseException(OPENSAL_EXCEPTION_BREAK, 0, 0, NULL);
}

#include "common/Win32SalmonClient.h"

namespace
{
DWORD NativeGetSalmonPid(void*)
{
    return sally::salmon::Win32SalmonClient::Instance().SalmonPid();
}

void NativeOnHighlight(void*)
{
    if (HSafeMainWindow != NULL)
        PostMessage(HSafeMainWindow, WM_USER_FLASHWINDOW, 0, 0);
}

void NativeOnBreak(void*)
{
    RaiseBreakException();
}

void NativeOnActivationPending(void*)
{
    if (HSafeMainWindow != NULL)
        PostMessage(HSafeMainWindow, WM_USER_WAKEUP_FROM_IDLE, 0, 0);
}

void NativeOnShellExtPaste(void*)
{
    BOOL sleep = TRUE;
    if (SalShExtSharedMemMutex != NULL)
    {
        WaitForSingleObject(SalShExtSharedMemMutex, INFINITE);
        if (HSafeMainWindow != NULL && SalShExtSharedMemView != NULL &&
            SalShExtSharedMemView->SalamanderMainWnd == (UINT64)(DWORD_PTR)HSafeMainWindow)
        {
            ResetEvent(SalShExtDoPasteEvent);
            sleep = FALSE;
            PostMessage(HSafeMainWindow, WM_USER_SALSHEXT_PASTE, SalShExtSharedMemView->PostMsgIndex, 0);
        }
        ReleaseMutex(SalShExtSharedMemMutex);
    }
    if (sleep)
        Sleep(50);
}
} // namespace

CTaskList::CTaskList() = default;

CTaskList::~CTaskList()
{
    Core.Shutdown();
    if (SalShExtDoPasteEvent != NULL)
        NOHANDLES(CloseHandle(SalShExtDoPasteEvent));
    SalShExtDoPasteEvent = NULL;
}

BOOL CTaskList::Init()
{
    if (WindowsVistaAndLater && SalShExtDoPasteEvent == NULL)
    {
        PSID psidEveryone = NULL;
        PACL paclNewDacl = NULL;
        SECURITY_ATTRIBUTES sa{};
        SECURITY_DESCRIPTOR sd{};
        SECURITY_ATTRIBUTES* saPtr =
            CreateAccessableSecurityAttributes(&sa, &sd, GENERIC_ALL, &psidEveryone, &paclNewDacl);

        wchar_t doPasteEventName[256];
        const wchar_t* shellExtDoPasteEventName =
            SALSHEXT_GetDoPasteEventName(doPasteEventName, _countof(doPasteEventName));
        SalShExtDoPasteEvent = NOHANDLES(CreateEventW(saPtr, TRUE, FALSE, shellExtDoPasteEventName));
        if (SalShExtDoPasteEvent == NULL)
            SalShExtDoPasteEvent =
                NOHANDLES(OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, shellExtDoPasteEventName));
        if (SalShExtDoPasteEvent == NULL)
            TRACE_E("CTaskList::Init(): unable to create event object for communicating with copy-hook shell extension!");

        if (psidEveryone != NULL)
            FreeSid(psidEveryone);
        if (paclNewDacl != NULL)
            LocalFree(paclNewDacl);
    }

    Win32TaskListHooks hooks;
    hooks.getSalmonPid = NativeGetSalmonPid;
    hooks.onHighlight = NativeOnHighlight;
    hooks.onBreak = NativeOnBreak;
    hooks.onActivationPending = NativeOnActivationPending;
    hooks.extraWaitEvent = SalShExtDoPasteEvent;
    hooks.onExtraWaitEvent = NativeOnShellExtPaste;
    return Core.Init(hooks, &FirstInstance_3_or_later);
}

BOOL CTaskList::SetProcessState(DWORD processState, HWND hMainWindow, BOOL* timeouted)
{
    HSafeMainWindow = hMainWindow;
    const BOOL ok = Core.SetProcessState(processState, hMainWindow, timeouted);
    if (!ok && timeouted != NULL && *timeouted)
        TRACE_E("SetProcessState(): WaitForSingleObject failed!");
    return ok;
}

int CTaskList::GetItems(CProcessListItem* items, DWORD* itemsStateUID, BOOL* timeouted)
{
    return Core.GetItems(items, itemsStateUID, timeouted);
}

BOOL CTaskList::FireEvent(DWORD todo, DWORD pid, BOOL* timeouted)
{
    return Core.FireEvent(todo, pid, timeouted);
}

bool CTaskList::HasUnknownProfilePeer()
{
    return Core.HasUnknownProfilePeer();
}

BOOL CTaskList::ActivateRunningInstance(
    const sally::cmdline::CommandLineRequest* request, BOOL* timeouted)
{
    return Core.ActivateRunningInstance(request, MatchesConfigurationProfile, timeouted);
}

void CTaskList::ReleasePendingRequest()
{
    Core.ReleasePendingRequest();
}

BOOL CTaskList::TakePendingActivationRequest(
    DWORD lastRequestUID, sally::cmdline::CommandLineRequest& request)
{
    return Core.TakePendingActivationRequest(lastRequestUID, request);
}
