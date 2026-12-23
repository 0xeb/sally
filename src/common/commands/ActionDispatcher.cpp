// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ActionDispatcher.h"
#include <algorithm>
#include <limits>

namespace sally::commands
{
    std::wstring ActionGeneration::ShortcutText(const std::wstring& id, const std::wstring& context, std::wstring (*format)(Chord)) const
    {
        if (!Bindings)
            return {};
        const auto it = Bindings->Effective.find(id);
        if (it == Bindings->Effective.end())
            return {};
        std::wstring text;
        std::vector<std::wstring> labels;
        for (const auto& binding : it->second)
        {
            if (!Catalogue->Graph().IsWithin(context, binding.Context))
                continue;
            auto label = format(binding.Key);
            if (label.empty() || std::find(labels.begin(), labels.end(), label) != labels.end())
                continue;
            if (!text.empty())
                text += L", ";
            text += label;
            labels.push_back(std::move(label));
        }
        return text;
    }

ActionDispatcher::ActionDispatcher(std::shared_ptr<const CommandCatalog> catalog) : Catalog(std::move(catalog))
{
    Published = std::make_shared<ActionGeneration>(ActionGeneration{Catalog, {}, CatalogVersion});
}

std::shared_ptr<const ActionGeneration> ActionDispatcher::Read() const
{
    std::lock_guard<std::mutex> lock(Mutex);
    return Published;
}

bool ActionDispatcher::Publish(std::shared_ptr<const CommandCatalog> catalog, const BindingMap& preset,
    const BindingSettings& settings, const BindingMap& additionalRetired)
{
    if (!catalog)
        return false;
    auto bindings = BindingService::Prepare(*catalog, preset, settings, additionalRetired);
    if (!bindings)
        return false;
    auto candidate = std::make_shared<ActionGeneration>(ActionGeneration{catalog, bindings, 0});
    std::shared_ptr<const ActionGeneration> retired;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (SavingBindings) return false;
        const bool changed = Catalog != catalog;
        if (BindingVersion == (std::numeric_limits<std::uint64_t>::max)() ||
            (changed && CatalogVersion == (std::numeric_limits<std::uint64_t>::max)()))
            return false;
        for (const auto& pair : Endpoints)
            if (!catalog->Graph().Contains(pair.second->Context))
                return false;
        candidate->CatalogueGeneration = CatalogVersion + (changed ? 1 : 0);
        bindings->Generation = BindingVersion + 1;
        retired = std::move(Published);
        Published = std::move(candidate);
        Catalog = std::move(catalog);
        CatalogVersion = Published->CatalogueGeneration;
        BindingVersion = bindings->Generation;
    }
    return true;
}

bool ActionDispatcher::PublishWithWriter(std::shared_ptr<const CommandCatalog> catalog, const BindingMap& preset,
    const BindingSettings& settings, const BindingMap& additionalRetired, const std::function<bool()>& writer)
{
    if (!catalog || !writer) return false;
    auto bindings = BindingService::Prepare(*catalog, preset, settings, additionalRetired);
    if (!bindings) return false;
    auto candidate = std::make_shared<ActionGeneration>(ActionGeneration{catalog, bindings, 0});
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (SavingBindings || Catalog != catalog || BindingVersion == (std::numeric_limits<std::uint64_t>::max)()) return false;
        candidate->CatalogueGeneration = CatalogVersion;
        bindings->Generation = BindingVersion + 1;
        SavingBindings = true;
    }
    bool written = false;
    try { written = writer(); }
    catch (...) { written = false; }
    std::shared_ptr<const ActionGeneration> retired;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (written)
        {
            retired = std::move(Published);
            Published = std::move(candidate);
            BindingVersion = bindings->Generation;
        }
        SavingBindings = false;
    }
    return written;
}

ActionDispatcher::Lease::~Lease()
{
    if (Owner && Target)
    {
        std::lock_guard<std::mutex> lock(Owner->Mutex);
        --Target->Leases;
        Target.reset();
        Owner->Drained.notify_all();
    }
}

