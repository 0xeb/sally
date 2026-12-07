// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "PanelSynchronization.h"
#include "FolderTree.h"
#include <functional>
#include <limits>

namespace sally::tabs
{
// Transport identity is independent of link keys and endpoint demand generations.
// Prepare owns all bookkeeping before the caller admits work to the service.
class PanelReadCoordinator
{
public:
    struct Attempt
    {
        std::uint64_t Slot = 0, Dispatch = 0;
        SynchronizationRequest Token;
        tree::Request Work() const
        {
            return {Slot, Token.Receiver.Incarnation, Dispatch, 0, Token.Location.Primary, true, false, true};
        }
    };
    explicit PanelReadCoordinator(std::function<void()> preparation = {}) : Preparation(std::move(preparation)) {}
    std::optional<Attempt> Prepare(const SynchronizationRequest& token)
    {
        if (NextSlot == UINT64_MAX || NextDispatch == UINT64_MAX) return {};
        if (Preparation) Preparation();
        auto slot = Slots.find(token.Receiver);
        if (slot == Slots.end()) slot = Slots.emplace(token.Receiver, NextSlot++).first;
        Attempt value{slot->second, NextDispatch++, token};
        Pending.emplace(value.Dispatch, value);
        return value;
    }
    const Attempt* For(PanelEndpoint endpoint) const
    {
        for (const auto& job : Pending) if (job.second.Token.Receiver == endpoint) return &job.second;
        return nullptr;
    }
    static bool Matches(const Attempt& attempt, const tree::Listing& listing, const PanelSynchronization& sync)
    {
        return listing.Identity.Pair == attempt.Slot && listing.Identity.Generation == attempt.Dispatch &&
            listing.Identity.Lifetime == attempt.Token.Receiver.Incarnation && listing.Identity.Branch == 0 &&
            listing.Identity.Files && listing.Identity.Path == attempt.Token.Location.Primary && sync.Current(attempt.Token);
    }
    const Attempt* Match(const tree::Listing& listing, const PanelSynchronization& sync) const
    {
        const auto found = Pending.find(listing.Identity.Generation);
        return found != Pending.end() && Matches(found->second, listing, sync) ? &found->second : nullptr;
    }
    bool RejectMalformed(const tree::Listing& listing, PanelSynchronization& sync)
    {
        const auto found = Pending.find(listing.Identity.Generation);
        if (found == Pending.end()) return false;
        const auto& attempt = found->second;
        if (listing.Identity.Pair != attempt.Slot || listing.Identity.Lifetime != attempt.Token.Receiver.Incarnation ||
            !sync.Current(attempt.Token)) return false;
        if (Matches(attempt, listing, sync)) return false;
        sync.Fail(attempt.Token, SynchronizationFailure::Rejected);
        Pending.erase(found);
        return true;
    }
    void Retire(const Attempt& attempt) { Pending.erase(attempt.Dispatch); }
    template<class Cancel> void FailAll(PanelSynchronization& sync, Cancel cancel)
    {
        for (auto job = Pending.begin(); job != Pending.end();)
        {
            const auto& attempt = job->second;
            sync.Fail(attempt.Token, SynchronizationFailure::NoMemory);
            cancel(attempt);
            job = Pending.erase(job);
        }
    }
    const std::map<std::uint64_t, Attempt>& Jobs() const { return Pending; }
private:
    std::map<PanelEndpoint, std::uint64_t> Slots;
    std::map<std::uint64_t, Attempt> Pending;
    std::uint64_t NextSlot = 1, NextDispatch = 1;
    std::function<void()> Preparation;
};
}
