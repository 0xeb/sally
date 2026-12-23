// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#include <windows.h>
#else
#include <mutex>
#endif

class CSalLock
{
public:
#ifdef _WIN32
    CSalLock() { InitializeCriticalSection(&Section); }
    ~CSalLock() { DeleteCriticalSection(&Section); }
    void Enter() { EnterCriticalSection(&Section); }
    void Leave() { LeaveCriticalSection(&Section); }
    bool TryEnter() { return TryEnterCriticalSection(&Section) != FALSE; }
    long RecursionCount() const { return Section.RecursionCount; }
#else
    CSalLock() = default;
    void Enter() { Mutex.lock(); ++Depth; }
    void Leave() { --Depth; Mutex.unlock(); }
    bool TryEnter()
    {
        if (!Mutex.try_lock())
            return false;
        ++Depth;
        return true;
    }
    long RecursionCount() const { return Depth; }
#endif

    CSalLock(const CSalLock&) = delete;
    CSalLock& operator=(const CSalLock&) = delete;

private:
#ifdef _WIN32
    CRITICAL_SECTION Section;
#else
    std::recursive_mutex Mutex;
    long Depth = 0;
#endif
};