bool ActionDispatcher::ReplaceCatalog(std::shared_ptr<const CommandCatalog> catalog)
{
    if (!catalog)
        return false;
    std::shared_ptr<const CommandCatalog> retired;
    auto candidate = std::make_shared<ActionGeneration>(ActionGeneration{catalog, {}, 0});
    std::shared_ptr<const ActionGeneration> retiredPair;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (SavingBindings) return false;
        if (CatalogVersion == (std::numeric_limits<std::uint64_t>::max)())
            return false;
        for (const auto& pair : Endpoints)
            if (!catalog->Graph().Contains(pair.second->Context))
                return false;
        retired = std::move(Catalog);
        Catalog = std::move(catalog);
        ++CatalogVersion;
        candidate->CatalogueGeneration = CatalogVersion;
        retiredPair = std::move(Published);
        Published = std::move(candidate);
    }
    return true;
}

std::uint64_t ActionDispatcher::CatalogueGeneration() const
{
    std::lock_guard<std::mutex> lock(Mutex);
    return CatalogVersion;
}

Origin ActionDispatcher::Register(EndpointCallbacks callbacks, const std::wstring& context)
{
    if (!callbacks.OwnerThread ||
        !callbacks.Validate || !callbacks.Query || !callbacks.Execute)
        return {};
    auto endpoint = std::make_shared<Endpoint>();
    endpoint->Callbacks = std::move(callbacks);
    endpoint->Context = context;
    std::lock_guard<std::mutex> lock(Mutex);
    if (!Catalog || !Catalog->Graph().Contains(context) || !NextEndpoint ||
        NextEndpoint == (std::numeric_limits<std::uint64_t>::max)())
        return {};
    auto origin = Identity(NextEndpoint++, *endpoint);
    Endpoints.emplace(origin.Endpoint, std::move(endpoint));
    return origin;
}

Origin ActionDispatcher::Identity(std::uint64_t id, const Endpoint& endpoint) const
{
    Origin origin;
    origin.Endpoint = id;
    origin.EndpointGeneration = endpoint.Generation;
    origin.CatalogueGeneration = CatalogVersion;
    origin.BindingGeneration = Published->Bindings ? Published->Bindings->Generation : 0;
    origin.Context = endpoint.Context;
    return origin;
}

Origin ActionDispatcher::CaptureEndpoint(std::uint64_t endpoint, std::uint32_t thread) const
{
    std::lock_guard<std::mutex> lock(Mutex);
    const auto found = Endpoints.find(endpoint);
    if (found == Endpoints.end() || found->second->Callbacks.OwnerThread != thread || !found->second->Accepting)
        return {};
    return Identity(endpoint, *found->second);
}

Origin ActionDispatcher::SetContext(std::uint64_t endpoint, std::uint32_t thread, const std::wstring& context)
{
    std::lock_guard<std::mutex> lock(Mutex);
    const auto found = Endpoints.find(endpoint);
    if (found == Endpoints.end() || found->second->Callbacks.OwnerThread != thread || !found->second->Accepting ||
        !Catalog || !Catalog->Graph().Contains(context))
        return {};
    auto& target = *found->second;
    if (target.Context != context)
    {
        if (target.Generation == (std::numeric_limits<std::uint64_t>::max)())
            return {};
        target.Context = context;
        ++target.Generation;
        target.Queue.clear();
    }
    return Identity(endpoint, target);
}

bool ActionDispatcher::Invalidate(std::uint64_t endpoint)
{
    std::lock_guard<std::mutex> lock(Mutex);
    const auto found = Endpoints.find(endpoint);
    if (found == Endpoints.end() || !found->second->Accepting) return false;
    auto& target = *found->second;
    target.Queue.clear();
    if (target.Generation == (std::numeric_limits<std::uint64_t>::max)())
    {
        target.Accepting = false;
        return false;
    }
    ++target.Generation;
    return true;
}

