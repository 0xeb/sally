// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

//****************************************************************************
//
// Copyright (c) 2023 Open Salamander Authors
//
// This is a part of the Open Salamander SDK library.
//
//****************************************************************************

#include "precomp.h"
#include "common/SalSync.h"
#include "common/SalTime.h"
//#include <windows.h>
#ifdef _MSC_VER
#include <crtdbg.h>
#endif // _MSC_VER
#include <limits.h>
#include <process.h>
//#include <commctrl.h>
#include <ostream>

#if defined(_DEBUG) && defined(_MSC_VER) // without passing file+line to 'new' operator, list of memory leaks shows only 'crtdbg.h(552)'
#define new new (_NORMAL_BLOCK, __FILE__, __LINE__)
#endif

#include "spl_com.h"
#include "spl_base.h"
#include "dbg.h"
#include "auxtools.h"

//
// ****************************************************************************
// CThreadQueue
//

CThreadQueue::CThreadQueue(const char* queueName)
{
    QueueName = queueName;
    Head = NULL;
    Continue = SalCreateEvent(false, false);
}

CThreadQueue::~CThreadQueue()
{
    ClearFinishedThreads(); // no need for the critical section, only one thread should use it now
    if (Continue != NULL)
        SalCloseEvent(Continue);
    if (Head != NULL)
        TRACE_E("Some thread is still in " << QueueName << " queue!"); // after terminating a thread that waits for (or is currently terminating) another thread from the queue, otherwise it should not happen...
}

void CThreadQueue::ClearFinishedThreads()
{
    CThreadQueueItem* last = NULL;
    CThreadQueueItem* act = Head;
    while (act != NULL)
    {
        DWORD ec;
        if (act->Locks == 0 && (!SalGetExitCodeThread(act->Thread, &ec) || ec != STILL_ACTIVE))
        { // this thread is not locked and has already finished, remove it from the list
            if (last != NULL)
                last->Next = act->Next;
            else
                Head = act->Next;
            SalCloseThread(act->Thread);
            delete act;
            act = (last != NULL ? last->Next : Head);
        }
        else
        {
            last = act;
            act = act->Next;
        }
    }
}

BOOL CThreadQueue::Add(CThreadQueueItem* item)
{
    // first remove threads that already finished
    ClearFinishedThreads();

    // add a new thread
    if (item != NULL)
    {
        item->Next = Head;
        Head = item;
        return TRUE;
    }
    return FALSE;
}

BOOL CThreadQueue::FindAndLockItem(HANDLE thread)
{
    CS.Enter();

    CThreadQueueItem* act = Head; // try to find an open thread handle
    while (act != NULL)
    {
        if (act->Thread == thread)
        {
            act->Locks++;
            break;
        }
        act = act->Next;
    }

    CS.Leave();

    return act != NULL; // NULL = not found
}

void CThreadQueue::UnlockItem(HANDLE thread, BOOL deleteIfUnlocked)
{
    CS.Enter();

    CThreadQueueItem* last = NULL;
    CThreadQueueItem* act = Head; // try to find an open thread handle
    while (act != NULL)
    {
        if (act->Thread == thread)
            break;
        last = act;
        act = act->Next;
    }
    if (act != NULL) // always true (it was locked, so it could not be deleted)
    {
        if (act->Locks <= 0)
            TRACE_E("CThreadQueue::UnlockItem(): thread has not locks!");
        else
        {
            if (--(act->Locks) == 0 && deleteIfUnlocked) // thread is no longer locked and we should delete it
            {
                if (last != NULL)
                    last->Next = act->Next;
                else
                    Head = act->Next;
                SalCloseThread(act->Thread);
                delete act;
            }
        }
    }
    else
        TRACE_E("CThreadQueue::UnlockItem(): unable to find thread!"); // wasn't it locked, so it got deleted?

    CS.Leave();
}

