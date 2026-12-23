// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/Win32TaskListCore.h"

#include "common/IProcess.h"
#include "common/InstanceNamespace.h"
#include "md5.h"

#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace
{
const char* const kFirstSallyMutexName = "SallyFirstInstance";

SECURITY_ATTRIBUTES* CreateAccessibleSecurityAttributes(
    SECURITY_ATTRIBUTES* sa, SECURITY_DESCRIPTOR* sd, DWORD allowedAccessMask,
    PSID* psidEveryone, PACL* paclNewDacl)
{
    SID_IDENTIFIER_AUTHORITY siaWorld = SECURITY_WORLD_SID_AUTHORITY;
    *psidEveryone = nullptr;
    *paclNewDacl = nullptr;

    if (!AllocateAndInitializeSid(&siaWorld, 1, SECURITY_WORLD_RID, 0, 0, 0, 0, 0, 0, 0, psidEveryone))
        return nullptr;

    const int aclSize = GetLengthSid(*psidEveryone) * 2 +
                        static_cast<int>(sizeof(ACCESS_ALLOWED_ACE) + sizeof(ACCESS_DENIED_ACE) + sizeof(ACL));
    *paclNewDacl = static_cast<PACL>(LocalAlloc(LPTR, aclSize));
    if (*paclNewDacl == nullptr ||
        !InitializeAcl(*paclNewDacl, aclSize, ACL_REVISION) ||
        !AddAccessDeniedAce(*paclNewDacl, ACL_REVISION, WRITE_DAC | WRITE_OWNER, *psidEveryone) ||
        !AddAccessAllowedAce(*paclNewDacl, ACL_REVISION, allowedAccessMask, *psidEveryone) ||
        !InitializeSecurityDescriptor(sd, SECURITY_DESCRIPTOR_REVISION) ||
        !SetSecurityDescriptorDacl(sd, TRUE, *paclNewDacl, FALSE))
    {
        if (*paclNewDacl != nullptr)
        {
            LocalFree(*paclNewDacl);
            *paclNewDacl = nullptr;
        }
        if (*psidEveryone != nullptr)
        {
            FreeSid(*psidEveryone);
            *psidEveryone = nullptr;
        }
        return nullptr;
    }

    sa->nLength = sizeof(SECURITY_ATTRIBUTES);
    sa->bInheritHandle = FALSE;
    sa->lpSecurityDescriptor = sd;
    return sa;
}

bool ReadCurrentUserSid(std::vector<uint8_t>& sidBytes, std::wstring& sidText)
{
    IProcess* proc = GetWin32Process();
    return proc != nullptr && proc->GetCurrentUserId(sidBytes, sidText).success;
}

bool ReadCurrentIntegrityLevel(DWORD& level)
{
    IProcess* proc = GetWin32Process();
    return proc != nullptr && proc->GetCurrentIntegrityLevel(level).success;
}

BOOL ReadActivationRequest(const CActivationRequestRef& ref,
                           sally::cmdline::CommandLineRequest& request,
                           HANDLE* processedEvent)
{
    if (processedEvent == nullptr)
        return FALSE;
    *processedEvent = nullptr;
    if (ref.StructSize != sizeof(ref) ||
        (ref.ProtocolVersion != SALLY_ACTIVATION_PROTOCOL_VERSION && ref.ProtocolVersion != SALLY_ACTIVATION_ACTIONS_VERSION) ||
        ref.RequestUID == 0 || ref.SenderPID == 0 || ref.Generation == 0 ||
        ref.PayloadBytes < sizeof(CActivationPayloadHeader) || ref.Reserved != 0)
    {
        return FALSE;
    }

    try
    {
        const std::string base =
            sally::instance::BuildSharedObjectNameForCurrentInstance(
                SALLY_ACTIVATION_PAYLOAD_BASE_NAME);
        const std::string name = BuildActivationPayloadName(
            base, ref.SenderPID, ref.RequestUID, ref.Generation);
        const std::string processedBase =
            sally::instance::BuildSharedObjectNameForCurrentInstance(
                SALLY_ACTIVATION_PROCESSED_EVENT_BASE_NAME);
        const std::string processedName = BuildActivationPayloadName(
            processedBase, ref.SenderPID, ref.RequestUID, ref.Generation);
        HANDLE mapping = OpenFileMappingA(FILE_MAP_READ, FALSE, name.c_str());
        if (mapping == nullptr)
            return FALSE;
        const void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, ref.PayloadBytes);
        BOOL ok = FALSE;
        if (view != nullptr)
        {
            ok = static_cast<const CActivationPayloadHeader*>(view)->Version == ref.ProtocolVersion &&
                         ParseActivationPayload(view, ref.PayloadBytes, ref.RequestUID,
                                                ref.Generation, ref.SenderPID, request)
                     ? TRUE
                     : FALSE;
            UnmapViewOfFile(view);
        }
        CloseHandle(mapping);
        if (ok)
        {
            *processedEvent = OpenEventA(EVENT_MODIFY_STATE, FALSE, processedName.c_str());
            if (*processedEvent == nullptr)
                return FALSE;
            request.requestTimestamp = ref.RequestTimestamp;
        }
        return ok;
    }
    catch (const std::bad_alloc&)
    {
        return FALSE;
    }
}
} // namespace