DispatchResult ActionDispatcher::Acquire(const Origin& origin, std::uint32_t thread, Lease& lease)
{
    std::lock_guard<std::mutex> lock(Mutex);
    const auto it = Endpoints.find(origin.Endpoint);
    if (it == Endpoints.end() || it->second->Generation != origin.EndpointGeneration || it->second->Context != origin.Context)
        return DispatchResult::StaleOrigin;
    const auto& target = it->second;
    if (origin.CatalogueGeneration && origin.CatalogueGeneration != CatalogVersion)
        return DispatchResult::StaleOrigin;
    const auto bindingGeneration = Published->Bindings ? Published->Bindings->Generation : 0;
    if (origin.BindingGeneration != bindingGeneration)
        return DispatchResult::StaleOrigin;
    if (!target->Accepting)
        return DispatchResult::Quiescing;
    if (target->Callbacks.OwnerThread != thread)
        return DispatchResult::WrongThread;
    ++target->Leases;
    lease.Owner = this;
    lease.Target = target;
    lease.Catalog = Catalog;
    lease.CatalogueGeneration = CatalogVersion;
    lease.BindingGeneration = bindingGeneration;
    lease.Published = Published;
    return DispatchResult::Executed;
}

Availability ActionDispatcher::Query(const ActionRequest& request, std::uint32_t thread)
{
    Lease lease;
    if (Acquire(request.Source, thread, lease) != DispatchResult::Executed)
        return {};
    const auto action = lease.Catalog->Find(request.ActionId);
    if (!action || !lease.Catalog->Supports(*action, request.Source.Context) || !lease.Target->Callbacks.Validate(request.Source))
        return {};
    auto result = lease.Target->Callbacks.Query(*action, request.Source);
    if (!lease.Target->Callbacks.Validate(request.Source))
        return {};
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (lease.CatalogueGeneration != CatalogVersion || lease.BindingGeneration != (Published->Bindings ? Published->Bindings->Generation : 0) ||
            lease.Target->Generation != request.Source.EndpointGeneration || lease.Target->Context != request.Source.Context || !lease.Target->Accepting)
            return {};
    }
    return result;
}

DispatchResult ActionDispatcher::Submit(const ActionRequest& request, std::uint32_t thread)
{
    Lease lease;
    const auto acquired = Acquire(request.Source, thread, lease);
    if (acquired != DispatchResult::Executed)
        return acquired;
    const auto action = lease.Catalog->Find(request.ActionId);
    if (!action || !lease.Catalog->Supports(*action, request.Source.Context))
        return DispatchResult::MissingAction;
    auto& callbacks = lease.Target->Callbacks;
    if (!callbacks.Validate(request.Source))
        return DispatchResult::StaleOrigin;
    const auto availability = callbacks.Query(*action, request.Source);
    if (!callbacks.Validate(request.Source))
        return DispatchResult::StaleOrigin;
    if (!availability.Enabled)
        return DispatchResult::Unavailable;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (lease.CatalogueGeneration != CatalogVersion || lease.BindingGeneration != (Published->Bindings ? Published->Bindings->Generation : 0) ||
            lease.Target->Generation != request.Source.EndpointGeneration || lease.Target->Context != request.Source.Context)
            return DispatchResult::StaleOrigin;
        if (!lease.Target->Accepting)
            return DispatchResult::Quiescing;
    }
    return callbacks.Execute(*action, request.Source) ? DispatchResult::Executed : DispatchResult::Unavailable;
}

DispatchResult ActionDispatcher::Queue(const ActionRequest& request, std::uint64_t* requestToken)
{
    if (requestToken)
        *requestToken = 0;
    std::lock_guard<std::mutex> lock(Mutex);
    const auto it = Endpoints.find(request.Source.Endpoint);
    if (it == Endpoints.end() || it->second->Generation != request.Source.EndpointGeneration || it->second->Context != request.Source.Context)
        return DispatchResult::StaleOrigin;
    if (!it->second->Accepting)
        return DispatchResult::Quiescing;
    if (request.Source.CatalogueGeneration && request.Source.CatalogueGeneration != CatalogVersion)
        return DispatchResult::StaleOrigin;
    if (request.Source.BindingGeneration != (Published->Bindings ? Published->Bindings->Generation : 0))
        return DispatchResult::StaleOrigin;
    const auto action = Catalog->Find(request.ActionId);
    if (!action || !Catalog->Supports(*action, request.Source.Context))
        return DispatchResult::MissingAction;
    if (!NextRequest || NextRequest == (std::numeric_limits<std::uint64_t>::max)())
        return DispatchResult::Quiescing;
    const auto token = NextRequest++;
    auto captured = request;
    captured.Source.CatalogueGeneration = CatalogVersion;
    captured.Source.BindingGeneration = Published->Bindings ? Published->Bindings->Generation : 0;
    it->second->Queue.emplace_back(token, std::move(captured));
    if (requestToken)
        *requestToken = token;
    return DispatchResult::Queued;
}