BOOL CThreadQueue::WaitForExit(HANDLE thread, int milliseconds)
{
    CALL_STACK_MESSAGE2("CThreadQueue::WaitForExit(, %d)", milliseconds);
    BOOL ret = TRUE;
    if (thread != NULL)
    {
        if (FindAndLockItem(thread)) // thread handle found and locked - we can wait on it, then remove it
        {
            ret = SalWaitForSingleObject(thread, milliseconds) != WAIT_TIMEOUT;

            UnlockItem(thread, ret);
        }
    }
    else
        TRACE_E("CThreadQueue::WaitForExit(): Nothing to wait for (parameter 'thread'==NULL)!");
    return ret;
}

void CThreadQueue::KillThread(HANDLE thread, DWORD exitCode)
{
    CALL_STACK_MESSAGE2("CThreadQueue::KillThread(, %d)", exitCode);
    if (thread != NULL)
    {
        if (FindAndLockItem(thread)) // thread handle found and locked - we can terminate it, then remove it
        {
            SalTerminateThread(thread, exitCode);
            SalWaitForSingleObject(thread, INFINITE); // wait until the thread actually ends; sometimes it takes quite a while

            UnlockItem(thread, TRUE);
        }
    }
    else
        TRACE_E("CThreadQueue::KillThread(): Nothing to kill (parameter 'thread'==NULL)!");
}

BOOL CThreadQueue::KillAll(BOOL force, int waitTime, int forceWaitTime, DWORD exitCode)
{
    CALL_STACK_MESSAGE5("CThreadQueue::KillAll(%d, %d, %d, %d)", force, waitTime, forceWaitTime, exitCode);
    DWORD ti = SalGetTickCount();
    DWORD w = force ? forceWaitTime : waitTime;

    CS.Enter();

    // kill all threads that do not intend to finish on their own
    CThreadQueueItem* prevItem = NULL;
    CThreadQueueItem* item = Head;
    while (item != NULL)
    {
        BOOL leaveCS = FALSE;
        DWORD ec;
        if (SalGetExitCodeThread(item->Thread, &ec) && ec == STILL_ACTIVE)
        { // thread is most likely still running
            DWORD t = SalGetTickCount() - ti;
            if (w == INFINITE || t < w) // we still should wait
            {
                // release the queue for other threads (so they can, e.g., wait for a thread from the queue to finish and then exit themselves)
                CS.Leave();

                if (w == INFINITE || 50 < w - t)
                    SalSleep(50);
                else
                {
                    SalSleep(w - t);
                    ti -= w; // skip the wait check next time
                }

                CS.Enter();
                item = Head;
                prevItem = NULL;
                continue; // start from the beginning (the loop condition will be evaluated)
            }
            if (force) // kill it
            {
                TRACE_E("Thread has not ended itself, we must terminate it (" << QueueName << " queue).");
                SalTerminateThread(item->Thread, exitCode);
                SalWaitForSingleObject(item->Thread, INFINITE); // wait until the thread actually ends; sometimes it takes quite a while
                // if any thread waits for the thread we just killed to finish, let it take the queue for a moment
                // otherwise it will remain stuck in UnlockItem()
                leaveCS = item->Locks > 0;
            }
            else // without 'force' we just report that something is still running
            {
                TRACE_I("KillAll(): At least one thread is still running in " << QueueName << " queue.");
                ClearFinishedThreads(); // just for clarity while debugging
                CS.Leave();
                return FALSE;
            }
        }
        CThreadQueueItem* delItem = item;
        item = item->Next;
        if (delItem->Locks == 0) // handle can be closed, item deleted
        {
            if (Head == delItem)
                Head = item;
            else
                prevItem->Next = item;
            SalCloseThread(delItem->Thread);
            delete delItem;
        }
        else
            prevItem = delItem; // we must leave the handle, so the item too

        if (leaveCS)
        {
            // release the queue for other threads (so they can, e.g., wait for a thread from the queue to finish and then exit themselves)
            CS.Leave();

            SalSleep(50); // a moment to take over the queue and possibly let the thread finish (before we go kill it like all the others)

            CS.Enter();
            item = Head;
            prevItem = NULL;
            continue; // start from the beginning (the loop condition will be evaluated)
        }
    }

    CS.Leave();
    return TRUE;
}

