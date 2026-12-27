// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../actions/ThreadLifetime.h"
#include "common/SalThread.h"
#include "SalWin32PosixGdi.h"
#include <algorithm>
#include <chrono>
#include <dlfcn.h>

namespace sally::plugin_actions
{
ViewerThreadLifetime::~ViewerThreadLifetime()
{
    for (const auto thread : Threads)
        if (thread)
            SalCloseThread(thread);
}

void ViewerThreadLifetime::ReapCompleted()
{
    Threads.erase(std::remove_if(Threads.begin(), Threads.end(), [](HANDLE thread) {
        if (!thread || SalWaitForSingleObject(thread, 0) != WAIT_OBJECT_0)
            return false;
        SalCloseThread(thread);
        return true;
    }), Threads.end());
}

bool ViewerThreadLifetime::Start(LPTHREAD_START_ROUTINE entry, void* parameter) noexcept
{
    if (!entry)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return false;
    }
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        ReapCompleted();
        Threads.push_back(nullptr);
        const HANDLE thread = Creator(nullptr, 0, entry, parameter, 0, nullptr);
        if (!thread)
        {
            Threads.pop_back();
            return false;
        }
        Threads.back() = thread;
        return true;
    }
    catch (const std::bad_alloc&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return false;
    }
}

bool ViewerThreadLifetime::TrackCurrentThread() noexcept
{
    SetLastError(ERROR_NOT_SUPPORTED);
    return false;
}

bool ViewerThreadLifetime::Empty()
{
    std::lock_guard<std::mutex> lock(Mutex);
    ReapCompleted();
    return Threads.empty();
}

bool ViewerThreadLifetime::WaitForExit(DWORD timeoutMilliseconds, bool  )
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMilliseconds);
    while (!Empty())
    {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        SalPluginSleep(10);
    }
    return true;
}

bool ViewerThreadLifetime::RetainModuleUntilExit()
{
    static void* const pinned = []() -> void* {
        Dl_info info{};
        if (!dladdr(reinterpret_cast<const void*>(&RetainModuleUntilExit), &info) || !info.dli_fname)
            return nullptr;
        void* const kept = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL);
        if (kept != nullptr)
            SalPosixModulePinned = true;
        return kept;
    }();
    return pinned != nullptr;
}
}
