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
    std::wstring ShortcutText(const std::wstring& id, const std::wstring& context, std::wstring (*format)(Chord)) const;
};

class ActionDispatcher
{
public:
    explicit ActionDispatcher(std::shared_ptr<const CommandCatalog> catalog);
    bool Publish(std::shared_ptr<const CommandCatalog> catalog, const BindingMap& preset,
        const BindingSettings& settings, const BindingMap& additionalRetired = {});
    bool PublishWithWriter(std::shared_ptr<const CommandCatalog> catalog, const BindingMap& preset,
        const BindingSettings& settings, const BindingMap& additionalRetired,
        const std::function<bool()>& writer);
    std::shared_ptr<const ActionGeneration> Read() const;
    bool ReplaceCatalog(std::shared_ptr<const CommandCatalog> catalog);
    std::uint64_t CatalogueGeneration() const;
    Origin Register(EndpointCallbacks callbacks, const std::wstring& context);
    Origin CaptureEndpoint(std::uint64_t endpoint, std::uint32_t thread) const;
    Origin SetContext(std::uint64_t endpoint, std::uint32_t thread, const std::wstring& context);
    bool Invalidate(std::uint64_t endpoint);
    Availability Query(const ActionRequest& request, std::uint32_t thread);
    DispatchResult Submit(const ActionRequest& request, std::uint32_t thread);
    DispatchResult Queue(const ActionRequest& request, std::uint64_t* requestToken = nullptr);
    bool CancelQueued(std::uint64_t endpoint, std::uint64_t requestToken);
    std::vector<ActionRequest> TakeQueued(std::uint64_t endpoint, std::uint32_t thread);
    std::vector<DispatchResult> Deliver(std::uint64_t endpoint, std::uint32_t thread);
    bool Quiesce(std::uint64_t endpoint, std::chrono::milliseconds timeout);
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