struct CThreadBaseData
{
    unsigned(WINAPI* Body)(void*);
    void* Param;
    HANDLE Continue;
};

DWORD WINAPI
CThreadQueue::ThreadBase(void* param)
{
    CThreadBaseData* d = (CThreadBaseData*)param;

    // copy data to the stack ('d' becomes invalid after 'Continue')
    unsigned(WINAPI * threadBody)(void*) = d->Body;
    void* threadParam = d->Param;

    SalSetEvent(d->Continue); // let the main thread continue
    d = NULL;

    // start our thread
    return SalamanderDebug->CallWithCallStack(threadBody, threadParam);
}

HANDLE
CThreadQueue::StartThread(unsigned(WINAPI* body)(void*), void* param, unsigned stack_size,
                          HANDLE* threadHandle, DWORD* threadID)
{
    CALL_STACK_MESSAGE2("CThreadQueue::StartThread(, , %d, ,)", stack_size);
    if (threadHandle != NULL)
        *threadHandle = NULL;
    if (threadID != NULL)
        *threadID = 0;
    if (Continue == NULL)
    {
        TRACE_E("Unable to start thread, because Continue event was not created.");
        return NULL;
    }

    CS.Enter();

    CThreadBaseData data;
    data.Body = body;
    data.Param = param;
    data.Continue = Continue;

    // start the thread; we do not use _beginthreadex(), because since VC2015 it has a side effect of
    // another load of this module (plugin), which would be freed on normal shutdown,
    // but when we use TerminateThread(), the module stays loaded until the process exits,
    // Salamander then runs global destructors and this can lead
    // to unexpected crashes because all plugin interfaces are already released (e.g.
    // SalamanderDebug)
    DWORD tid;
    HANDLE thread = SalCreateThread(CThreadQueue::ThreadBase, &data, &tid, stack_size, true);
    if (thread == NULL)
    {
        TRACE_E("Unable to start thread.");

        CS.Leave();

        return NULL;
    }
    else
    {
        // add the thread to this plugin's thread queue
        if (!Add(new CThreadQueueItem(thread, tid)))
        {
            TRACE_E("Unable to add thread to the queue.");
            SalTerminateThread(thread, 666);          // it is suspended, so it will not be in any critical section, etc.
            SalWaitForSingleObject(thread, INFINITE); // wait until the thread actually ends; sometimes it takes quite a while
            SalCloseThread(thread);

            CS.Leave();

            return NULL;
        }

        // write before the thread runs (ensures it has not finished and its object is not deallocated)
        if (threadHandle != NULL)
            *threadHandle = thread;
        if (threadID != NULL)
            *threadID = tid;

        SalamanderDebug->TraceAttachThread(thread, tid);
        SalResumeThread(thread);

        SalWaitForSingleObject(Continue, INFINITE); // wait for data handoff to CThreadQueue::ThreadBase

        CS.Leave();

        return thread;
    }
}

//
// ****************************************************************************
// CThread
//

CThread::CThread(const wchar_t* name)
{
    if (name != NULL)
        Name = name;
    Thread = NULL;
}

unsigned WINAPI
CThread::UniversalBody(void* param)
{
    CThread* thread = (CThread*)param;
    CALL_STACK_MESSAGE2("CThread::UniversalBody(thread name = \"%ls\")", thread->Name.c_str());
    SalamanderDebug->SetThreadNameInVCAndTrace(thread->Name.c_str());

    unsigned ret = thread->Body(); // start of the thread body

    delete thread; // destroy thread object
    return ret;
}

HANDLE
CThread::Create(CThreadQueue& queue, unsigned stack_size, DWORD* threadID)
{
    // WARNING: after calling StartThread() 'this' may be invalid (so the write to 'Thread' is inside)
    return queue.StartThread(UniversalBody, this, stack_size, &Thread, threadID);
}