CProcessListItem Win32TaskListCore::MakeCurrentItem(DWORD salmonPid)
{
    CProcessListItem item;
    item.PID = GetCurrentProcessId();
    GetLocalTime(&item.StartTime);
    DWORD integrity = 0;
    if (ReadCurrentIntegrityLevel(integrity))
        item.IntegrityLevel = integrity;
    std::vector<uint8_t> sidBytes;
    std::wstring sidText;
    if (ReadCurrentUserSid(sidBytes, sidText) && !sidBytes.empty())
    {
        MD5 context;
        context.update(sidBytes.data(), static_cast<unsigned int>(sidBytes.size()));
        context.finalize();
        std::memcpy(item.SID_MD5, context.digest, 16);
    }
    item.ProcessState = PROCESS_STATE_STARTING;
    item.HMainWindow = 0;
    item.SalmonPID = salmonPid;
    return item;
}

[[noreturn]] void Win32TaskListCore::TerminateCurrentProcess(UINT exitCode)
{
    TerminateProcess(GetCurrentProcess(), exitCode);
    ExitProcess(exitCode);
}

Win32TaskListCore::Win32TaskListCore()
{
    InitializeCriticalSection(&hooksCS_);
    InitializeCriticalSection(&commandLineParamsCS_);
}

Win32TaskListCore::~Win32TaskListCore()
{
    Shutdown();
    DeleteCriticalSection(&commandLineParamsCS_);
    DeleteCriticalSection(&hooksCS_);
}

void Win32TaskListCore::SetHooks(const Win32TaskListHooks& hooks)
{
    EnterCriticalSection(&hooksCS_);
    hooks_ = hooks;
    LeaveCriticalSection(&hooksCS_);
}

DWORD WINAPI Win32TaskListCore::ControlThreadProc(void* param)
{
    auto* tasklist = static_cast<Win32TaskListCore*>(param);

    HANDLE extraEvent = nullptr;
    EnterCriticalSection(&tasklist->hooksCS_);
    extraEvent = tasklist->hooks_.extraWaitEvent;
    LeaveCriticalSection(&tasklist->hooksCS_);

    HANDLE arr[3] = {tasklist->terminateEvent_, tasklist->event_, extraEvent};
    DWORD lastTodoUID = 0;
    const DWORD ourPID = GetCurrentProcessId();

    BOOL loop = TRUE;
    while (loop)
    {
        const DWORD waitRet = WaitForMultipleObjects(arr[2] == nullptr ? 2 : 3, arr, FALSE, INFINITE);
        switch (waitRet)
        {
        case WAIT_OBJECT_0 + 0:
            loop = FALSE;
            break;

        case WAIT_OBJECT_0 + 1:
        {
            const DWORD mutexWait = WaitForSingleObject(tasklist->fmoMutex_, TASKLIST_TODO_TIMEOUT);
            if (mutexWait == WAIT_FAILED)
                Sleep(50);
            if (mutexWait == WAIT_FAILED || mutexWait == WAIT_TIMEOUT)
                break;

            if (tasklist->processList_->TodoUID == lastTodoUID)
            {
                ReleaseMutex(tasklist->fmoMutex_);
                Sleep(50);
                break;
            }
            lastTodoUID = tasklist->processList_->TodoUID;

            const DWORD pid = tasklist->processList_->PID;
            if (pid != ourPID)
            {
                ReleaseMutex(tasklist->fmoMutex_);
                Sleep(50);
                break;
            }

            ResetEvent(tasklist->event_);

            const DWORD tickCount = GetTickCount();
            if (tickCount - tasklist->processList_->TodoTimestamp >= TASKLIST_TODO_TIMEOUT)
            {
                ReleaseMutex(tasklist->fmoMutex_);
                break;
            }

            CProcessList processList;
            std::memcpy(&processList, tasklist->processList_, sizeof(CProcessList));
            ReleaseMutex(tasklist->fmoMutex_);

            Win32TaskListHooks currentHooks;
            EnterCriticalSection(&tasklist->hooksCS_);
            currentHooks = tasklist->hooks_;
            LeaveCriticalSection(&tasklist->hooksCS_);

            switch (processList.Todo)
            {
            case TASKLIST_TODO_HIGHLIGHT:
                SetEvent(tasklist->eventProcessed_);
                if (currentHooks.onHighlight != nullptr)
                    currentHooks.onHighlight(currentHooks.context);
                break;

            case TASKLIST_TODO_BREAK:
                SetEvent(tasklist->eventProcessed_);
                if (currentHooks.onBreak != nullptr)
                    currentHooks.onBreak(currentHooks.context);
                else
                    RaiseException(SALLY_EXCEPTION_BREAK, 0, 0, nullptr);
                break;

            case TASKLIST_TODO_TERMINATE:
            {
                SetEvent(tasklist->eventProcessed_);
                HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
                if (h != nullptr)
                {
                    TerminateProcess(h, 666);
                    CloseHandle(h);
                }
                break;
            }

            case TASKLIST_TODO_ACTIVATE:
            {
                sally::cmdline::CommandLineRequest request;
                HANDLE activationProcessed = nullptr;
                if (!ReadActivationRequest(processList.ActivationRequest, request, &activationProcessed))
                    break;

                BOOL published = FALSE;
                EnterCriticalSection(&tasklist->commandLineParamsCS_);
                if (tasklist->pendingCommandLineRequest_ != nullptr)
                {
                    using std::swap;
                    swap(*tasklist->pendingCommandLineRequest_, request);
                    ResetEvent(tasklist->commandLineParamsProcessed_);
                    published = TRUE;
                }
                LeaveCriticalSection(&tasklist->commandLineParamsCS_);
                if (!published)
                {
                    CloseHandle(activationProcessed);
                    break;
                }

                if (currentHooks.onActivationPending != nullptr)
                    currentHooks.onActivationPending(currentHooks.context);

                WaitForSingleObject(tasklist->commandLineParamsProcessed_, TASKLIST_TODO_TIMEOUT);

                EnterCriticalSection(&tasklist->commandLineParamsCS_);
                if (tasklist->pendingCommandLineRequest_ != nullptr &&
                    tasklist->pendingCommandLineRequest_->requestUID == processList.ActivationRequest.RequestUID)
                {
                    tasklist->pendingCommandLineRequest_->requestUID = 0;
                }
                const DWORD done = WaitForSingleObject(tasklist->commandLineParamsProcessed_, 0);
                if (done == WAIT_OBJECT_0)
                    SetEvent(activationProcessed);
                LeaveCriticalSection(&tasklist->commandLineParamsCS_);
                CloseHandle(activationProcessed);
                break;
            }

            default:
                break;
            }
            break;
        }

        case WAIT_OBJECT_0 + 2:
        {
            Win32TaskListHooks currentHooks;
            EnterCriticalSection(&tasklist->hooksCS_);
            currentHooks = tasklist->hooks_;
            LeaveCriticalSection(&tasklist->hooksCS_);
            if (currentHooks.onExtraWaitEvent != nullptr)
                currentHooks.onExtraWaitEvent(currentHooks.context);
            else
                Sleep(50);
            break;
        }

        default:
            Sleep(50);
            break;
        }
    }

    return 0;
}

