// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#ifndef SAL_POSIX_PLUGIN
#include "remote_ipc_names.h"
#endif
#include <mutex>

// ****************************************************************************
//
// CRemoteComparator
//

namespace sally::filecomp
{
struct RemoteInstance
{
    HANDLE Stop = nullptr;
    HANDLE Thread = nullptr; // Owned by ThreadQueue through actual OS exit.
    bool Paused = false, StopRequested = false, Restore = false;
    ~RemoteInstance() { if (Stop) SalCloseEvent(Stop); }
};
}
namespace
{
std::mutex RemoteMutex;
std::shared_ptr<sally::filecomp::RemoteInstance> CurrentRemote;
bool ExitOnly = false;
void ReleaseRemoteClient(const char* name)
{
    if (!*name) return;
#ifdef SAL_POSIX_PLUGIN
    CMessageCenter::ReleaseWaiting(name);
#else
    HANDLE event = OpenEventA(EVENT_MODIFY_STATE, FALSE, name);
    if (event) { SetEvent(event); CloseHandle(event); }
#endif
}
}

CRemoteComparator::CRemoteComparator(std::shared_ptr<sally::filecomp::RemoteInstance> instance)
    : CThread(L"Remote Comparator"), Instance(std::move(instance))
{
    CALL_STACK_MESSAGE_NONE
}
CRemoteComparator::~CRemoteComparator()
{
    CALL_STACK_MESSAGE_NONE
    // Release the old IPC receiver before admitting its replacement. The old
    // OS thread can still be completing trace/CRT cleanup in ThreadQueue.
    MessageCenter.reset();
    if (!Registered) return;
    std::lock_guard<std::mutex> lock(RemoteMutex);
    if (CurrentRemote != Instance) return;
    const bool restore = Instance->Restore && !ExitOnly;
    CurrentRemote.reset();
    if (restore) StartLocked();
}
void CRemoteComparator::StartLocked()
{
    if (CurrentRemote || ExitOnly) return;
    try
    {
        auto instance = std::make_shared<sally::filecomp::RemoteInstance>();
        instance->Stop = SalCreateEvent(false, false);
        if (!instance->Stop) return;
        auto receiver = std::make_unique<CRemoteComparator>(instance);
        CurrentRemote = instance;
        auto* worker = receiver.release();
        worker->Registered = true;
        instance->Thread = worker->Create(ThreadQueue);
        if (!instance->Thread)
        {
            worker->Registered = false;
            CurrentRemote.reset();
            delete worker;
        }
        // A successful Create transfers the receiver's C++ lifetime to its
        // thread. Do not dereference worker after that handoff.
    }
    catch (...)
    {
        TRACE_E("Unable to initialize the remote comparator service.");
    }
}
void CRemoteComparator::CreateRemoteComparator()
{
    CALL_STACK_MESSAGE1("CRemoteComparator::CreateRemoteComparator()");
    std::lock_guard<std::mutex> lock(RemoteMutex);
    if (ExitOnly) return;
    if (CurrentRemote)
    {
        if (CurrentRemote->StopRequested) CurrentRemote->Restore = true;
        else CurrentRemote->Paused = false;
        return;
    }
    StartLocked();
}
bool CRemoteComparator::IsCreated()
{
    std::lock_guard<std::mutex> lock(RemoteMutex);
    return CurrentRemote != nullptr;
}
void CRemoteComparator::Quiesce()
{
    std::lock_guard<std::mutex> lock(RemoteMutex);
    if (CurrentRemote) CurrentRemote->Paused = true;
}
bool CRemoteComparator::AcceptingRequests() const
{
    std::lock_guard<std::mutex> lock(RemoteMutex);
    return !ExitOnly && CurrentRemote == Instance && !Instance->Paused && !Instance->StopRequested;
}
bool CRemoteComparator::RegisterWindow(const std::shared_ptr<sally::filecomp::RemoteInstance>& instance, HWND window)
{
    // Serialize final window admission with quiescence. A request may already
    // have launched its UI thread when unload starts; that thread must reject
    // its window before it can enter the message loop after the close sweep.
    std::lock_guard<std::mutex> lock(RemoteMutex);
    if (ExitOnly || CurrentRemote != instance || instance->Paused || instance->StopRequested) return false;
    return MainWindowQueue.Add(new CWindowQueueItem(window)) != FALSE;
}
BOOL CRemoteComparator::Terminate(BOOL force)
{
    CALL_STACK_MESSAGE2("CRemoteComparator::Terminate(%d)", force);
    std::shared_ptr<sally::filecomp::RemoteInstance> retiring;
    {
        std::lock_guard<std::mutex> lock(RemoteMutex);
        if (force) ExitOnly = true;
        retiring = CurrentRemote;
        if (!retiring) return TRUE;
        retiring->Paused = retiring->StopRequested = true;
        retiring->Restore = false;
        SalSetEvent(retiring->Stop);
    }
    if (ThreadQueue.WaitForExit(retiring->Thread, force ? 200 : 1000)) return TRUE;
    if (!force)
    {
        std::lock_guard<std::mutex> lock(RemoteMutex);
        if (!ExitOnly)
        {
            // Either the receiver still owns IPC and will restore after its
            // destructor releases it, or only final OS-thread cleanup remains.
            // ResetEvent cannot revoke a stop already consumed by the receiver.
            if (CurrentRemote == retiring) retiring->Restore = true;
            else if (!CurrentRemote) StartLocked();
        }
    }
    TRACE_E("Remote comparator thread has not finished; refusing unload.");
    return FALSE;
}

