// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#ifdef _WIN32
#if defined(HANDLES) && !defined(SAL_SYNC_UNTRACKED)
#define SAL_SYNC_TRACK(call) HANDLES(call)
#else
#define SAL_SYNC_TRACK(call) call
#endif
#if defined(_WIN32_WINNT) && _WIN32_WINNT < 0x0600
extern "C" __declspec(dllimport) HANDLE WINAPI CreateMutexExW(LPSECURITY_ATTRIBUTES attributes, LPCWSTR name, DWORD flags, DWORD access);
#endif

inline HANDLE SalCreateEvent(bool manualReset, bool initialState)
{
    return SAL_SYNC_TRACK(CreateEventW(NULL, manualReset ? TRUE : FALSE, initialState ? TRUE : FALSE, NULL));
}
inline bool SalCloseEvent(HANDLE event) { return SAL_SYNC_TRACK(CloseHandle(event)) != FALSE; }
inline bool SalSetEvent(HANDLE event) { return ::SetEvent(event) != FALSE; }
inline bool SalPulseEvent(HANDLE event) { return ::PulseEvent(event) != FALSE; }
inline HANDLE SalCreateMutex(bool initialOwner)
{
    return SAL_SYNC_TRACK(CreateMutexW(NULL, initialOwner ? TRUE : FALSE, NULL));
}
inline bool SalReleaseMutex(HANDLE mutex) { return ::ReleaseMutex(mutex) != FALSE; }
inline bool SalCloseMutex(HANDLE mutex) { return SAL_SYNC_TRACK(CloseHandle(mutex)) != FALSE; }
inline HANDLE SalOpenNamedMutexForWait(const wchar_t* name) { return CreateMutexExW(NULL, name, 0, SYNCHRONIZE); }
inline bool SalNamedMutexExists(const wchar_t* name, DWORD& error)
{
    const HANDLE mutex = ::OpenMutexW(SYNCHRONIZE, FALSE, name);
    if (mutex == NULL)
    {
        error = ::GetLastError();
        return false;
    }
    error = ERROR_SUCCESS;
    ::CloseHandle(mutex);
    return true;
}
inline bool SalCloseWaitable(HANDLE object) { return SAL_SYNC_TRACK(CloseHandle(object)) != FALSE; }
inline bool SalResetEvent(HANDLE event) { return ::ResetEvent(event) != FALSE; }
inline DWORD SalWaitForSingleObject(HANDLE object, DWORD milliseconds) { return ::WaitForSingleObject(object, milliseconds); }
inline DWORD SalWaitForMultipleObjects(DWORD count, const HANDLE* objects, bool waitAll, DWORD milliseconds)
{
    return ::WaitForMultipleObjects(count, objects, waitAll ? TRUE : FALSE, milliseconds);
}
#else
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

struct CSalWaitable
{
    bool Signaled = false;
    bool ManualReset = true;
    unsigned Pulses = 0;
    virtual ~CSalWaitable() = default;
    virtual void Release() { delete this; }
    virtual bool IsReady() const { return Signaled; }
    virtual void Settled() {}
    virtual void Acquire()
    {
        if (!ManualReset)
            Signaled = false;
    }
};

struct CSalMutexWaitable : CSalWaitable
{
    std::thread::id Owner;
    unsigned Count = 0;
    bool IsReady() const override { return Count == 0 || Owner == std::this_thread::get_id(); }
    void Acquire() override
    {
        Owner = std::this_thread::get_id();
        Count++;
    }
};

namespace sal_sync_detail
{
template <class T>
struct Undestroyed
{
    union
    {
        T Value;
    };
    constexpr Undestroyed() : Value() {}
    ~Undestroyed() {}
};
inline std::mutex& Lock()
{
    static Undestroyed<std::mutex> lock;
    return lock.Value;
}
inline std::condition_variable& Changed()
{
    static Undestroyed<std::condition_variable> changed;
    return changed.Value;
}
inline CSalWaitable* Object(HANDLE h) { return static_cast<CSalWaitable*>(h); }

inline bool TryAcquire(DWORD count, const HANDLE* objects, bool waitAll, DWORD& result, const unsigned* pulses)
{
    if (waitAll)
    {
        for (DWORD i = 0; i < count; i++)
            if (!Object(objects[i])->IsReady())
                return false;
        for (DWORD i = 0; i < count; i++)
            Object(objects[i])->Acquire();
        result = WAIT_OBJECT_0;
        return true;
    }
    for (DWORD i = 0; i < count; i++)
    {
        CSalWaitable* object = Object(objects[i]);
        if (object->IsReady() || (pulses != nullptr && object->Pulses != pulses[i]))
        {
            object->Acquire();
            result = WAIT_OBJECT_0 + i;
            return true;
        }
    }
    return false;
}
}