BOOL Win32TaskListCore::Init(const Win32TaskListHooks& hooks, BOOL* firstInstanceOut)
{
    if (ok_)
        return TRUE;

    SetHooks(hooks);

    if (pendingCommandLineRequest_ == nullptr)
    {
        try
        {
            pendingCommandLineRequest_ = new sally::cmdline::CommandLineRequest;
        }
        catch (const std::bad_alloc&)
        {
            return FALSE;
        }
    }

    const std::string processListName =
        sally::instance::BuildSharedObjectNameForCurrentInstance(SALLY_PROCESS_LIST_MAPPING_NAME);
    const std::string processListMutexName =
        sally::instance::BuildSharedObjectNameForCurrentInstance(SALLY_PROCESS_LIST_MUTEX_NAME);
    const std::string processListEventName =
        sally::instance::BuildSharedObjectNameForCurrentInstance(SALLY_PROCESS_LIST_EVENT_NAME);
    const std::string processListEventProcessedName =
        sally::instance::BuildSharedObjectNameForCurrentInstance(SALLY_PROCESS_LIST_PROCESSED_EVENT_NAME);
    const std::string activationDispatchMutexName =
        sally::instance::BuildSharedObjectNameForCurrentInstance(SALLY_ACTIVATION_DISPATCH_MUTEX_NAME);
    const std::string firstInstanceMutexBaseName =
        sally::instance::BuildSharedObjectNameForCurrentInstance(kFirstSallyMutexName);

    PSID psidEveryone = nullptr;
    PACL paclNewDacl = nullptr;
    SECURITY_ATTRIBUTES sa{};
    SECURITY_DESCRIPTOR sd{};
    SECURITY_ATTRIBUTES* saPtr =
        CreateAccessibleSecurityAttributes(&sa, &sd, GENERIC_ALL, &psidEveryone, &paclNewDacl);

    auto freeSec = [&]() {
        const DWORD savedErr = GetLastError();
        if (psidEveryone != nullptr)
        {
            FreeSid(psidEveryone);
            psidEveryone = nullptr;
        }
        if (paclNewDacl != nullptr)
        {
            LocalFree(paclNewDacl);
            paclNewDacl = nullptr;
        }
        SetLastError(savedErr);
    };

    const DWORD salmonPid = hooks.getSalmonPid != nullptr ? hooks.getSalmonPid(hooks.context) : 0;

    auto failAttached = [&]() -> BOOL {
        const DWORD savedErr = GetLastError();
        ReleaseMutex(fmoMutex_);
        freeSec();
        SetLastError(savedErr);
        return FALSE;
    };

    fmoMutex_ = OpenMutexA(SYNCHRONIZE, FALSE, processListMutexName.c_str());
    if (fmoMutex_ == nullptr)
    {
        fmoMutex_ = CreateMutexA(saPtr, TRUE, processListMutexName.c_str());
        if (fmoMutex_ == nullptr)
        {
            freeSec();
            return FALSE;
        }
        fmo_ = CreateFileMappingA(INVALID_HANDLE_VALUE, saPtr, PAGE_READWRITE | SEC_COMMIT,
                                  0, sizeof(CProcessList), processListName.c_str());
        if (fmo_ == nullptr)
        {
            ReleaseMutex(fmoMutex_);
            freeSec();
            return FALSE;
        }
        processList_ = static_cast<CProcessList*>(MapViewOfFile(fmo_, FILE_MAP_WRITE, 0, 0, 0));
        if (processList_ == nullptr)
        {
            ReleaseMutex(fmoMutex_);
            freeSec();
            return FALSE;
        }
        event_ = CreateEventA(saPtr, TRUE, FALSE, processListEventName.c_str());
        if (event_ == nullptr)
        {
            ReleaseMutex(fmoMutex_);
            freeSec();
            return FALSE;
        }
        eventProcessed_ = CreateEventA(saPtr, TRUE, FALSE, processListEventProcessedName.c_str());
        if (eventProcessed_ == nullptr)
        {
            ReleaseMutex(fmoMutex_);
            freeSec();
            return FALSE;
        }

        ZeroMemory(processList_, sizeof(CProcessList));
        processList_->Magic = SALLY_PROCESS_LIST_PROTOCOL_MAGIC;
        processList_->Version = SALLY_PROCESS_LIST_PROTOCOL_VERSION;
        processList_->StructSize = sizeof(CProcessList);
        processList_->ItemsCount = 1;
        processList_->ItemsStateUID++;
        processList_->Items[0] = MakeCurrentItem(salmonPid);
        ReleaseMutex(fmoMutex_);
    }
    else
    {
        const DWORD waitRet = WaitForSingleObject(fmoMutex_, TASKLIST_TODO_TIMEOUT);
        if (waitRet == WAIT_TIMEOUT || waitRet == WAIT_FAILED)
        {
            freeSec();
            return FALSE;
        }

        fmo_ = OpenFileMappingA(FILE_MAP_WRITE, FALSE, processListName.c_str());
        if (fmo_ == nullptr)
            return failAttached();
        processList_ = static_cast<CProcessList*>(MapViewOfFile(fmo_, FILE_MAP_WRITE, 0, 0, 0));
        if (processList_ == nullptr)
            return failAttached();
        if (processList_->Magic != SALLY_PROCESS_LIST_PROTOCOL_MAGIC ||
            processList_->Version != SALLY_PROCESS_LIST_PROTOCOL_VERSION ||
            processList_->StructSize != sizeof(CProcessList) ||
            processList_->ItemsCount > MAX_TL_ITEMS)
        {
            SetLastError(ERROR_INVALID_DATA);
            return failAttached();
        }
        event_ = OpenEventA(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, processListEventName.c_str());
        if (event_ == nullptr)
            return failAttached();
        eventProcessed_ =
            OpenEventA(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, processListEventProcessedName.c_str());
        if (eventProcessed_ == nullptr)
            return failAttached();

        BOOL attempt = FALSE;
        for (;;)
        {
            const DWORD c = processList_->ItemsCount;
            if (c < MAX_TL_ITEMS)
            {
                processList_->ItemsCount++;
                processList_->ItemsStateUID++;
                processList_->Items[c] = MakeCurrentItem(salmonPid);
                break;
            }
            if (attempt)
                break;
            ok_ = TRUE;
            RemoveKilledItems(nullptr);
            ok_ = FALSE;
            attempt = TRUE;
        }
        ReleaseMutex(fmoMutex_);
    }

    // Detection of other Sally instances across sessions.
    std::vector<uint8_t> sidBytes;
    std::wstring sid;
    if (!ReadCurrentUserSid(sidBytes, sid))
        sid.clear();
    std::wstring firstInstanceMutexBaseNameW;
    if (!sally::instance::WidenSharedObjectName(firstInstanceMutexBaseName, firstInstanceMutexBaseNameW))
    {
        freeSec();
        return FALSE;
    }
    std::wstring mutexName;
    try
    {
        if (sid.empty())
        {
            mutexName = firstInstanceMutexBaseNameW;
        }
        else
        {
            mutexName = L"Global\\";
            mutexName += firstInstanceMutexBaseNameW;
            mutexName += L'_';
            mutexName += sid;
        }
    }
    catch (const std::bad_alloc&)
    {
        freeSec();
        return FALSE;
    }
    HANDLE hMutex = CreateMutexW(saPtr, FALSE, mutexName.c_str());
    const DWORD lastError = GetLastError();
    if (hMutex != nullptr)
    {
        firstInstanceMutex_ = hMutex;
        if (firstInstanceOut != nullptr)
            *firstInstanceOut = (lastError != ERROR_ALREADY_EXISTS);
    }
    else
    {
        hMutex = OpenMutexW(SYNCHRONIZE, FALSE, mutexName.c_str());
        if (hMutex != nullptr)
        {
            firstInstanceMutex_ = hMutex;
            if (firstInstanceOut != nullptr)
                *firstInstanceOut = FALSE;
        }
    }

    activationDispatchMutex_ = CreateMutexA(saPtr, FALSE, activationDispatchMutexName.c_str());
    if (activationDispatchMutex_ == nullptr)
        activationDispatchMutex_ = OpenMutexA(SYNCHRONIZE, FALSE, activationDispatchMutexName.c_str());
    freeSec();
    if (activationDispatchMutex_ == nullptr)
        return FALSE;

    terminateEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (terminateEvent_ == nullptr)
        return FALSE;

    commandLineParamsProcessed_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (commandLineParamsProcessed_ == nullptr)
        return FALSE;

    DWORD id = 0;
    controlThread_ = CreateThread(nullptr, 0, ControlThreadProc, this, 0, &id);
    if (controlThread_ == nullptr)
        return FALSE;
    SetThreadPriority(controlThread_, THREAD_PRIORITY_TIME_CRITICAL);

    ok_ = TRUE;
    return TRUE;
}