unsigned
CRemoteComparator::Body()
{
    CALL_STACK_MESSAGE1("CRemoteComparator::Body()");
    // IPC initialization can wait for an existing sender's named mutex. Keep
    // it on this tracked worker, outside RemoteMutex, so teardown stays bounded.
    try { MessageCenter = std::make_unique<CMessageCenter>(MessageCenterName, FALSE); }
    catch (...) { return -1; }
    if (!MessageCenter->IsGood())
        return -1;
    {
        std::lock_guard<std::mutex> lock(RemoteMutex);
        // Pausing admission does not retire this receiver. An ordinary refusal
        // can resume it before its initialization has completed.
        if (ExitOnly || CurrentRemote != Instance || Instance->StopRequested) return 0;
    }
    BOOL ret;
#ifndef SAL_POSIX_PLUGIN
    // fcremote that started Sally waits for this (on POSIX it tries the message center's socket again instead)
    char startedEventName[128];
    sally::filecomp::BuildFileCompStartedEventNameForCurrentProcess(startedEventName, (int)sizeof(startedEventName));
    HANDLE started = CreateEventA(NULL, TRUE, FALSE, startedEventName);
    SalSetEvent(started);
#endif
    while (1)
    {
        BOOL success;
        BOOL canceled;
        ret = MessageCenter->WaitForMessage(success, INFINITE, Instance->Stop, canceled);
        if (!ret)
            break;
        if (canceled)
            break;
        if (success)
            MessageCenter->RecieveMessages(this);
    }
#ifndef SAL_POSIX_PLUGIN
    SalResetEvent(started);
    CloseHandle(started);
#endif
    return ret ? 0 : -1;
}

void CRemoteComparator::RecieveMessage(const CMessage* message)
{
    CALL_STACK_MESSAGE1("CRemoteComparator::RecieveMessage()");
    if (message->Size != sizeof(CRCMessage))
        return;
    CRCMessage* msg = (CRCMessage*)message;

    const size_t firstLength = wcsnlen(msg->Path1, REMOTE_PATH_CAPACITY);
    const size_t secondLength = wcsnlen(msg->Path2, REMOTE_PATH_CAPACITY);
    const size_t directoryLength = wcsnlen(msg->CurrentDirectory, REMOTE_PATH_CAPACITY);
    if (firstLength == REMOTE_PATH_CAPACITY || secondLength == REMOTE_PATH_CAPACITY || directoryLength == REMOTE_PATH_CAPACITY ||
        strnlen(msg->ReleaseEvent, sizeof(msg->ReleaseEvent)) == sizeof(msg->ReleaseEvent))
        return;
    std::wstring path1(msg->Path1, firstLength);
    std::wstring path2(msg->Path2, secondLength);
    const std::wstring directory(msg->CurrentDirectory, directoryLength);

    if (!AcceptingRequests())
    {
        ReleaseRemoteClient(msg->ReleaseEvent);
        return;
    }
    int errID;
    SPLSalGetFullNameOwned(SG, path1, &errID, directory.c_str());
    SPLSalGetFullNameOwned(SG, path2, &errID, directory.c_str());

    if (!AcceptingRequests())
    {
        ReleaseRemoteClient(msg->ReleaseEvent);
        return;
    }
    const CFilecompPathContext pathContext = CaptureFilecompPathContext(*SG, *gPathService, directory);
    BOOL ok = FALSE;
    CFilecompThread* d = new CFilecompThread(
        path1.c_str(), path2.c_str(), TRUE, msg->ReleaseEvent, &pathContext, Instance);
    if (!d)
    {
        Error((HWND)NULL, IDS_LOWMEM);
    }
    else
    {
        ok = d->Create(ThreadQueue) != NULL;
        if (!ok)
            delete d;
    }

    if (!ok)
    {
        ReleaseRemoteClient(msg->ReleaseEvent);
    }
}
