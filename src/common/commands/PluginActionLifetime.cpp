// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PluginActionLifetime.h"
#include <atomic>
#include <condition_variable>
#include <limits>
#include <map>
#include <mutex>
#include <utility>

namespace sally::commands
{
namespace
{
std::atomic<std::uint64_t> NextConnection{1};
std::uint64_t AllocateConnection()
{
    auto value = NextConnection.load(std::memory_order_relaxed);
    while (value && value < (std::numeric_limits<std::uint64_t>::max)())
        if (NextConnection.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
            return value;
    return 0; // Exhaustion fails closed; no wraparound can revive an old token.
}
}

struct PluginActionLifetime::State
{
    std::mutex Mutex;
    std::condition_variable Drained;
    Identity Current;
    std::map<std::uint32_t, std::size_t> Threads;
};

PluginActionLifetime::PluginActionLifetime() : Shared(std::make_shared<State>()) {}

PluginActionLifetime::Lease::Lease(Lease&& other) noexcept
    : Owner(std::move(other.Owner)), Thread(std::exchange(other.Thread, 0)) {}

PluginActionLifetime::Lease& PluginActionLifetime::Lease::operator=(Lease&& other) noexcept
{
    if (this != &other)
    {
        Release();
        Owner = std::move(other.Owner);
        Thread = std::exchange(other.Thread, 0);
    }
    return *this;
}

PluginActionLifetime::Lease::~Lease() { Release(); }

void PluginActionLifetime::Lease::Release() noexcept
{
    auto owner = std::move(Owner);
    if (!owner)
        return;
    {
        std::lock_guard<std::mutex> lock(owner->Mutex);
        --owner->Current.Leases;
        const auto thread = owner->Threads.find(Thread);
        if (--thread->second == 0)
            owner->Threads.erase(thread);
        Thread = 0;
    }
    owner->Drained.notify_all();
}

bool PluginActionLifetime::BeginConnection()
{
    std::lock_guard<std::mutex> lock(Shared->Mutex);
    auto& current = Shared->Current;
    if (current.Leases || (current.Status != Phase::Inactive && current.Status != Phase::Retired))
        return false;
    const auto connection = AllocateConnection();
    if (!connection)
        return false;
    current = {connection, 1, Phase::Connecting, 0};
    return true;
}

bool PluginActionLifetime::CommitConnection()
{
    std::lock_guard<std::mutex> lock(Shared->Mutex);
    if (Shared->Current.Status != Phase::Connecting)
        return false;
    Shared->Current.Status = Phase::Serving;
    return true;
}

PluginActionLifetime::Identity PluginActionLifetime::Read() const
{
    std::lock_guard<std::mutex> lock(Shared->Mutex);
    return Shared->Current;
}

PluginActionLifetime::Lease PluginActionLifetime::Acquire(std::uint32_t ownerThread,
    std::uint64_t connection, std::uint64_t generation)
{
    return AcquirePhase(ownerThread, connection, generation, Phase::Serving);
}

PluginActionLifetime::Lease PluginActionLifetime::AcquirePhase(std::uint32_t ownerThread,
    std::uint64_t connection, std::uint64_t generation, Phase phase)
{
    Lease result;
    if (!ownerThread)
        return result;
    std::lock_guard<std::mutex> lock(Shared->Mutex);
    auto& current = Shared->Current;
    if (current.Status != phase || current.Connection != connection || current.Generation != generation)
        return result;
    ++Shared->Threads[ownerThread];
    ++current.Leases;
    result.Thread = ownerThread;
    result.Owner = Shared;
    return result;
}

PluginActionLifetime::Lease PluginActionLifetime::AcquireCurrent(std::uint32_t ownerThread)
{
    const auto identity = Read();
    return Acquire(ownerThread, identity.Connection, identity.Generation);
}

PluginActionLifetime::Lease PluginActionLifetime::AcquireConnecting(std::uint32_t ownerThread)
{
    const auto identity = Read();
    return AcquirePhase(ownerThread, identity.Connection, identity.Generation, Phase::Connecting);
}

PluginActionLifetime::Lease PluginActionLifetime::AcquireQuiescing(std::uint32_t ownerThread)
{
    const auto identity = Read();
    return AcquirePhase(ownerThread, identity.Connection, identity.Generation, Phase::Quiescing);
}

bool PluginActionLifetime::Quiesce(std::uint32_t callerThread, std::chrono::milliseconds timeout)
{
    std::unique_lock<std::mutex> lock(Shared->Mutex);
    auto& current = Shared->Current;
    if (current.Status == Phase::RetainedUntilExit)
        return false;
    if (current.Status == Phase::Inactive || current.Status == Phase::Retired)
        return current.Leases == 0;
    if (current.Status != Phase::Quiescing)
    {
        current.Status = Phase::Quiescing;
        if (current.Generation == (std::numeric_limits<std::uint64_t>::max)())
        {
            current.Status = Phase::RetainedUntilExit;
            return false;
        }
        ++current.Generation;
    }
    if (!current.Leases)
        return true;
    if (Shared->Threads.count(callerThread))
        return false;
    const auto connection = current.Connection;
    const auto generation = current.Generation;
    const bool settled = Shared->Drained.wait_for(lock, timeout,
        [&] { return current.Connection != connection || current.Generation != generation ||
                     current.Status != Phase::Quiescing || current.Leases == 0; });
    return settled && current.Connection == connection && current.Generation == generation &&
           current.Status == Phase::Quiescing && current.Leases == 0;
}

bool PluginActionLifetime::Restore()
{
    {
        std::lock_guard<std::mutex> lock(Shared->Mutex);
        auto& current = Shared->Current;
        if (current.Status != Phase::Quiescing)
            return false;
        // Quiesce already revoked the previous generation. Old leases still protect
        // their mapping while a refused operation resumes fresh requests.
        current.Status = Phase::Serving;
    }
    Shared->Drained.notify_all();
    return true;
}

bool PluginActionLifetime::Retire()
{
    std::lock_guard<std::mutex> lock(Shared->Mutex);
    auto& current = Shared->Current;
    if (current.Leases || (current.Status != Phase::Quiescing && current.Status != Phase::Inactive && current.Status != Phase::Retired))
        return false;
    current.Status = Phase::Retired;
    return true;
}

void PluginActionLifetime::RetainUntilExit()
{
    {
        std::lock_guard<std::mutex> lock(Shared->Mutex);
        Shared->Current.Status = Phase::RetainedUntilExit;
    }
    Shared->Drained.notify_all();
}

bool PluginActionLifetime::CanUnmap() const
{
    const auto identity = Read();
    return !identity.Leases && (identity.Status == Phase::Inactive || identity.Status == Phase::Retired);
}
}