void Win32TaskListCore::Shutdown()
{
    if (controlThread_ != nullptr)
    {
        if (terminateEvent_ != nullptr)
            SetEvent(terminateEvent_);
        WaitForSingleObject(controlThread_, INFINITE);
        CloseHandle(controlThread_);
        controlThread_ = nullptr;
    }
    if (terminateEvent_ != nullptr)
    {
        CloseHandle(terminateEvent_);
        terminateEvent_ = nullptr;
    }

    if (ok_ && fmoMutex_ != nullptr && processList_ != nullptr)
    {
        if (WaitForSingleObject(fmoMutex_, TASKLIST_TODO_TIMEOUT) != WAIT_TIMEOUT)
        {
            CProcessListItem* ptr = processList_->Items;
            int c = static_cast<int>(processList_->ItemsCount);
            const DWORD pid = GetCurrentProcessId();
            for (int i = 0; i < c; i++)
            {
                if (pid == ptr[i].PID)
                {
                    std::memmove(ptr + i, ptr + i + 1, static_cast<size_t>(c - i - 1) * sizeof(CProcessListItem));
                    c--;
                    i--;
                }
            }
            processList_->ItemsCount = static_cast<DWORD>(c);
            processList_->ItemsStateUID++;
            ReleaseMutex(fmoMutex_);
        }
    }
    ok_ = FALSE;

    if (processList_ != nullptr)
    {
        UnmapViewOfFile(processList_);
        processList_ = nullptr;
    }
    if (fmo_ != nullptr)
    {
        CloseHandle(fmo_);
        fmo_ = nullptr;
    }
    if (fmoMutex_ != nullptr)
    {
        CloseHandle(fmoMutex_);
        fmoMutex_ = nullptr;
    }
    if (event_ != nullptr)
    {
        CloseHandle(event_);
        event_ = nullptr;
    }
    if (eventProcessed_ != nullptr)
    {
        CloseHandle(eventProcessed_);
        eventProcessed_ = nullptr;
    }
    if (activationDispatchMutex_ != nullptr)
    {
        CloseHandle(activationDispatchMutex_);
        activationDispatchMutex_ = nullptr;
    }
    if (firstInstanceMutex_ != nullptr)
    {
        CloseHandle(firstInstanceMutex_);
        firstInstanceMutex_ = nullptr;
    }
    if (commandLineParamsProcessed_ != nullptr)
    {
        CloseHandle(commandLineParamsProcessed_);
        commandLineParamsProcessed_ = nullptr;
    }
    ReleasePendingRequest();
}