inline void SalSignalWaitable(CSalWaitable* object)
{
    {
        std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
        object->Signaled = true;
    }
    sal_sync_detail::Changed().notify_all();
}

inline HANDLE SalCreateEvent(bool manualReset, bool initialState)
{
    CSalWaitable* event = new CSalWaitable;
    event->ManualReset = manualReset;
    event->Signaled = initialState;
    return event;
}
inline bool SalCloseEvent(HANDLE event)
{
    if (event == nullptr)
        return false;
    sal_sync_detail::Object(event)->Release();
    return true;
}
inline bool SalSetEvent(HANDLE event)
{
    if (event == nullptr)
        return false;
    SalSignalWaitable(sal_sync_detail::Object(event));
    return true;
}
inline bool SalPulseEvent(HANDLE event)
{
    if (event == nullptr)
        return false;
    {
        std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
        sal_sync_detail::Object(event)->Pulses++;
        sal_sync_detail::Object(event)->Signaled = false;
    }
    sal_sync_detail::Changed().notify_all();
    return true;
}
inline bool SalResetEvent(HANDLE event)
{
    if (event == nullptr)
        return false;
    std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
    sal_sync_detail::Object(event)->Signaled = false;
    return true;
}
inline HANDLE SalCreateMutex(bool initialOwner)
{
    CSalMutexWaitable* mutex = new CSalMutexWaitable;
    if (initialOwner)
        mutex->Acquire();
    return mutex;
}
inline bool SalReleaseMutex(HANDLE mutex)
{
    if (mutex == nullptr)
        return false;
    CSalMutexWaitable* object = static_cast<CSalMutexWaitable*>(sal_sync_detail::Object(mutex));
    {
        std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
        if (object->Count == 0 || object->Owner != std::this_thread::get_id())
            return false;
        if (--object->Count == 0)
            object->Owner = std::thread::id();
    }
    sal_sync_detail::Changed().notify_all();
    return true;
}
inline bool SalCloseMutex(HANDLE mutex) { return SalCloseEvent(mutex); }
inline bool SalCloseWaitable(HANDLE object) { return SalCloseEvent(object); }
inline DWORD SalWaitForMultipleObjects(DWORD count, const HANDLE* objects, bool waitAll, DWORD milliseconds)
{
    if (count == 0 || objects == nullptr)
        return WAIT_FAILED;
    for (DWORD i = 0; i < count; i++)
        if (objects[i] == nullptr)
            return WAIT_FAILED;
    std::unique_lock<std::mutex> guard(sal_sync_detail::Lock());
    DWORD result = WAIT_FAILED;
    unsigned pulseStorage[8];
    std::unique_ptr<unsigned[]> pulseHeap(count > 8 ? new unsigned[count] : nullptr);
    unsigned* pulses = count > 8 ? pulseHeap.get() : pulseStorage;
    for (DWORD i = 0; i < count; i++)
        pulses[i] = sal_sync_detail::Object(objects[i])->Pulses;
    auto ready = [&] { return sal_sync_detail::TryAcquire(count, objects, waitAll, result, pulses); };
    if (milliseconds == INFINITE)
        sal_sync_detail::Changed().wait(guard, ready);
    else if (!sal_sync_detail::Changed().wait_for(guard, std::chrono::milliseconds(milliseconds), ready))
        return WAIT_TIMEOUT;
    guard.unlock();
    if (result >= WAIT_OBJECT_0 && result < WAIT_OBJECT_0 + count)
    {
        if (waitAll)
            for (DWORD i = 0; i < count; i++)
                sal_sync_detail::Object(objects[i])->Settled();
        else
            sal_sync_detail::Object(objects[result - WAIT_OBJECT_0])->Settled();
    }
    return result;
}
inline DWORD SalWaitForSingleObject(HANDLE object, DWORD milliseconds)
{
    return SalWaitForMultipleObjects(1, &object, false, milliseconds);
}
#endif
