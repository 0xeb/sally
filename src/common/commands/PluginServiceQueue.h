// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandContext.h"
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>

namespace sally::commands
{
// SDK service posts are private callbacks, separate from bindable named actions.
// Only opaque, never-reused tickets cross the native message queue.
class PluginServiceQueue
{
public:
    struct Request
    {
        std::uint64_t Instance = 0;
        std::uint64_t Connection = 0;
        std::uint64_t Generation = 0;
        std::int32_t Command = 0;
        bool Immediate = false;
        std::shared_ptr<const Origin> MainOrigin;
    };
    struct Post
    {
        std::uintptr_t Destination = 0;
        std::uintptr_t Ticket = 0;
        bool Immediate = false;
        std::shared_ptr<const Origin> MainOrigin;
    };

    void Attach(std::uintptr_t destination);
    void Detach(std::uintptr_t destination);
    std::optional<Post> Prepare(const Request& request);
    std::optional<Request> Take(std::uintptr_t ticket, std::uintptr_t destination, bool immediate);
    void Cancel(std::uintptr_t ticket);
    void CancelOwner(std::uint64_t instance);
    void Clear();

private:
    std::mutex Mutex;
    std::uintptr_t Destination = 0;
    std::uintptr_t NextTicket = 1;
    std::map<std::uintptr_t, Request> Pending;
};
}
