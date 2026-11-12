// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace sally::commands
{
// A connection is a single DLL mapping, not the longer-lived installed plugin
// record. Old tokens never regain service when the same DLL is loaded again.
class PluginActionLifetime
{
    struct State;

public:
    enum class Phase { Inactive, Connecting, Serving, Quiescing, Retired, RetainedUntilExit };
    struct Identity
    {
        std::uint64_t Connection = 0;
        std::uint64_t Generation = 0;
        Phase Status = Phase::Inactive;
        std::size_t Leases = 0;
    };

    class Lease
    {
    public:
        Lease() = default;
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        Lease(Lease&& other) noexcept;
        Lease& operator=(Lease&& other) noexcept;
        ~Lease();
        explicit operator bool() const { return Owner != nullptr; }

    private:
        friend class PluginActionLifetime;
        std::shared_ptr<State> Owner;
        std::uint32_t Thread = 0;
        void Release() noexcept;
    };

    PluginActionLifetime();
    PluginActionLifetime(const PluginActionLifetime&) = delete;
    PluginActionLifetime& operator=(const PluginActionLifetime&) = delete;
    bool BeginConnection();
    bool CommitConnection();
    Identity Read() const;
    Lease Acquire(std::uint32_t ownerThread, std::uint64_t connection, std::uint64_t generation);
    Lease AcquireCurrent(std::uint32_t ownerThread);
    // Loader-only lease: initialization/export registration can reenter host
    // cleanup, but no endpoint action is callable until CommitConnection.
    Lease AcquireConnecting(std::uint32_t ownerThread);
    // Host teardown only, after ordinary action admission has been stopped.
    Lease AcquireQuiescing(std::uint32_t ownerThread);
    // Rejects admission before waiting. A caller with its own live callback
    // never waits for itself. Cancellation/window notification belongs to the
    // endpoint service and must happen outside this object's lock.
    bool Quiesce(std::uint32_t callerThread, std::chrono::milliseconds timeout);
    bool Restore();
    bool Retire();
    void RetainUntilExit();
    bool CanUnmap() const;

private:
    Lease AcquirePhase(std::uint32_t thread, std::uint64_t connection, std::uint64_t generation, Phase phase);
    std::shared_ptr<State> Shared;
};
}
