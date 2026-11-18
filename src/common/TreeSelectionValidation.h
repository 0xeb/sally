// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "FolderTree.h"

namespace sally::tree
{
// Selected-folder liveness is independent of expanded branches and linked Files.
// Parent probes never change the accepted selection until a readable parent wins.
class TreeSelectionValidation
{
public:
    enum class Outcome { Stale, Healthy, ProbeParent, Recovered, Failed };
    TreeSelectionValidation(std::uint64_t session, std::uint64_t lifetime) : Session(session), Lifetime(lifetime) {}
    // Host context is updated on activation and synchronization changes as well
    // as immediately before admission/completion. Its epoch invalidates even a
    // hide/show or unlink/relink cycle whose final path happens to be unchanged.
    struct Context
    {
        bool Visible = true, NewerDemand = false;
        std::uint64_t Generation = 0, Link = 0, Lifetime = 0, Sequence = 0;
        bool operator==(const Context& other) const
        {
            return Visible == other.Visible && NewerDemand == other.NewerDemand &&
                Generation == other.Generation && Link == other.Link &&
                Lifetime == other.Lifetime && Sequence == other.Sequence;
        }
    };
    bool SetContext(Context context, std::uint64_t now)
    {
        if (HostContext == context) return false;
        HostContext = context;
        ++Generation; Pending = false; Recovering = false; Candidate = Selected;
        Enabled = context.Visible && !context.NewerDemand;
        Deadline = now;
        return true;
    }
    void Select(std::wstring path, std::uint64_t now)
    {
        Selected = std::move(path); Candidate = Selected;
        ++Epoch; ++Generation; Pending = false; Recovering = false; Enabled = HostContext.Visible && !HostContext.NewerDemand; Deadline = now;
    }
    std::optional<Request> Due(std::uint64_t now) const
    {
        if (!Enabled || Pending || now < Deadline || Selected.empty()) return {};
        return Request{Session, Lifetime, Generation, Epoch, Candidate, true, Recovering, false, true};
    }
    bool Current(const Request& request) const
    {
        return request.Pair == Session && request.Lifetime == Lifetime && request.Generation == Generation &&
            request.Branch == Epoch && request.Path == Candidate && request.Files && request.Recovery == Recovering;
    }
    bool Started(const Request& request) { if (!Current(request)) return false; Pending = true; return true; }
    Outcome Complete(const Listing& result, std::uint64_t now)
    {
        if (!Pending || !Current(result.Identity) || result.Cancelled) return Outcome::Stale;
        Pending = false;
        if (result.Error == ERROR_SUCCESS)
        {
            if (Recovering) { Enabled = false; return Outcome::Recovered; }
            ++Generation; Deadline = now + 1000; return Outcome::Healthy;
        }
        const bool missing = result.Error == ERROR_FILE_NOT_FOUND || result.Error == ERROR_PATH_NOT_FOUND;
        if (!result.BackingUnavailable && (missing || (Recovering && result.Error == ERROR_ACCESS_DENIED)))
        {
            auto parent = Parent(Candidate);
            if (!parent.empty() && parent != Candidate)
            {
                Candidate = std::move(parent); Recovering = true; ++Generation; Deadline = now;
                return Outcome::ProbeParent;
            }
        }
        Enabled = false; return Outcome::Failed;
    }
    void Stop() { ++Generation; Pending = false; Enabled = false; }
private:
    Context HostContext;
    std::uint64_t Session, Lifetime, Epoch = 0, Generation = 0, Deadline = 0;
    std::wstring Selected, Candidate;
    bool Pending = false, Enabled = false, Recovering = false;
};
}
