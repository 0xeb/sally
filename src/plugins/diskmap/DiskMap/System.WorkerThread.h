// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <process.h>
#include <memory>
#include <atomic>
#include "System.Lock.h"
#include "System.RWLock.h"

class CWorkerThread;

typedef DWORD_PTR(WINAPI* PWORKERTHREAD_START_ROUTINE)(
    CWorkerThread* thread,
    LPVOID lpThreadParameter);

class CMyThreadQueue : public CThreadQueue
{
public:
    CMyThreadQueue(const char* queueName /* e.g., "DemoPlug Viewers" */) : CThreadQueue(queueName) {}

    bool Add(HANDLE hThread, DWORD tid)
    {
        std::unique_ptr<CThreadQueueItem> item;
        try { item.reset(new CThreadQueueItem(hThread, tid)); }
        catch (...) { return false; }
        CS.Enter();
        const bool added = CThreadQueue::Add(item.get()) != FALSE;
        if (added) item.release();
        CS.Leave();
        return added;
    }
};

extern CMyThreadQueue ThreadQueue;

/************************************************************************/
/*  ?:  START                                                           */
/*                                                                      */
/*  0:  INIT                                                            */
/*                                                                      */
/*  1:  RUN / SUSPEND          -- 4:  ABORTING                          */
/*                                                                      */
/*  3:  FINISHED                  6:  ABORTED                           */
/*                                                                      */
/*                                                                      */
/*                                                                      */
/************************************************************************/

class CWorkerThread
{
protected:
    DWORD _threadId;
    HANDLE _hThread;
    PWORKERTHREAD_START_ROUTINE _proc;
    LPVOID _lpParam;
    HWND _owner;
    UINT _msg;
    LPVOID _msgLParam;
    volatile BOOL _doDelete;

    volatile BOOL _finished;
    volatile LONG _abort;

    static DWORD WINAPI s_ThreadProc(LPVOID lpParam)
    {
        DWORD_PTR result = NULL;
        CWorkerThread* self = (CWorkerThread*)lpParam;

        try { if (!self->Aborting()) result = self->_proc(self, self->_lpParam); }
        catch (...) { result = FALSE; }

        self->_innerlock->Enter();
        if (self->_owner)
            PostMessage(self->_owner, self->_msg, result, (LPARAM)self->_msgLParam);
        self->_finished = TRUE;
        if (self->_doDelete)
        {
            self->_innerlock->Leave();
            delete self;
        }
        else
        {
            self->_innerlock->Leave();
        }
        return 0;
    }

    std::unique_ptr<CLock> _innerlock;
    std::unique_ptr<CLock> _lock;
    std::unique_ptr<CRWLock> _rwlock;

public:
    CWorkerThread(CWorkerThread** setToThis, PWORKERTHREAD_START_ROUTINE proc, LPVOID lpParam, HWND owner,
                  UINT msg, LPVOID msgLParam, BOOL selfDelete = TRUE, BOOL suspended = FALSE)
    {
        // Petr: we cannot wait for the constructor to return; the external pointer is already used in a thread that
        // runs during construction
        if (setToThis != NULL)
            *setToThis = this;

        this->_threadId = 0;
        this->_hThread = NULL;
        this->_proc = proc;
        this->_lpParam = lpParam;
        this->_owner = owner;
        this->_msg = msg;
        this->_msgLParam = msgLParam;

        this->_abort = FALSE;
        this->_finished = FALSE;
        this->_innerlock.reset(new CLock());
        this->_lock.reset(new CLock());
        this->_rwlock.reset(new CRWLock());

        this->_doDelete = FALSE; // the thread may finish before CreateThread() returns, so postpone deletion

        this->_hThread = CreateThread(
            NULL,                               // default security attributes
            0,                                  // use default stack size
            CWorkerThread::s_ThreadProc,        // thread function
            this,                               // argument to thread function
            CREATE_SUSPENDED,                  // admit the real handle before any plugin frame executes
            &this->_threadId);                  // returns the thread identifier

        if (this->_hThread && !ThreadQueue.Add(this->_hThread, this->_threadId))
        {
            // The initial entry has never executed. Failed registration cannot
            // leave untracked plugin code running after unload.
            TerminateThread(this->_hThread, 1);
            WaitForSingleObject(this->_hThread, INFINITE);
            CloseHandle(this->_hThread); this->_hThread = nullptr;
        }
        if (this->_hThread && !suspended && ResumeThread(this->_hThread) == DWORD(-1))
        {
            TerminateThread(this->_hThread, 1);
            ThreadQueue.WaitForExit(this->_hThread, INFINITE);
            this->_hThread = nullptr;
        }
        if (!this->_hThread) this->_finished = TRUE;
        if (selfDelete)
            this->SetSelfDelete(selfDelete); // deletion of the object is now possible
    }
    ~CWorkerThread()
    {
        this->_innerlock->Enter();
        this->_doDelete = FALSE;
        this->_innerlock->Leave();
        this->Abort(FALSE);

        while (!this->_finished)
            Sleep(0);
        this->_hThread = NULL; // let ThreadQueue close the thread handle
        //Beep(500, 100);
    }

    CLock* GetLock() { return this->_lock.get(); }
    CRWLock* GetRWLock() { return this->_rwlock.get(); }

    bool Started() const { return _hThread != nullptr; }
    void DisableNotifications()
    {
        _innerlock->Enter(); _owner = nullptr; _innerlock->Leave();
    }
    void SetSelfDelete(BOOL selfDelete) //after calling with TRUE, references to the object are unsafe and it may be destroyed at any time
    {
        this->_innerlock->Enter();
        if (this->_doDelete != selfDelete)
        {
            if (!this->_finished)
            {
                this->_doDelete = selfDelete;
            }
            else //if the thread has already finished
            {
                if (selfDelete) //wants to delete me, so delete...
                {
                    this->_innerlock->Leave(); //first release the lock
                    delete this;               //destroy ourselves
                    return;                    //and exit quickly
                }
            }
        }
        this->_innerlock->Leave();
    }
    BOOL IsSelfDelete() const
    {
        return this->_doDelete;
    }

    inline BOOL Aborting() //check from the worker thread
    {
        return this->_abort;
    }
    BOOL Abort(BOOL wait = FALSE, DWORD maxwait = INFINITE) //from the controller thread to stop the worker thread
    {
        InterlockedExchange(&this->_abort, TRUE);
        if (wait)
        {
            return ThreadQueue.WaitForExit(this->_hThread, maxwait);
        }
        return TRUE;
    }
    BOOL IsActive()
    {
        if (!this->_hThread)
            return FALSE;
        return !ThreadQueue.WaitForExit(this->_hThread, 0);
    }
};
