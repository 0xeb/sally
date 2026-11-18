// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "PanelTabs.h"
#include <map>
#include <optional>

namespace sally::tabs
{
enum class PanelPresentation : std::uint32_t { Files, Tree };
enum class SynchronizationState { Unlinked, Following, Ready, Paused, Unavailable };
enum class SynchronizationFailure { None, Incompatible, InteractionRequired, Unavailable, Rejected, ConflictingRestore, NoMemory };

struct PanelEndpoint
{
    int Container = -1;
    std::uint32_t Tab = 0;
    std::uint64_t Incarnation = 0;
    bool operator==(const PanelEndpoint& other) const { return Container == other.Container && Tab == other.Tab && Incarnation == other.Incarnation; }
    bool operator!=(const PanelEndpoint& other) const { return !(*this == other); }
    bool operator<(const PanelEndpoint& other) const;
    explicit operator bool() const { return Container >= 0 && Container < 2 && Tab && Incarnation; }
};

bool SameNavigationLocation(const PanelLocation& first, const PanelLocation& second);

bool CoherentRestoredDemand(const PanelLocation& accepted, const PanelLocation& desired,
    const PanelLocation& peerAccepted, const std::optional<PanelLocation>& peerDesired);

struct SynchronizationEndpoint
{
    PanelEndpoint Identity;
    PanelPresentation Presentation = PanelPresentation::Files;
    PanelLocation Accepted;
    std::optional<PanelLocation> Desired;
    std::uint64_t Generation = 0;
    std::uint64_t CommittedSequence = 0;
    std::uint64_t Deadline = 0;
    std::uint64_t Link = 0;
    bool Visible = false;
    bool UserNavigating = false;
    SynchronizationState State = SynchronizationState::Unlinked;
    SynchronizationFailure Failure = SynchronizationFailure::None;
    // A failed disk read remains a presentation failure while Retry is in flight.
    // Accepted data stays owned until success or an explicit return/navigation.
    bool FailedRead = false;
    std::uint32_t ReadError = 0;
    bool HasFailedListing() const noexcept
    {
        return Presentation == PanelPresentation::Files && Desired &&
            Desired->Kind == LocationKind::Disk && FailedRead;
    }
    // Passive refresh must not read/recover the previous accepted folder while
    // a newer location owns the next read. Files with a failed listing also
    // suppress passive refresh until explicit recovery (HasFailedListing).
    bool HasActiveReadDemand() const noexcept { return Desired.has_value() && State == SynchronizationState::Following; }
};

struct SynchronizationLink
{
    std::uint64_t Key = 0, Lifetime = 0, Sequence = 0;
    PanelEndpoint First, Second;
    unsigned Marker = 0; // 1..32; independent of tab colors
};

struct SynchronizationRequest
{
    PanelEndpoint Receiver;
    std::uint64_t Key = 0, Lifetime = 0, Sequence = 0, Generation = 0;
    PanelLocation Location;
};

// Value-only navigation relationships. Acknowledging a receiver never emits a
// second navigation. Host adapters own provider work, prompts and publication.
class PanelSynchronization
{
public:
    enum class Result { Ok, NotFound, Invalid, Exhausted, NoMemory };
    Result Register(PanelEndpoint endpoint, PanelPresentation presentation, PanelLocation accepted);
    const SynchronizationEndpoint* Find(PanelEndpoint endpoint) const;
    const SynchronizationLink* LinkFor(PanelEndpoint endpoint) const;
    std::optional<PanelEndpoint> Partner(PanelEndpoint endpoint) const;
    Result Connect(PanelEndpoint initiating, PanelEndpoint chosen, std::uint64_t now,
        unsigned marker = 0, std::uint64_t restoredKey = 0, bool align = true);
    void Disconnect(PanelEndpoint endpoint);
    void Remove(PanelEndpoint endpoint);
    void SetVisible(PanelEndpoint endpoint, bool visible);
    void SetUserNavigating(PanelEndpoint endpoint, bool navigating);
    std::optional<std::uint64_t> ReserveSequence();
    bool Committed(PanelEndpoint source, PanelLocation location, std::uint64_t now,
        bool receiverCompatible = true, bool immediate = true, std::uint64_t sequence = 0);
    // A filesystem rename may relocate accepted data without issuing a new
    // navigation. Preserve desired ownership and any read of that destination.
    bool RebaseAccepted(PanelEndpoint endpoint, const PanelLocation& previous, PanelLocation relocated);
    std::optional<SynchronizationRequest> Due(PanelEndpoint receiver, std::uint64_t now) const;
    bool Current(const SynchronizationRequest& request) const;
    // verifiedEquivalent is supplied only by an adapter with provider-confirmed
    // identity/case policy. The default preserves exact, case-sensitive matching.
    bool Acknowledge(const SynchronizationRequest& request, PanelLocation accepted, bool verifiedEquivalent = false);
    bool Acknowledge(const SynchronizationRequest& request) noexcept;
    bool Fail(const SynchronizationRequest& request, SynchronizationFailure reason, std::uint32_t error = 0);
    bool Retry(PanelEndpoint endpoint, std::uint64_t now);
    bool ReturnToAccepted(PanelEndpoint endpoint, std::uint64_t now, bool receiverCompatible = true);
    bool RestoreDesired(PanelEndpoint endpoint, PanelLocation location, std::uint64_t now, bool compatible);
    bool SetMarker(PanelEndpoint endpoint, unsigned marker);
    const std::map<std::uint64_t, SynchronizationLink>& Links() const { return Relationships; }

private:
    std::map<PanelEndpoint, SynchronizationEndpoint> Endpoints;
    std::map<std::uint64_t, SynchronizationLink> Relationships;
    std::uint64_t NextKey = 1, NextLifetime = 1, NextSequence = 1;
    unsigned AvailableMarker(unsigned preferred = 0) const;
    void DropLink(std::uint64_t key);
};
}
