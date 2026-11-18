// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FolderTreeService.h"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace sally::tree
{

struct FolderTreeService::State
{
    struct Job
    {
        Request Value;
        std::shared_ptr<std::atomic<bool>> Cancelled = std::make_shared<std::atomic<bool>>(false);
    };
    struct ActiveJob
    {
        std::uint64_t Pair, Lifetime, Branch;
        bool Files;
        std::shared_ptr<std::atomic<bool>> Cancelled;
    };
    std::mutex Lock;
    std::condition_variable Changed;
    std::shared_ptr<DirectoryReader> Reader;
    std::function<void()> Wake;
    std::deque<Job> Pending;
    std::vector<ActiveJob> Active;
    std::vector<Listing> Completed;
    CompletionMailbox Mailbox;
    bool Closed = false, DeliveryFailed = false;
};

FolderTreeService::FolderTreeService(std::shared_ptr<DirectoryReader> reader, std::function<void()> wake, CompletionMailbox mailbox)
    : Shared(std::make_shared<State>())
{
    Shared->Active.reserve(2);
    Shared->Reader = std::move(reader);
    Shared->Wake = std::move(wake);
    Shared->Mailbox = std::move(mailbox);
    try
    {
        // Detached workers own the service state. A blocked OS call cannot hold
        // the UI destructor hostage or outlive its reader/cancellation storage.
        std::thread(Worker, Shared).detach();
        std::thread(Worker, Shared).detach();
    }
    catch (...)
    {
        Close();
        throw;
    }
}

FolderTreeService::~FolderTreeService() { Close(); }

bool FolderTreeService::Submit(const Request& request)
{
    std::lock_guard<std::mutex> lock(Shared->Lock);
    if (Shared->Closed) return false;
    const auto same = [&](const State::Job& job) {
        return job.Value.Pair == request.Pair && job.Value.Lifetime == request.Lifetime &&
            job.Value.Files == request.Files && job.Value.Branch == request.Branch;
    };
    // Admission is allocation-before-mutation; rejection keeps existing demand.
    State::Job replacement;
    replacement.Value = request;
    auto pending = std::find_if(Shared->Pending.begin(), Shared->Pending.end(), same);
    if (pending == Shared->Pending.end())
    {
        if (Shared->Pending.size() >= 32) return false;
        Shared->Pending.push_back(std::move(replacement));
    }
    else *pending = std::move(replacement);
    for (auto& active : Shared->Active)
        if (active.Pair == request.Pair && active.Lifetime == request.Lifetime && active.Files == request.Files && active.Branch == request.Branch) active.Cancelled->store(true);
    Shared->Changed.notify_all();
    return true;
}

void FolderTreeService::Cancel(std::uint64_t pair, std::uint64_t lifetime, bool filesOnly)
{
    std::lock_guard<std::mutex> lock(Shared->Lock);
    const auto matches = [&](const State::Job& job) {
        return job.Value.Pair == pair && job.Value.Lifetime == lifetime && (!filesOnly || job.Value.Files);
    };
    Shared->Pending.erase(std::remove_if(Shared->Pending.begin(), Shared->Pending.end(), matches), Shared->Pending.end());
    for (auto& active : Shared->Active)
        if (active.Pair == pair && active.Lifetime == lifetime && (!filesOnly || active.Files)) active.Cancelled->store(true);
    Shared->Changed.notify_all();
}

std::vector<Listing> FolderTreeService::Drain()
{
    std::lock_guard<std::mutex> lock(Shared->Lock);
    std::vector<Listing> ready;
    ready.swap(Shared->Completed);
    return ready;
}

bool FolderTreeService::TakeDeliveryFailure()
{
    std::lock_guard<std::mutex> lock(Shared->Lock);
    const bool failed = Shared->DeliveryFailed;
    Shared->DeliveryFailed = false;
    return failed;
}

void FolderTreeService::Close()
{
    std::lock_guard<std::mutex> lock(Shared->Lock);
    Shared->Closed = true;
    Shared->Wake = {};
    Shared->Pending.clear();
    Shared->Completed.clear();
    for (auto& job : Shared->Active) job.Cancelled->store(true);
    Shared->Changed.notify_all();
}

void FolderTreeService::Worker(std::shared_ptr<State> state)
{
    std::unique_lock<std::mutex> lock(state->Lock);
    for (;;)
    {
        const auto eligible = [&]() {
            auto best = state->Pending.end();
            for (auto it = state->Pending.begin(); it != state->Pending.end(); ++it)
            {
                const bool busy = std::any_of(state->Active.begin(), state->Active.end(), [&](const auto& active) {
                    return active.Pair == it->Value.Pair && active.Lifetime == it->Value.Lifetime;
                });
                if (!busy && (best == state->Pending.end() || (it->Value.Files && !best->Value.Files))) best = it;
            }
            return best;
        };
        state->Changed.wait(lock, [&]() { return state->Closed || eligible() != state->Pending.end(); });
        if (state->Closed) return;
        auto at = eligible();
        State::Job job = std::move(*at);
        state->Pending.erase(at);
        state->Active.push_back({job.Value.Pair, job.Value.Lifetime, job.Value.Branch, job.Value.Files, job.Cancelled});
        lock.unlock();
        Listing result;
        try
        {
            result = state->Reader->Read(job.Value, *job.Cancelled);
            auto returnedPath = std::move(result.Identity.Path);
            result.Identity = job.Value;
            result.Identity.Path = std::move(returnedPath);
        }
        catch (const std::bad_alloc&) { result.Error = ERROR_NOT_ENOUGH_MEMORY; result.Identity = std::move(job.Value); }
        catch (...) { result.Error = ERROR_GEN_FAILURE; result.Identity = std::move(job.Value); }
        result.Cancelled = result.Cancelled || job.Cancelled->load();
        lock.lock();
        state->Active.erase(std::remove_if(state->Active.begin(), state->Active.end(), [&](const auto& item) {
            return item.Cancelled == job.Cancelled;
        }), state->Active.end());
        if (!state->Closed)
        {
            try
            {
                if (state->Mailbox) state->Mailbox(state->Completed, std::move(result));
                else state->Completed.push_back(std::move(result));
                if (state->Wake) state->Wake();
            }
            catch (...)
            {
                // Allocation-free signal: UI fails all outstanding requests and
                // offers Retry instead of leaving any controller Loading forever.
                state->DeliveryFailed = true;
                if (state->Wake) { try { state->Wake(); } catch (...) {} }
            }
        }
        state->Changed.notify_all();
    }
}

} // namespace sally::tree
