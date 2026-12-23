// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PanelSynchronization.h"
#include <algorithm>
#include <new>
#include <tuple>

namespace sally::tabs
{
bool CoherentRestoredDemand(const PanelLocation& accepted, const PanelLocation& desired,
    const PanelLocation& peerAccepted, const std::optional<PanelLocation>& peerDesired)
{
    if (!peerDesired) return SameNavigationLocation(desired, peerAccepted);
    return SameNavigationLocation(desired, *peerDesired) &&
        (SameNavigationLocation(desired, accepted) || SameNavigationLocation(desired, peerAccepted));
}

bool PanelEndpoint::operator<(const PanelEndpoint& other) const
{
    return std::tie(Container, Tab, Incarnation) < std::tie(other.Container, other.Tab, other.Incarnation);
}

bool SameNavigationLocation(const PanelLocation& first, const PanelLocation& second)
{
    return first.Kind == second.Kind && first.Primary == second.Primary && first.Secondary == second.Secondary;
}

PanelSynchronization::Result PanelSynchronization::Register(PanelEndpoint identity,
    PanelPresentation presentation, PanelLocation accepted)
try
{
    if (!identity || accepted.Primary.empty()) return Result::Invalid;
    auto found = Endpoints.find(identity);
    if (found != Endpoints.end())
    {
        found->second.Presentation = presentation;
        if (!found->second.Link) found->second.Accepted = std::move(accepted);
        return Result::Ok;
    }
    SynchronizationEndpoint value;
    value.Identity = identity; value.Presentation = presentation; value.Accepted = std::move(accepted);
    Endpoints.emplace(identity, std::move(value));
    return Result::Ok;
}
catch (const std::bad_alloc&) { return Result::NoMemory; }

const SynchronizationEndpoint* PanelSynchronization::Find(PanelEndpoint endpoint) const
{
    const auto found = Endpoints.find(endpoint);
    return found == Endpoints.end() ? nullptr : &found->second;
}

const SynchronizationLink* PanelSynchronization::LinkFor(PanelEndpoint endpoint) const
{
    const auto* value = Find(endpoint);
    if (!value) return nullptr;
    const auto found = Relationships.find(value->Link);
    return found == Relationships.end() ? nullptr : &found->second;
}

std::optional<PanelEndpoint> PanelSynchronization::Partner(PanelEndpoint endpoint) const
{
    const auto* link = LinkFor(endpoint);
    if (!link) return {};
    return link->First == endpoint ? link->Second : link->First;
}

unsigned PanelSynchronization::AvailableMarker(unsigned preferred) const
{
    const auto used = [&](unsigned marker) {
        return std::any_of(Relationships.begin(), Relationships.end(), [&](const auto& link) { return link.second.Marker == marker; });
    };
    if (preferred >= 1 && preferred <= 32 && !used(preferred)) return preferred;
    for (unsigned marker = 1; marker <= 32; ++marker) if (!used(marker)) return marker;
    return 0;
}

SynchronizationState PanelSynchronization::RelationshipState(PanelEndpoint id) const
{
    const auto* endpoint = Find(id);
    if (!endpoint) return SynchronizationState::Unlinked;
    const auto other = Partner(id);
    const auto* peer = other ? Find(*other) : nullptr;
    const auto rank = [](SynchronizationState state) {
        return state == SynchronizationState::Unavailable ? 4 : state == SynchronizationState::Paused ? 3 :
               state == SynchronizationState::Following ? 2 : state == SynchronizationState::Ready ? 1 : 0;
    };
    return peer && rank(peer->State) > rank(endpoint->State) ? peer->State : endpoint->State;
}

void PanelSynchronization::DropLink(std::uint64_t key)
{
    const auto found = Relationships.find(key);
    if (found == Relationships.end()) return;
    for (const auto id : {found->second.First, found->second.Second})
        if (auto endpoint = Endpoints.find(id); endpoint != Endpoints.end())
        {
            endpoint->second.Link = 0; endpoint->second.Desired.reset();
            endpoint->second.State = SynchronizationState::Unlinked;
            endpoint->second.Failure = SynchronizationFailure::None;
            endpoint->second.FailedRead = false; endpoint->second.ReadError = 0;
        }
    Relationships.erase(found);
}

PanelSynchronization::Result PanelSynchronization::Connect(PanelEndpoint initiating, PanelEndpoint chosen,
    std::uint64_t now, unsigned marker, std::uint64_t restoredKey, bool align)
try
{
    const auto* a = Find(initiating); const auto* b = Find(chosen);
    if (!a || !b) return Result::NotFound;
    if (initiating.Container == chosen.Container ||
        (a->Presentation == PanelPresentation::Tree && b->Presentation == PanelPresentation::Tree)) return Result::Invalid;
    if (Partner(initiating) == std::optional<PanelEndpoint>(chosen)) return Result::Ok;
    if (NextKey == UINT64_MAX || NextLifetime == UINT64_MAX || restoredKey == UINT64_MAX) return Result::Exhausted;
    auto staged = *this;
    staged.Disconnect(initiating); staged.Disconnect(chosen);
    const auto glyph = staged.AvailableMarker(marker);
    if (!glyph) return Result::Exhausted;
    const auto key = restoredKey ? restoredKey : staged.NextKey++;
    if (staged.Relationships.count(key)) return Result::Invalid;
    staged.NextKey = (std::max)(staged.NextKey, key + 1);
    staged.Relationships.emplace(key, SynchronizationLink{key, staged.NextLifetime++, 0, initiating, chosen, glyph});
    auto& first = staged.Endpoints.at(initiating); auto& second = staged.Endpoints.at(chosen);
    first.Link = second.Link = key;
    first.State = second.State = SynchronizationState::Ready;
    if (!SameNavigationLocation(first.Accepted, second.Accepted))
    {
        first.State = SynchronizationState::Following;
        if (align)
        {
            if (first.Generation == UINT64_MAX) return Result::Exhausted;
            first.Desired = second.Accepted; ++first.Generation; first.Deadline = now;
        }
        else first.State = SynchronizationState::Paused;
    }
    *this = std::move(staged);
    return Result::Ok;
}
catch (const std::bad_alloc&) { return Result::NoMemory; }

void PanelSynchronization::Disconnect(PanelEndpoint endpoint)
{
    if (const auto* value = Find(endpoint)) DropLink(value->Link);
}

void PanelSynchronization::Remove(PanelEndpoint endpoint) { Disconnect(endpoint); Endpoints.erase(endpoint); }
void PanelSynchronization::SetVisible(PanelEndpoint endpoint, bool visible) { if (auto at = Endpoints.find(endpoint); at != Endpoints.end()) at->second.Visible = visible; }
void PanelSynchronization::SetUserNavigating(PanelEndpoint endpoint, bool navigating) { if (auto at = Endpoints.find(endpoint); at != Endpoints.end()) at->second.UserNavigating = navigating; }

std::optional<std::uint64_t> PanelSynchronization::ReserveSequence()
{
    if (NextSequence == UINT64_MAX) return {};
    return NextSequence++;
}

bool PanelSynchronization::Committed(PanelEndpoint source, PanelLocation location, std::uint64_t now,
    bool compatible, bool immediate, std::uint64_t sequence)
{
    const auto at = Endpoints.find(source);
    if (at == Endpoints.end()) return false;
    auto* link = const_cast<SynchronizationLink*>(LinkFor(source));
    if (!sequence) { const auto next = ReserveSequence(); if (!next) return false; sequence = *next; }
    if (sequence < at->second.CommittedSequence || (link && sequence < link->Sequence)) return false;
    const auto partner = Partner(source);
    if (partner && Endpoints.at(*partner).Generation == UINT64_MAX) return false;
    auto accepted = location;
    at->second.Accepted = std::move(accepted); at->second.CommittedSequence = sequence; at->second.Desired.reset();
    at->second.Failure = SynchronizationFailure::None;
    at->second.FailedRead = false; at->second.ReadError = 0;
    at->second.State = link ? SynchronizationState::Ready : SynchronizationState::Unlinked;
    if (!link || !partner) return true;
    link->Sequence = sequence;
    auto& receiver = Endpoints.at(*partner);
    receiver.Desired = std::move(location); ++receiver.Generation;
    receiver.Deadline = !immediate && now > UINT64_MAX - 150 ? UINT64_MAX : now + (immediate ? 0 : 150);
    receiver.Failure = compatible ? SynchronizationFailure::None : SynchronizationFailure::Incompatible;
    receiver.FailedRead = false; receiver.ReadError = 0;
    receiver.State = compatible ? SynchronizationState::Following : SynchronizationState::Paused;
    if (compatible && SameNavigationLocation(receiver.Accepted, *receiver.Desired))
    { receiver.Desired.reset(); receiver.State = SynchronizationState::Ready; }
    return true;
}

bool PanelSynchronization::RebaseAccepted(PanelEndpoint endpoint, const PanelLocation& previous, PanelLocation relocated)
{
    const auto at = Endpoints.find(endpoint);
    if (at == Endpoints.end() || !SameNavigationLocation(at->second.Accepted, previous) ||
        previous.Kind != LocationKind::Disk || relocated.Kind != LocationKind::Disk || relocated.Primary.empty()) return false;
    at->second.Accepted = std::move(relocated);
    return true;
}

std::optional<SynchronizationRequest> PanelSynchronization::Due(PanelEndpoint receiver, std::uint64_t now) const
{
    const auto* endpoint = Find(receiver); const auto* link = LinkFor(receiver);
    if (!endpoint || !link || !endpoint->Visible || endpoint->UserNavigating || !endpoint->Desired ||
        endpoint->State != SynchronizationState::Following || now < endpoint->Deadline) return {};
    return SynchronizationRequest{receiver, link->Key, link->Lifetime, link->Sequence, endpoint->Generation, *endpoint->Desired};
}

bool PanelSynchronization::Current(const SynchronizationRequest& request) const
{
    const auto* endpoint = Find(request.Receiver); const auto* link = LinkFor(request.Receiver);
    return endpoint && link && link->Key == request.Key && link->Lifetime == request.Lifetime &&
        link->Sequence == request.Sequence && endpoint->Generation == request.Generation &&
        endpoint->Desired && SameNavigationLocation(*endpoint->Desired, request.Location);
}

bool PanelSynchronization::Acknowledge(const SynchronizationRequest& request) noexcept
{
    if (!Current(request)) return false;
    auto& endpoint = Endpoints.at(request.Receiver);
    endpoint.Accepted = std::move(*endpoint.Desired); endpoint.Desired.reset();
    endpoint.State = SynchronizationState::Ready; endpoint.Failure = SynchronizationFailure::None;
    endpoint.FailedRead = false; endpoint.ReadError = 0;
    return true;
}

bool PanelSynchronization::Acknowledge(const SynchronizationRequest& request, PanelLocation accepted, bool verifiedEquivalent)
{
    if (!Current(request) || (!SameNavigationLocation(request.Location, accepted) &&
        !(verifiedEquivalent && request.Location.Kind == accepted.Kind))) return false;
    auto& endpoint = Endpoints.at(request.Receiver);
    endpoint.Accepted = std::move(accepted); endpoint.Desired.reset();
    endpoint.State = SynchronizationState::Ready; endpoint.Failure = SynchronizationFailure::None;
    endpoint.FailedRead = false; endpoint.ReadError = 0;
    return true;
}

bool PanelSynchronization::Fail(const SynchronizationRequest& request, SynchronizationFailure reason, std::uint32_t error)
{
    if (!Current(request)) return false;
    auto& endpoint = Endpoints.at(request.Receiver);
    endpoint.State = reason == SynchronizationFailure::Unavailable ? SynchronizationState::Unavailable : SynchronizationState::Paused;
    endpoint.Failure = reason;
    endpoint.FailedRead = endpoint.FailedRead || reason == SynchronizationFailure::Unavailable ||
        reason == SynchronizationFailure::NoMemory || reason == SynchronizationFailure::Rejected;
    endpoint.ReadError = error;
    if (endpoint.Generation != UINT64_MAX) ++endpoint.Generation;
    return true;
}

bool PanelSynchronization::Retry(PanelEndpoint endpoint, std::uint64_t now)
{
    auto at = Endpoints.find(endpoint);
    if (at == Endpoints.end() || !at->second.Desired || at->second.Failure == SynchronizationFailure::Incompatible || at->second.Failure == SynchronizationFailure::ConflictingRestore ||
        at->second.Generation == UINT64_MAX || (at->second.State != SynchronizationState::Paused && at->second.State != SynchronizationState::Unavailable)) return false;
    at->second.Failure = SynchronizationFailure::None;
    at->second.State = SynchronizationState::Following; at->second.Deadline = now;
    return true;
}

bool PanelSynchronization::RestoreDesired(PanelEndpoint endpoint, PanelLocation location, std::uint64_t now, bool compatible)
{
    auto at = Endpoints.find(endpoint);
    if (at == Endpoints.end() || !LinkFor(endpoint) || at->second.Generation == UINT64_MAX) return false;
    at->second.Desired = std::move(location); ++at->second.Generation; at->second.Deadline = now;
    at->second.State = compatible ? SynchronizationState::Following : SynchronizationState::Paused;
    at->second.Failure = compatible ? SynchronizationFailure::None : SynchronizationFailure::Incompatible;
    at->second.FailedRead = false; at->second.ReadError = 0;
    return true;
}

bool PanelSynchronization::ReturnToAccepted(PanelEndpoint endpoint, std::uint64_t now, bool receiverCompatible)
{
    const auto* value = Find(endpoint);
    if (!value || !value->HasFailedListing()) return false;
    return Committed(endpoint, value->Accepted, now, receiverCompatible);
}

bool PanelSynchronization::SetMarker(PanelEndpoint endpoint, unsigned marker)
{
    auto* link = const_cast<SynchronizationLink*>(LinkFor(endpoint));
    if (!link || marker > 32) return false;
    if (!marker)
    {
        for (marker = 1; marker <= 32; ++marker)
        {
            bool occupied = false;
            for (const auto& item : Relationships) occupied = occupied || (item.first != link->Key && item.second.Marker == marker);
            if (!occupied) break;
        }
        if (marker > 32) return false;
    }
    for (const auto& item : Relationships) if (item.first != link->Key && item.second.Marker == marker) return false;
    link->Marker = marker; return true;
}
}