BOOL Win32TaskListCore::SetProcessState(DWORD processState, HWND hMainWindow, BOOL* timeouted)
{
    if (timeouted != nullptr)
        *timeouted = FALSE;
    if (!ok_)
        return FALSE;

    const DWORD ret = WaitForSingleObject(fmoMutex_, TASKLIST_TODO_TIMEOUT);
    if (ret != WAIT_FAILED && ret != WAIT_TIMEOUT)
    {
        CProcessListItem* ptr = processList_->Items;
        const int c = static_cast<int>(processList_->ItemsCount);
        const DWORD pid = GetCurrentProcessId();
        for (int i = 0; i < c; i++)
        {
            if (pid == ptr[i].PID)
            {
                ptr[i].ProcessState = processState;
                ptr[i].HMainWindow = static_cast<UINT64>(reinterpret_cast<DWORD_PTR>(hMainWindow));
                break;
            }
        }
        ReleaseMutex(fmoMutex_);
        return TRUE;
    }
    if (timeouted != nullptr)
        *timeouted = TRUE;
    return FALSE;
}

BOOL Win32TaskListCore::SetSalmonPid(DWORD salmonPid, BOOL* timeouted)
{
    if (timeouted != nullptr)
        *timeouted = FALSE;
    if (!ok_)
        return FALSE;

    const DWORD ret = WaitForSingleObject(fmoMutex_, TASKLIST_TODO_TIMEOUT);
    if (ret != WAIT_FAILED && ret != WAIT_TIMEOUT)
    {
        CProcessListItem* ptr = processList_->Items;
        const int c = static_cast<int>(processList_->ItemsCount);
        const DWORD pid = GetCurrentProcessId();
        for (int i = 0; i < c; i++)
        {
            if (pid == ptr[i].PID)
            {
                ptr[i].SalmonPID = salmonPid;
                break;
            }
        }
        ReleaseMutex(fmoMutex_);
        return TRUE;
    }
    if (timeouted != nullptr)
        *timeouted = TRUE;
    return FALSE;
}

