// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ThreadLifetime.h"
#include <algorithm>
#include <memory>
#include <new>

namespace sally::plugin_actions
{
namespace
{
struct Invocation
{
    LPTHREAD_START_ROUTINE Entry = nullptr;
    void* Parameter = nullptr;
    HMODULE Module = nullptr;
};
DWORD WINAPI ThreadEntry(void* value)
{
    auto invocation = std::unique_ptr<Invocation>(static_cast<Invocation*>(value));
    const auto result = invocation->Entry(invocation->Parameter);
    const auto module = invocation->Module;
    invocation.reset(); // every C++ destructor must finish before dropping the module
    if (module) FreeLibraryAndExitThread(module, result);
    ExitThread(result); // a host can also link this module directly into its EXE
}
struct ModuleReference
{
    HMODULE Handle = nullptr;
    ~ModuleReference()
    {
        const auto error = GetLastError();
        if (Handle) FreeLibrary(Handle);
        SetLastError(error);
    }
};
}

ViewerThreadLifetime::~ViewerThreadLifetime()
{
    // Normal unload has drained. A permanently pinned module is destroyed only
    // during process termination, after Windows has stopped the other threads.
    for (const auto thread : Threads) if (thread) CloseHandle(thread);
}
void ViewerThreadLifetime::ReapCompleted()
{
    Threads.erase(std::remove_if(Threads.begin(), Threads.end(), [](HANDLE thread) {
        if (!thread || WaitForSingleObject(thread, 0) != WAIT_OBJECT_0) return false;
        CloseHandle(thread);
        return true;
    }), Threads.end());
}
bool ViewerThreadLifetime::Start(LPTHREAD_START_ROUTINE entry, void* parameter) noexcept
{
    if (!entry) { SetLastError(ERROR_INVALID_PARAMETER); return false; }
    try
    {
        ModuleReference module;
        HMODULE owner = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<LPCWSTR>(&ThreadEntry), &owner)) return false;
        // The main executable cannot be unloaded. DLL workers need their own
        // reference even on older hosts, whose forced unload can ignore refusal.
        if (owner != GetModuleHandleW(nullptr)) module.Handle = owner;
        auto invocation = std::make_unique<Invocation>();
        invocation->Entry = entry; invocation->Parameter = parameter; invocation->Module = module.Handle;
        std::lock_guard<std::mutex> lock(Mutex);
        ReapCompleted();
        Threads.push_back(nullptr); // allocate before starting any plugin code
        const auto thread = Creator(nullptr, 0, ThreadEntry, invocation.get(), 0, nullptr);
        if (!thread)
        {
            const auto error = GetLastError();
            Threads.pop_back();
            SetLastError(error);
            return false;
        }
        Threads.back() = thread;
        invocation.release();
        module.Handle = nullptr; // ThreadEntry releases it at the OS exit boundary
        return true;
    }
    catch (const std::bad_alloc&) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return false; }
    catch (...) { SetLastError(ERROR_INTERNAL_ERROR); return false; }
}
bool ViewerThreadLifetime::TrackCurrentThread() noexcept
{
    HANDLE thread = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &thread, SYNCHRONIZE, FALSE, 0)) return false;
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        ReapCompleted();
        Threads.push_back(thread);
        return true;
    }
    catch (...) { CloseHandle(thread); return false; }
}
bool ViewerThreadLifetime::Empty()
{
    std::lock_guard<std::mutex> lock(Mutex);
    ReapCompleted();
    return Threads.empty();
}
bool ViewerThreadLifetime::WaitForExit(DWORD timeoutMilliseconds, bool pumpSentMessages)
{
    const auto start = GetTickCount64();
    while (!Empty())
    {
        const auto elapsed = GetTickCount64() - start;
        if (elapsed >= timeoutMilliseconds) return false;
        const auto wait = (std::min<DWORD>)(20, timeoutMilliseconds - static_cast<DWORD>(elapsed));
        if (pumpSentMessages)
        {
            MsgWaitForMultipleObjectsEx(0, nullptr, wait, QS_SENDMESSAGE, MWMO_INPUTAVAILABLE);
            MSG message{};
            PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
        }
        else Sleep(wait);
    }
    return true;
}
bool ViewerThreadLifetime::RetainModuleUntilExit()
{
    HMODULE owner = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&ThreadEntry), &owner) != FALSE;
}
}