bool ActionDispatcher::CancelQueued(std::uint64_t endpoint, std::uint64_t requestToken)
{
    std::lock_guard<std::mutex> lock(Mutex);
    const auto it = Endpoints.find(endpoint);
    if (it == Endpoints.end() || !requestToken)
        return false;
    auto& queue = it->second->Queue;
    for (auto request = queue.begin(); request != queue.end(); ++request)
        if (request->first == requestToken)
        {
            queue.erase(request);
            return true;
        }
    return false;
}

std::vector<DispatchResult> ActionDispatcher::Deliver(std::uint64_t endpoint, std::uint32_t thread)
{
    const auto queue = TakeQueued(endpoint, thread);
    std::vector<DispatchResult> result;
    for (const auto& request : queue)
        result.push_back(Submit(request, thread));
    return result;
}

std::vector<ActionRequest> ActionDispatcher::TakeQueued(std::uint64_t endpoint, std::uint32_t thread)
{
    std::vector<std::pair<std::uint64_t, ActionRequest>> queue;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto it = Endpoints.find(endpoint);
        if (it == Endpoints.end() || it->second->Callbacks.OwnerThread != thread || !it->second->Accepting)
            return {};
        queue.swap(it->second->Queue);
    }
    std::vector<ActionRequest> result;
    for (const auto& request : queue)
        result.push_back(request.second);
    return result;
}

bool ActionDispatcher::Quiesce(std::uint64_t endpoint, std::chrono::milliseconds timeout)
{
    std::unique_lock<std::mutex> lock(Mutex);
    const auto it = Endpoints.find(endpoint);
    const auto generation = it == Endpoints.end() ? 0 : it->second->Generation;
    if (it != Endpoints.end())
    {
        it->second->Accepting = false;
        it->second->Queue.clear();
    }
    const bool settled = Drained.wait_for(lock, timeout, [&]
    {
        const auto current = Endpoints.find(endpoint);
        return !Retiring.count(endpoint) && (current == Endpoints.end() || current->second->Generation != generation ||
            current->second->Accepting || current->second->Leases == 0);
    });
    const auto current = Endpoints.find(endpoint);
    return settled && !Retiring.count(endpoint) && (current == Endpoints.end() ||
        (current->second->Generation == generation && !current->second->Accepting && current->second->Leases == 0));
}

Origin ActionDispatcher::Restore(std::uint64_t endpoint)
{
    std::unique_lock<std::mutex> lock(Mutex);
    const auto it = Endpoints.find(endpoint);
    if (it == Endpoints.end() || it->second->Accepting ||
        it->second->Generation == (std::numeric_limits<std::uint64_t>::max)())
        return {};
    auto origin = Identity(endpoint, *it->second);
    ++it->second->Generation;
    it->second->Accepting = true;
    origin.EndpointGeneration = it->second->Generation;
    lock.unlock();
    Drained.notify_all();
    return origin;
}

bool ActionDispatcher::Retire(std::uint64_t endpoint)
{
    std::shared_ptr<Endpoint> retired;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (Retiring.count(endpoint))
            return false;
        const auto it = Endpoints.find(endpoint);
        if (it == Endpoints.end())
            return true;
        if (it->second->Accepting || it->second->Leases)
            return false;
        Retiring.insert(endpoint);
        retired = std::move(it->second);
        Endpoints.erase(it);
    }
    retired.reset();
    {
        std::lock_guard<std::mutex> lock(Mutex);
        Retiring.erase(endpoint);
        Drained.notify_all();
    }
    return true;
}
}
