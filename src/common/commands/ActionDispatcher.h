// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "KeyBindings.h"
#include <chrono>
#include <condition_variable>
#include <functional>
#include <set>

namespace sally::commands
{
struct Availability
{
    bool Enabled = false;
    bool Checked = false;
    std::wstring Reason;
};
enum class DispatchResult { Executed, Queued, Unavailable, StaleOrigin, MissingAction, WrongThread, Quiescing };

// Callbacks run only on OwnerThread and with no service lock held. Validate must
// compare live endpoint/panel/tab/state identities, not just IsWindow(HWND).
struct EndpointCallbacks
{
    std::uint32_t OwnerThread = 0;
    std::function<bool(const Origin&)> Validate;
    std::function<Availability(const Action&, const Origin&)> Query;
    std::function<bool(const Action&, const Origin&)> Execute;
};

struct ActionRequest
{
    std::wstring ActionId;
    Origin Source;
};

struct ActionGeneration
{
    std::shared_ptr<const CommandCatalog> Catalogue;
    std::shared_ptr<const BindingSnapshot> Bindings;
    std::uint64_t CatalogueGeneration = 0;
};

class ActionDispatcher
{
public:
    explicit ActionDispatcher(std::shared_ptr<const CommandCatalog> catalog);
    // One immutable pair is admitted atomically with dispatch generation checks.
    // Prepare/validate before taking the lock; no callback runs under that lock.
    bool Publish(std::shared_ptr<const CommandCatalog> catalog, const BindingMap& preset,
        const BindingSettings& settings, const BindingMap& additionalRetired = {});
    // Binding-only save transaction. All allocations/validation precede writer;
    // readers and endpoint callbacks remain usable while persistence runs.
    // Competing publications are rejected until the prepared pair is installed.
    bool PublishWithWriter(std::shared_ptr<const CommandCatalog> catalog, const BindingMap& preset,
        const BindingSettings& settings, const BindingMap& additionalRetired,
        const std::function<bool()>& writer);
    std::shared_ptr<const ActionGeneration> Read() const;
    // Metadata is copied into host-owned immutable catalogues. A rebuild advances
    // the generation even when an action name is reused. Existing callback leases
    // pin the old snapshot; old queued/captured requests cannot execute new metadata.
    // Metadata-only service: invalidates binding lookup until a paired Publish.
    // Native input hosts use Publish, never separate metadata/binding updates.
    bool ReplaceCatalog(std::shared_ptr<const CommandCatalog> catalog);
    std::uint64_t CatalogueGeneration() const;
    // Returns an opaque monotonic identity. Partial registrations can be retired
    // without exposing callbacks to another endpoint or reusing the identity.
    Origin Register(EndpointCallbacks callbacks, const std::wstring& context);
    Origin CaptureEndpoint(std::uint64_t endpoint, std::uint32_t thread) const;
    Origin SetContext(std::uint64_t endpoint, std::uint32_t thread, const std::wstring& context);
    // Thread-safe semantic-state notification: revoke captured/queued origins
    // without callbacks or reopening an endpoint that is quiescing/retired.
    bool Invalidate(std::uint64_t endpoint);
    Availability Query(const ActionRequest& request, std::uint32_t thread);
    DispatchResult Submit(const ActionRequest& request, std::uint32_t thread);
    DispatchResult Queue(const ActionRequest& request, std::uint64_t* requestToken = nullptr);
    bool CancelQueued(std::uint64_t endpoint, std::uint64_t requestToken);
    // Owner-thread adapters may perform lazy host preparation after dequeueing,
    // then submit through the normal availability/origin policy. Never use this
    // to call a plugin from the posting thread.
    std::vector<ActionRequest> TakeQueued(std::uint64_t endpoint, std::uint32_t thread);
    std::vector<DispatchResult> Deliver(std::uint64_t endpoint, std::uint32_t thread);
    // First rejects new work and cancels queued requests, then drains active
    // callback leases. A timeout means the caller MUST retain the DLL mapping.
    bool Quiesce(std::uint64_t endpoint, std::chrono::milliseconds timeout);
    // A refused unload revokes old origins. The owner uses the returned identity
    // when capturing fresh requests, retaining its live panel/tab/state fields.
    // Older callback leases may drain while the fresh generation is serving.
    Origin Restore(std::uint64_t endpoint);
    bool Retire(std::uint64_t endpoint);

private:
    struct Endpoint
    {
        EndpointCallbacks Callbacks;
        std::wstring Context;
        std::uint64_t Generation = 1;
        bool Accepting = true;
        std::size_t Leases = 0;
        std::vector<std::pair<std::uint64_t, ActionRequest>> Queue;
    };
    struct Lease
    {
        ActionDispatcher* Owner = nullptr;
        std::shared_ptr<Endpoint> Target;
        std::shared_ptr<const CommandCatalog> Catalog;
        std::uint64_t CatalogueGeneration = 0;
        std::uint64_t BindingGeneration = 0;
        std::shared_ptr<const ActionGeneration> Published;
        ~Lease();
    };
    DispatchResult Acquire(const Origin& origin, std::uint32_t thread, Lease& lease);
    std::shared_ptr<const CommandCatalog> Catalog;
    std::shared_ptr<const ActionGeneration> Published;
    mutable std::mutex Mutex;
    std::condition_variable Drained;
    std::map<std::uint64_t, std::shared_ptr<Endpoint>> Endpoints;
    std::set<std::uint64_t> Retiring;
    std::uint64_t NextEndpoint = 1;
    std::uint64_t NextRequest = 1;
    std::uint64_t CatalogVersion = 1;
    std::uint64_t BindingVersion = 0;
    bool SavingBindings = false;
    Origin Identity(std::uint64_t id, const Endpoint& endpoint) const;
};
}
