// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <memory>

namespace sally::operations
{
// Synchronous native operation scopes nest on the owning UI thread. Plugins
// report custom omissions through the optional C capability; DLL-local TLS is
// deliberately never used for the executable's accumulator.
class OutcomeScope
{
    inline static thread_local OutcomeScope* Current = nullptr;
    OutcomeScope* Previous;
    std::shared_ptr<std::atomic_bool> Incomplete = std::make_shared<std::atomic_bool>(false);
public:
    OutcomeScope() : Previous(Current) { Current = this; }
    ~OutcomeScope()
    {
        if (Incomplete->load() && Previous) Previous->Incomplete->store(true);
        Current = Previous;
    }
    OutcomeScope(const OutcomeScope&) = delete;
    OutcomeScope& operator=(const OutcomeScope&) = delete;
    bool FullSuccess(bool success) const { return success && !Incomplete->load(); }
    static std::shared_ptr<std::atomic_bool> CurrentFlag() { return Current ? Current->Incomplete : std::shared_ptr<std::atomic_bool>{}; }
    static bool Omitted()
    {
        if (!Current) return false;
        Current->Incomplete->store(true);
        return true;
    }
};
}
