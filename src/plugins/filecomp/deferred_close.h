// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/spl_actions.h"
#include <atomic>
#include <cstring>
#include <limits>
#include <optional>

namespace sally::filecomp
{
class CloseTicketSource
{
public:
    explicit CloseTicketSource(std::uintptr_t value = 0) : Last(value) {}
    std::uintptr_t Next() noexcept
    {
        auto value = Last.load();
        while (value != (std::numeric_limits<std::uintptr_t>::max)())
            if (Last.compare_exchange_weak(value, value + 1)) return value + 1;
        return 0;
    }
private:
    std::atomic<std::uintptr_t> Last;
};

// An opaque message ticket never carries a borrowed pointer. Replacing a close
// request retires the prior message; reconstructing the window starts empty.
class DeferredCloseRequest
{
public:
    bool Offer(std::uintptr_t ticket, const SallyActionOriginV1& origin) noexcept
    {
        if (!ticket || origin.Version != SALLY_ACTIONS_ABI_V1 || origin.Size < SALLY_ACTION_ORIGIN_V1_PREFIX_SIZE) return false;
        SallyActionOriginV1 copy{};
        std::memcpy(&copy, &origin, origin.Size < sizeof(copy) ? origin.Size : sizeof(copy));
        Origin = copy; Ticket = ticket;
        return true;
    }
    std::optional<SallyActionOriginV1> Take(std::uintptr_t ticket) noexcept
    {
        if (!ticket || ticket != Ticket) return {};
        Ticket = 0;
        return Origin;
    }
    void Cancel(std::uintptr_t ticket) noexcept { if (Ticket == ticket) Ticket = 0; }
private:
    std::uintptr_t Ticket = 0;
    SallyActionOriginV1 Origin{};
};
}
