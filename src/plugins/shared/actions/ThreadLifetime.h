// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <mutex>
#include <vector>

namespace sally::plugin_actions
{
// Windows disappearing is not a thread-completion boundary. Retain the real
// handles through the final DLL/COM destructors and the kernel's exit signal.
class ViewerThreadLifetime
{
public:
    using ThreadCreator = decltype(&CreateThread);
    explicit ViewerThreadLifetime(ThreadCreator creator = &CreateThread) : Creator(creator) {}
    ~ViewerThreadLifetime();
    ViewerThreadLifetime(const ViewerThreadLifetime&) = delete;
    ViewerThreadLifetime& operator=(const ViewerThreadLifetime&) = delete;
    bool Start(LPTHREAD_START_ROUTINE entry, void* parameter) noexcept;
    // For existing SDK thread launchers: caller retains the module until drain.
    bool TrackCurrentThread() noexcept;
    bool Empty();
    bool WaitForExit(DWORD timeoutMilliseconds, bool pumpSentMessages = true);
    static bool RetainModuleUntilExit();

private:
    void ReapCompleted(); // Mutex held
    ThreadCreator Creator;
    std::mutex Mutex;
    std::vector<HANDLE> Threads;
};
}
