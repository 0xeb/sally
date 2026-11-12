// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PluginServiceQueue.h"
#include <limits>

namespace sally::commands
{
void PluginServiceQueue::Attach(std::uintptr_t destination)
{
    std::lock_guard<std::mutex> lock(Mutex);
    Pending.clear();
    Destination = destination;
}

void PluginServiceQueue::Detach(std::uintptr_t destination)
{
    std::lock_guard<std::mutex> lock(Mutex);
    if (Destination == destination)
    {
        Destination = 0;
        Pending.clear();
    }
}

std::optional<PluginServiceQueue::Post> PluginServiceQueue::Prepare(const Request& request)
{
    if (!request.Instance || !request.Connection || !request.Generation ||
        (!request.Immediate && (request.Command < 0 || request.Command > 1000501)))
        return {};
    std::lock_guard<std::mutex> lock(Mutex);
    if (!Destination || NextTicket == (std::numeric_limits<std::uintptr_t>::max)())
        return {}; // Exhaustion cannot revive an old message, including on x86.
    const auto ticket = NextTicket++;
    Pending.emplace(ticket, request);
    return Post{Destination, ticket, request.Immediate};
}

std::optional<PluginServiceQueue::Request> PluginServiceQueue::Take(
    std::uintptr_t ticket, std::uintptr_t destination, bool immediate)
{
    std::lock_guard<std::mutex> lock(Mutex);
    const auto found = Pending.find(ticket);
    if (destination != Destination || found == Pending.end() || found->second.Immediate != immediate)
        return {};
    const auto request = found->second;
    Pending.erase(found);
    return request;
}

void PluginServiceQueue::Cancel(std::uintptr_t ticket)
{
    std::lock_guard<std::mutex> lock(Mutex);
    Pending.erase(ticket);
}

void PluginServiceQueue::CancelOwner(std::uint64_t instance)
{
    std::lock_guard<std::mutex> lock(Mutex);
    for (auto it = Pending.begin(); it != Pending.end();)
        if (it->second.Instance == instance) it = Pending.erase(it);
        else ++it;
}

void PluginServiceQueue::Clear()
{
    std::lock_guard<std::mutex> lock(Mutex);
    Pending.clear();
}
}