bool Win32TaskListCore::HasUnknownProfilePeer()
{
    if (!ok_)
        return true;
    const DWORD wait = WaitForSingleObject(fmoMutex_, 200);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
        return true;
    const CProcessListItem ours = MakeCurrentItem();
    RemoveKilledItems(nullptr);
    bool unknown = false;
    for (DWORD i = 0; i < processList_->ItemsCount && i < MAX_TL_ITEMS; ++i)
    {
        const auto& item = processList_->Items[i];
        if (item.PID == ours.PID || memcmp(item.SID_MD5, ours.SID_MD5, 16) != 0 || item.ProcessState == PROCESS_STATE_ENDING)
            continue;
        const HWND window = reinterpret_cast<HWND>(static_cast<UINT_PTR>(item.HMainWindow));
        DWORD owner = 0;
        GetWindowThreadProcessId(window, &owner);
        if (item.ProcessState == PROCESS_STATE_STARTING ||
            (owner == item.PID && GetPropW(window, L"Sally.ConfigurationRoot") == nullptr))
        {
            unknown = true;
            break;
        }
    }
    ReleaseMutex(fmoMutex_);
    return unknown;
}

int Win32TaskListCore::GetItems(CProcessListItem* items, DWORD* itemsStateUID, BOOL* timeouted)
{
    if (timeouted != nullptr)
        *timeouted = FALSE;
    if (!ok_)
        return 0;

    BOOL changed = FALSE;
    const DWORD waitRet = WaitForSingleObject(fmoMutex_, TASKLIST_TODO_TIMEOUT);
    if (waitRet == WAIT_TIMEOUT || waitRet == WAIT_FAILED)
    {
        if (timeouted != nullptr)
            *timeouted = (waitRet == WAIT_TIMEOUT);
        return 0;
    }

    RemoveKilledItems(&changed);
    if (items != nullptr)
        std::memcpy(items, processList_->Items, processList_->ItemsCount * sizeof(CProcessListItem));
    if (changed)
        processList_->ItemsStateUID++;
    if (itemsStateUID != nullptr)
        *itemsStateUID = processList_->ItemsStateUID;
    const int count = static_cast<int>(processList_->ItemsCount);
    ReleaseMutex(fmoMutex_);
    return count;
}

BOOL Win32TaskListCore::FireEvent(DWORD todo, DWORD pid, BOOL* timeouted)
{
    if (timeouted != nullptr)
        *timeouted = FALSE;
    if (!ok_)
        return FALSE;

    const DWORD waitRet = WaitForSingleObject(fmoMutex_, 2000);
    if (waitRet == WAIT_FAILED)
        return FALSE;
    if (waitRet == WAIT_TIMEOUT)
    {
        if (timeouted != nullptr)
            *timeouted = TRUE;
        return FALSE;
    }

    processList_->Todo = todo;
    processList_->TodoUID++;
    processList_->TodoTimestamp = GetTickCount();
    processList_->PID = pid;

    if (todo == TASKLIST_TODO_BREAK)
    {
        for (DWORD i = 0; i < processList_->ItemsCount; i++)
        {
            if (processList_->Items[i].PID == pid)
            {
                AllowSetForegroundWindow(processList_->Items[i].PID);
                if (processList_->Items[i].SalmonPID != 0)
                    AllowSetForegroundWindow(processList_->Items[i].SalmonPID);
                break;
            }
        }
    }

    ReleaseMutex(fmoMutex_);

    ResetEvent(eventProcessed_);
    SetEvent(event_);

    const BOOL ret = (WaitForSingleObject(eventProcessed_, 1000) == WAIT_OBJECT_0);
    ResetEvent(event_);
    return ret;
}

