// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <mutex>
#include <vector>

namespace sally::plugin_actions
{
class ViewerThreadLifetime
{
public:
    using ThreadCreator = decltype(&CreateThread);
    explicit ViewerThreadLifetime(ThreadCreator creator = &CreateThread) : Creator(creator) {}
    ~ViewerThreadLifetime();
    ViewerThreadLifetime(const ViewerThreadLifetime&) = delete;
    ViewerThreadLifetime& operator=(const ViewerThreadLifetime&) = delete;
    bool Start(LPTHREAD_START_ROUTINE entry, void* parameter) noexcept;
    bool TrackCurrentThread() noexcept;
    bool Empty();
    bool WaitForExit(DWORD timeoutMilliseconds, bool pumpSentMessages = true);
    static bool RetainModuleUntilExit();

private:
    void ReapCompleted();
    ThreadCreator Creator;
    std::mutex Mutex;
    std::vector<HANDLE> Threads;
};
}
