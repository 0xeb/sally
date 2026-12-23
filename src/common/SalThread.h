// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#include <windows.h>

inline void SalSleep(DWORD milliseconds) { ::Sleep(milliseconds); }
inline DWORD SalGetCurrentThreadId() { return ::GetCurrentThreadId(); }
inline bool SalSetCurrentThreadPriority(int priority)
{
    return ::SetThreadPriority(::GetCurrentThread(), priority) != FALSE;
}
inline int SalGetCurrentThreadPriority() { return ::GetThreadPriority(::GetCurrentThread()); }
#include "SalSync.h"
typedef DWORD(WINAPI* SalThreadProc)(void* parameter);

inline HANDLE SalCreateThread(SalThreadProc proc, void* parameter, DWORD* threadId,
                              size_t stackSize = 0, bool suspended = false)
{
    return SAL_SYNC_TRACK(CreateThread(NULL, stackSize, proc, parameter, suspended ? CREATE_SUSPENDED : 0, threadId));
}
inline bool SalCloseThread(HANDLE thread) { return SAL_SYNC_TRACK(CloseHandle(thread)) != FALSE; }
inline bool SalGetExitCodeThread(HANDLE thread, DWORD* exitCode) { return ::GetExitCodeThread(thread, exitCode) != FALSE; }
inline DWORD SalResumeThread(HANDLE thread) { return ::ResumeThread(thread); }
inline bool SalSetThreadPriority(HANDLE thread, int priority) { return ::SetThreadPriority(thread, priority) != FALSE; }
inline int SalGetThreadPriority(HANDLE thread) { return ::GetThreadPriority(thread); }
inline bool SalTerminateThread(HANDLE thread, DWORD exitCode) { return ::TerminateThread(thread, exitCode) != FALSE; }
[[noreturn]] inline void SalExitCurrentThread(DWORD exitCode) { ::ExitThread(exitCode); }
#else
#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

inline void SalSleep(uint32_t milliseconds)
{
    if (milliseconds == 0)
        std::this_thread::yield();
    else
        std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}
inline uint32_t SalGetCurrentThreadId()
{
    static std::atomic<uint32_t> next{1};
    thread_local const uint32_t id = next++;
    return id;
}
inline bool SalSetCurrentThreadPriority(int priority)
{
    (void)priority;
    return true;
}
inline int SalGetCurrentThreadPriority() { return 0; }

#include "SalSync.h"
typedef DWORD (*SalThreadProc)(void* parameter);
#ifndef STILL_ACTIVE
#define STILL_ACTIVE 259u
#endif

struct SalThreadExit
{
    DWORD ExitCode;
};

struct CSalThreadObject : CSalWaitable
{
    std::atomic<int> References{2};
    DWORD ExitCode = STILL_ACTIVE;
    HANDLE StartGate = nullptr;
    std::thread Worker;
    std::once_flag Joined;
    void Join()
    {
        std::call_once(Joined, [this] {
            if (Worker.joinable() && Worker.get_id() != std::this_thread::get_id())
                Worker.join();
        });
    }
    void Settled() override { Join(); }
    ~CSalThreadObject()
    {
        if (StartGate != nullptr)
            SalCloseEvent(StartGate);
        if (Worker.joinable())
        {
            if (Worker.get_id() == std::this_thread::get_id())
                Worker.detach();
            else
                Worker.join();
        }
    }
    void Release() override
    {
        if (--References == 0)
            delete this;
    }
};

inline HANDLE SalCreateThread(SalThreadProc proc, void* parameter, DWORD* threadId,
                              size_t stackSize = 0, bool suspended = false)
{
    (void)stackSize;
    CSalThreadObject* object = new CSalThreadObject;
    object->ManualReset = true;
    if (suspended)
        object->StartGate = SalCreateEvent(true, false);
    std::atomic<uint32_t> id{0};
    std::atomic<bool> started{false};
    try
    {
        object->Worker = std::thread([object, proc, parameter, &id, &started] {
            id = SalGetCurrentThreadId();
            started = true;
            if (object->StartGate != nullptr)
                SalWaitForSingleObject(object->StartGate, INFINITE);
            DWORD code;
            try
            {
                code = proc(parameter);
            }
            catch (const SalThreadExit& exit)
            {
                code = exit.ExitCode;
            }
            {
                std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
                object->ExitCode = code;
            }
            SalSignalWaitable(object);
            object->Release();
        });
    }
    catch (...)
    {
        delete object;
        return nullptr;
    }
    while (!started)
        std::this_thread::yield();
    if (threadId != nullptr)
        *threadId = id;
    return object;
}
inline bool SalCloseThread(HANDLE thread)
{
    if (thread == nullptr)
        return false;
    static_cast<CSalThreadObject*>(thread)->Release();
    return true;
}
[[noreturn]] inline void SalExitCurrentThread(DWORD exitCode) { throw SalThreadExit{exitCode}; }
inline bool SalGetExitCodeThread(HANDLE thread, DWORD* exitCode)
{
    if (thread == nullptr || exitCode == nullptr)
        return false;
    CSalThreadObject* object = static_cast<CSalThreadObject*>(thread);
    {
        std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
        *exitCode = object->ExitCode;
    }
    if (*exitCode != STILL_ACTIVE)
        object->Join();
    return true;
}
inline DWORD SalResumeThread(HANDLE thread)
{
    CSalThreadObject* object = static_cast<CSalThreadObject*>(thread);
    if (object == nullptr || object->StartGate == nullptr)
        return 0;
    SalSetEvent(object->StartGate);
    return 1;
}
inline bool SalSetThreadPriority(HANDLE thread, int priority)
{
    (void)thread;
    (void)priority;
    return true;
}
inline int SalGetThreadPriority(HANDLE thread)
{
    (void)thread;
    return 0;
}
inline bool SalTerminateThread(HANDLE thread, DWORD exitCode)
{
    (void)thread;
    (void)exitCode;
    return false;
}
#endif
