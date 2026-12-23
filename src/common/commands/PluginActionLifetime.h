// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace sally::commands
{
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
    Lease AcquireConnecting(std::uint32_t ownerThread);
    Lease AcquireQuiescing(std::uint32_t ownerThread);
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
