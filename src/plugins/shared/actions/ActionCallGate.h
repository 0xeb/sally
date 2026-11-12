// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ThreadLifetime.h"
#include <cstdint>
#include <mutex>

namespace sally::plugin_actions
{
// One instance per provider DLL. Synchronous native dialogs retain admission
// until their C++ owners unwind, including after the last HWND is destroyed.
class ActionCallGate
{
public:
    class Lease
    {
    public:
        explicit Lease(ActionCallGate& gate) : Gate(gate)
        {
            std::lock_guard<std::mutex> lock(Gate.Mutex);
            if (!Gate.Closing && Gate.Calls != UINT64_MAX) { ++Gate.Calls; Active = true; }
        }
        ~Lease()
        {
            if (Active) { std::lock_guard<std::mutex> lock(Gate.Mutex); --Gate.Calls; }
        }
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        explicit operator bool() const { return Active; }
    private:
        ActionCallGate& Gate;
        bool Active = false;
    };
    void Resume()
    {
        std::lock_guard<std::mutex> lock(Mutex);
        Closing = false;
    }
    bool Release(bool force)
    {
        bool active;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            Closing = true; active = Calls != 0;
            if (active && !force) Closing = false;
        }
        if (active && force) ViewerThreadLifetime::RetainModuleUntilExit();
        return !active;
    }
private:
    std::mutex Mutex;
    std::uint64_t Calls = 0;
    bool Closing = false;
};
}
