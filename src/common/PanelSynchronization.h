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
    bool FailedRead = false;
    std::uint32_t ReadError = 0;
    bool HasFailedListing() const noexcept
    {
        return Presentation == PanelPresentation::Files && Desired &&
            Desired->Kind == LocationKind::Disk && FailedRead;
    }
    bool HasActiveReadDemand() const noexcept { return Desired.has_value() && State == SynchronizationState::Following; }
};

struct SynchronizationLink
{
    std::uint64_t Key = 0, Lifetime = 0, Sequence = 0;
    PanelEndpoint First, Second;
    unsigned Marker = 0;
};

struct SynchronizationRequest
{
    PanelEndpoint Receiver;
    std::uint64_t Key = 0, Lifetime = 0, Sequence = 0, Generation = 0;
    PanelLocation Location;
};

class PanelSynchronization
{
public:
    enum class Result { Ok, NotFound, Invalid, Exhausted, NoMemory };
    Result Register(PanelEndpoint endpoint, PanelPresentation presentation, PanelLocation accepted);
    const SynchronizationEndpoint* Find(PanelEndpoint endpoint) const;
    const SynchronizationLink* LinkFor(PanelEndpoint endpoint) const;
    std::optional<PanelEndpoint> Partner(PanelEndpoint endpoint) const;
    SynchronizationState RelationshipState(PanelEndpoint endpoint) const;
    Result Connect(PanelEndpoint initiating, PanelEndpoint chosen, std::uint64_t now,
        unsigned marker = 0, std::uint64_t restoredKey = 0, bool align = true);
    void Disconnect(PanelEndpoint endpoint);
    void Remove(PanelEndpoint endpoint);
    void SetVisible(PanelEndpoint endpoint, bool visible);
    void SetUserNavigating(PanelEndpoint endpoint, bool navigating);
    std::optional<std::uint64_t> ReserveSequence();
    bool Committed(PanelEndpoint source, PanelLocation location, std::uint64_t now,
        bool receiverCompatible = true, bool immediate = true, std::uint64_t sequence = 0);
    bool RebaseAccepted(PanelEndpoint endpoint, const PanelLocation& previous, PanelLocation relocated);
    std::optional<SynchronizationRequest> Due(PanelEndpoint receiver, std::uint64_t now) const;
    bool Current(const SynchronizationRequest& request) const;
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