BOOL Win32TaskListCore::ActivateRunningInstance(
    const sally::cmdline::CommandLineRequest* request, const std::function<bool(HWND, DWORD)>& matchesProfile, BOOL* timeouted)
{
    if (timeouted != nullptr)
        *timeouted = FALSE;
    if (!ok_)
        return FALSE;

    const DWORD dispatchWait = WaitForSingleObject(activationDispatchMutex_, TASKLIST_TODO_TIMEOUT);
    if (dispatchWait == WAIT_TIMEOUT || dispatchWait == WAIT_FAILED)
    {
        if (timeouted != nullptr)
            *timeouted = (dispatchWait == WAIT_TIMEOUT);
        return FALSE;
    }
    struct ReleaseGuard
    {
        HANDLE mutex;
        ~ReleaseGuard() { ReleaseMutex(mutex); }
    } releaseGuard{activationDispatchMutex_};

    const CProcessListItem ourProcessInfo = MakeCurrentItem(0);

    int firstStarting = -1;
    int firstRunning = -1;
    const DWORD timeStamp = GetTickCount();
    do
    {
        firstStarting = -1;
        firstRunning = -1;
        const DWORD ret = WaitForSingleObject(fmoMutex_, 200);
        if (ret == WAIT_FAILED)
            return FALSE;
        if (ret != WAIT_TIMEOUT)
        {
            for (int i = 0; i < static_cast<int>(processList_->ItemsCount); i++)
            {
                const CProcessListItem* item = &processList_->Items[i];
                if (item->PID != ourProcessInfo.PID &&
                    item->IntegrityLevel == ourProcessInfo.IntegrityLevel &&
                    std::memcmp(item->SID_MD5, ourProcessInfo.SID_MD5, 16) == 0)
                {
                    if (item->ProcessState == PROCESS_STATE_RUNNING &&
                        (matchesProfile == nullptr || matchesProfile(reinterpret_cast<HWND>(static_cast<UINT_PTR>(item->HMainWindow)), item->PID)))
                    {
                        firstRunning = i;
                        break;
                    }
                    if (item->ProcessState == PROCESS_STATE_STARTING && firstStarting == -1)
                        firstStarting = i;
                }
            }

            if (firstRunning == -1)
            {
                ReleaseMutex(fmoMutex_);
                if (firstStarting == -1)
                    return FALSE;
                Sleep(200);
            }
        }
    } while (firstRunning == -1 && (GetTickCount() - timeStamp < TASKLIST_TODO_TIMEOUT));

    if (firstRunning == -1)
        return FALSE;

    const CProcessListItem* item = &processList_->Items[firstRunning];

    DWORD requestUID = processList_->TodoUID + 1;
    if (requestUID == 0)
        requestUID = 1;
    DWORD generation = requestUID ^ GetCurrentProcessId() ^ GetTickCount();
    if (generation == 0)
        generation = 1;
    std::vector<BYTE> payload;
    if (request == nullptr ||
        !BuildActivationPayload(*request, requestUID, generation, GetCurrentProcessId(), payload))
    {
        ReleaseMutex(fmoMutex_);
        return FALSE;
    }
    std::string payloadName;
    std::string processedName;
    try
    {
        const std::string payloadBase =
            sally::instance::BuildSharedObjectNameForCurrentInstance(SALLY_ACTIVATION_PAYLOAD_BASE_NAME);
        payloadName = BuildActivationPayloadName(payloadBase, GetCurrentProcessId(), requestUID, generation);
        const std::string processedBase =
            sally::instance::BuildSharedObjectNameForCurrentInstance(SALLY_ACTIVATION_PROCESSED_EVENT_BASE_NAME);
        processedName = BuildActivationPayloadName(processedBase, GetCurrentProcessId(), requestUID, generation);
    }
    catch (const std::bad_alloc&)
    {
        ReleaseMutex(fmoMutex_);
        return FALSE;
    }

    HANDLE activationProcessed = CreateEventA(nullptr, TRUE, FALSE, processedName.c_str());
    if (activationProcessed == nullptr || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (activationProcessed != nullptr)
            CloseHandle(activationProcessed);
        ReleaseMutex(fmoMutex_);
        return FALSE;
    }
    HANDLE payloadMapping = CreateFileMappingA(
        INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_COMMIT, 0,
        static_cast<DWORD>(payload.size()), payloadName.c_str());
    if (payloadMapping == nullptr || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (payloadMapping != nullptr)
            CloseHandle(payloadMapping);
        CloseHandle(activationProcessed);
        ReleaseMutex(fmoMutex_);
        return FALSE;
    }
    void* payloadView = MapViewOfFile(payloadMapping, FILE_MAP_WRITE, 0, 0, payload.size());
    if (payloadView == nullptr)
    {
        CloseHandle(payloadMapping);
        CloseHandle(activationProcessed);
        ReleaseMutex(fmoMutex_);
        return FALSE;
    }
    std::memcpy(payloadView, payload.data(), payload.size());
    UnmapViewOfFile(payloadView);

    processList_->Todo = TASKLIST_TODO_ACTIVATE;
    processList_->TodoUID = requestUID;
    processList_->TodoTimestamp = GetTickCount();
    processList_->PID = item->PID;
    CActivationRequestRef& ref = processList_->ActivationRequest;
    ZeroMemory(&ref, sizeof(ref));
    ref.StructSize = sizeof(ref);
    ref.ProtocolVersion = reinterpret_cast<const CActivationPayloadHeader*>(payload.data())->Version;
    ref.RequestUID = requestUID;
    ref.RequestTimestamp = processList_->TodoTimestamp;
    ref.SenderPID = GetCurrentProcessId();
    ref.Generation = generation;
    ref.PayloadBytes = static_cast<DWORD>(payload.size());

    AllowSetForegroundWindow(item->PID);
    ReleaseMutex(fmoMutex_);

    SetEvent(event_);

    const BOOL ret = (WaitForSingleObject(activationProcessed, TASKLIST_TODO_TIMEOUT + 500) == WAIT_OBJECT_0);
    CloseHandle(payloadMapping);
    CloseHandle(activationProcessed);
    ResetEvent(event_);
    return ret;
}

void Win32TaskListCore::ReleasePendingRequest()
{
    EnterCriticalSection(&commandLineParamsCS_);
    sally::cmdline::CommandLineRequest* released = pendingCommandLineRequest_;
    pendingCommandLineRequest_ = nullptr;
    LeaveCriticalSection(&commandLineParamsCS_);
    delete released;
}

BOOL Win32TaskListCore::TakePendingActivationRequest(
    DWORD lastRequestUID, sally::cmdline::CommandLineRequest& request)
{
    BOOL accepted = FALSE;
    EnterCriticalSection(&commandLineParamsCS_);
    if (pendingCommandLineRequest_ != nullptr &&
        pendingCommandLineRequest_->requestUID != lastRequestUID &&
        pendingCommandLineRequest_->requestUID != 0 &&
        GetTickCount() - pendingCommandLineRequest_->requestTimestamp < TASKLIST_TODO_TIMEOUT)
    {
        try
        {
            sally::cmdline::CommandLineRequest copied = *pendingCommandLineRequest_;
            request = std::move(copied);
            accepted = TRUE;
            SetEvent(commandLineParamsProcessed_);
        }
        catch (const std::bad_alloc&)
        {
        }
    }
    LeaveCriticalSection(&commandLineParamsCS_);
    return accepted;
}

BOOL Win32TaskListCore::HasPendingActivationRequest(DWORD lastRequestUID)
{
    BOOL pending = FALSE;
    EnterCriticalSection(&commandLineParamsCS_);
    if (pendingCommandLineRequest_ != nullptr &&
        pendingCommandLineRequest_->requestUID != lastRequestUID &&
        pendingCommandLineRequest_->requestUID != 0 &&
        GetTickCount() - pendingCommandLineRequest_->requestTimestamp < TASKLIST_TODO_TIMEOUT)
    {
        pending = TRUE;
    }
    LeaveCriticalSection(&commandLineParamsCS_);
    return pending;
}

BOOL Win32TaskListCore::TryConsumePendingActivationRequest(
    DWORD& lastRequestUID,
    const std::function<bool(const sally::cmdline::CommandLineRequest&)>& take)
{
    if (!take)
        return FALSE;

    sally::cmdline::CommandLineRequest copied;
    DWORD candidateUID = 0;
    EnterCriticalSection(&commandLineParamsCS_);
    if (pendingCommandLineRequest_ != nullptr &&
        pendingCommandLineRequest_->requestUID != lastRequestUID &&
        pendingCommandLineRequest_->requestUID != 0 &&
        GetTickCount() - pendingCommandLineRequest_->requestTimestamp < TASKLIST_TODO_TIMEOUT)
    {
        try
        {
            copied = *pendingCommandLineRequest_;
            candidateUID = copied.requestUID;
        }
        catch (const std::bad_alloc&)
        {
            candidateUID = 0;
        }
    }
    LeaveCriticalSection(&commandLineParamsCS_);

    if (candidateUID == 0)
        return FALSE;

    if (!take(copied))
        return FALSE;

    EnterCriticalSection(&commandLineParamsCS_);
    if (pendingCommandLineRequest_ != nullptr &&
        pendingCommandLineRequest_->requestUID == candidateUID)
    {
        lastRequestUID = candidateUID;
        SetEvent(commandLineParamsProcessed_);
    }
    LeaveCriticalSection(&commandLineParamsCS_);
    return TRUE;
}

BOOL Win32TaskListCore::RemoveKilledItems(BOOL* changed)
{
    if (!ok_)
        return FALSE;

    if (changed != nullptr)
        *changed = FALSE;
    CProcessListItem* ptr = processList_->Items;
    int c = static_cast<int>(processList_->ItemsCount);

    for (int i = 0; i < c; i++)
    {
        HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, ptr[i].PID);
        if (h != nullptr)
        {
            BOOL cont = FALSE;
            DWORD exitcode = 0;
            if (!GetExitCodeProcess(h, &exitcode) || exitcode == STILL_ACTIVE)
                cont = TRUE;
            CloseHandle(h);
            if (cont)
                continue;
        }
        else if (GetLastError() == ERROR_ACCESS_DENIED)
        {
            continue;
        }
        std::memmove(ptr + i, ptr + i + 1, static_cast<size_t>(c - i - 1) * sizeof(CProcessListItem));
        c--;
        i--;
        if (changed != nullptr)
            *changed = TRUE;
    }
    processList_->ItemsCount = static_cast<DWORD>(c);
    return TRUE;
}
