// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Queue.h"
#include <algorithm>
#include <limits>

namespace winscp {
namespace {
bool Finished(QueueState state)
{ return state == QueueState::Completed || state == QueueState::Failed || state == QueueState::Cancelled; }
}
struct TransferQueue::Job
{
    QueueItem item;
    Task task;
    StepFactory factory;
    Step step; // only touched on the worker; always cleared there
    bool active = false, cancelled = false, paused = false;
    std::chrono::milliseconds interval{0};
    std::chrono::steady_clock::time_point due{};
};
TransferQueue::TransferQueue(bool enabled, std::function<void()> idle)
    : idle_(std::move(idle)), enabled_(enabled), worker_([this] { Run(); }) {}
TransferQueue::~TransferQueue() { Shutdown(); }
std::shared_ptr<TransferQueue::Job> TransferQueue::Find(std::uint64_t id) const
{
    const auto found = std::find_if(jobs_.begin(), jobs_.end(), [&](const auto& job) { return job->item.id == id; });
    if (found == jobs_.end()) throw std::out_of_range("Queue item does not exist");
    return *found;
}
std::uint64_t TransferQueue::Add(std::string title, Task task, bool initiallyPaused)
{
    if (!task) throw std::invalid_argument("Queue task is empty");
    std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_) throw std::logic_error("Queue is shutting down");
    if (next_ == (std::numeric_limits<std::uint64_t>::max)()) throw std::overflow_error("Queue identity space exhausted");
    auto job = std::make_shared<Job>(); job->item.id = ++next_;
    job->paused = initiallyPaused;
    if (initiallyPaused) job->item.state = QueueState::Paused;
    job->item.title = std::move(title); job->task = std::move(task);
    jobs_.push_back(job); changed_.notify_all(); return job->item.id;
}
std::uint64_t TransferQueue::AddStepped(std::string title, StepFactory factory, bool initiallyPaused)
{ return AddSteppedJob(std::move(title), std::move(factory), initiallyPaused, std::chrono::milliseconds(0)); }
std::uint64_t TransferQueue::AddPeriodic(std::string title, StepFactory factory, std::chrono::milliseconds interval)
{
    if (interval.count() <= 0 || interval > std::chrono::seconds(60)) throw std::invalid_argument("Periodic queue interval must be between 1 ms and 60 seconds");
    return AddSteppedJob(std::move(title), std::move(factory), false, interval);
}
std::uint64_t TransferQueue::AddSteppedJob(std::string title, StepFactory factory, bool initiallyPaused, std::chrono::milliseconds interval)
{
    if (!factory) throw std::invalid_argument("Queue step factory is empty");
    std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_) throw std::logic_error("Queue is shutting down");
    if (next_ == (std::numeric_limits<std::uint64_t>::max)()) throw std::overflow_error("Queue identity space exhausted");
    auto job = std::make_shared<Job>(); job->item.id = ++next_;
    job->item.title = std::move(title); job->factory = std::move(factory); job->item.cooperative = true;
    job->paused = initiallyPaused;
    job->interval = interval;
    if (initiallyPaused) job->item.state = QueueState::Paused;
    jobs_.push_back(job); changed_.notify_all(); return job->item.id;
}
void TransferQueue::SetConcurrency(unsigned count)
{
    if (count == 0 || count > 32) throw std::invalid_argument("Transfer concurrency must be between 1 and 32");
    std::lock_guard<std::mutex> lock(mutex_); concurrency_ = count; changed_.notify_all();
}
unsigned TransferQueue::Concurrency() const
{ std::lock_guard<std::mutex> lock(mutex_); return concurrency_; }
QueueItem TransferQueue::Get(std::uint64_t id) const
{ std::lock_guard<std::mutex> lock(mutex_); return Find(id)->item; }
std::vector<QueueItem> TransferQueue::Items() const
{
    std::lock_guard<std::mutex> lock(mutex_); std::vector<QueueItem> items;
    for (const auto& job : jobs_) items.push_back(job->item);
    return items;
}
bool TransferQueue::Pause(std::uint64_t id)
{
    std::lock_guard<std::mutex> lock(mutex_); const auto job = Find(id);
    if (job->item.state != QueueState::Queued && job->item.state != QueueState::Running) return false;
    job->paused = true; job->item.state = QueueState::Paused; changed_.notify_all(); return true;
}
bool TransferQueue::Resume(std::uint64_t id)
{
    std::lock_guard<std::mutex> lock(mutex_); const auto job = Find(id);
    if (job->item.state != QueueState::Paused) return false;
    job->paused = false; job->item.state = job->active ? QueueState::Running : QueueState::Queued;
    changed_.notify_all(); return true;
}
bool TransferQueue::Cancel(std::uint64_t id)
{
    std::lock_guard<std::mutex> lock(mutex_); const auto job = Find(id);
    if (Finished(job->item.state) || job->cancelled) return false;
    job->cancelled = true; job->paused = false;
    job->item.state = job->active ? QueueState::Cancelling : QueueState::Cancelled;
    changed_.notify_all(); return true;
}
bool TransferQueue::Retry(std::uint64_t id)
{
    std::lock_guard<std::mutex> lock(mutex_); const auto job = Find(id);
    if (stopping_ || job->active || (job->item.state != QueueState::Failed && job->item.state != QueueState::Cancelled)) return false;
    job->cancelled = job->paused = false; job->item.state = QueueState::Queued;
    job->due = {};
    job->item.error.clear(); job->item.transferred = 0; job->item.transfer.reset(); changed_.notify_all(); return true;
}
bool TransferQueue::Remove(std::uint64_t id)
{
    std::lock_guard<std::mutex> lock(mutex_); const auto job = Find(id);
    if (job->active || !Finished(job->item.state)) return false;
    jobs_.erase(std::find(jobs_.begin(), jobs_.end(), job)); return true;
}
bool TransferQueue::MoveBefore(std::uint64_t id, std::uint64_t before)
{
    std::lock_guard<std::mutex> lock(mutex_); const auto job = Find(id);
    if (id == before) return true;
    const auto target = before ? Find(before) : std::shared_ptr<Job>();
    if (job->active || Finished(job->item.state) || (target && (target->active || Finished(target->item.state)))) return false;
    jobs_.erase(std::find(jobs_.begin(), jobs_.end(), job));
    jobs_.insert(target ? std::find(jobs_.begin(), jobs_.end(), target) : jobs_.end(), job);
    changed_.notify_all(); return true;
}
void TransferQueue::SetEnabled(bool enabled)
{ std::lock_guard<std::mutex> lock(mutex_); enabled_ = enabled; changed_.notify_all(); }
bool TransferQueue::Wait(std::uint64_t id, std::chrono::milliseconds timeout)
{
    if (timeout.count() < 0) throw std::invalid_argument("Queue wait timeout is invalid");
    std::unique_lock<std::mutex> lock(mutex_); const auto job = Find(id);
    return changed_.wait_for(lock, timeout, [&] { return Finished(job->item.state); });
}
bool TransferQueue::Checkpoint(const std::shared_ptr<Job>& job)
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (job->factory) return job->cancelled || stopping_; // pauses take effect between steps
    while (job->paused && !job->cancelled && !stopping_) {
        if (idle_) {
            lock.unlock(); idle_(); lock.lock();
            changed_.wait_for(lock, std::chrono::milliseconds(1), [&] { return !job->paused || job->cancelled || stopping_; });
        }
        else changed_.wait_for(lock, std::chrono::milliseconds(25));
    }
    return job->cancelled || stopping_;
}
void TransferQueue::Run()
{
    for (;;) {
        std::shared_ptr<Job> job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto ready = [&] {
                // Cancelled stepped jobs must release their handles before a
                // subsequent control operation may close their SSH session.
                for (const auto& candidate : jobs_) if (candidate->active && candidate->factory && (candidate->cancelled || stopping_)) {
                    job = candidate; return true;
                }
                if (stopping_) return true;
                if (!enabled_) return false;
                for (const auto& candidate : jobs_) if (!candidate->factory && candidate->item.state == QueueState::Queued) {
                    job = candidate; return true;
                }
                unsigned active = 0;
                for (const auto& candidate : jobs_) if (candidate->active && candidate->factory && candidate->interval.count() == 0) ++active;
                for (const auto& candidate : jobs_) if (candidate->factory && candidate->interval.count() && candidate->item.state == QueueState::Queued) {
                    job = candidate; return true;
                }
                if (active < concurrency_) {
                    for (const auto& candidate : jobs_) if (candidate->factory && candidate->item.state == QueueState::Queued) {
                        job = candidate; return true;
                    }
                }
                const auto previous = std::find_if(jobs_.begin(), jobs_.end(), [&](const auto& candidate) { return candidate->item.id == lastStep_; });
                const auto start = previous == jobs_.end() ? 0u : static_cast<std::size_t>(previous - jobs_.begin() + 1);
                for (std::size_t offset = 0; offset < jobs_.size(); ++offset) {
                    const auto& candidate = jobs_[(start + offset) % jobs_.size()];
                    if (candidate->active && candidate->factory && !candidate->paused && !candidate->cancelled &&
                        std::chrono::steady_clock::now() >= candidate->due) {
                        job = candidate; return true;
                    }
                }
                return false;
            };
            while (!ready()) {
                if (!idle_) {
                    const bool periodic = std::any_of(jobs_.begin(), jobs_.end(), [](const auto& candidate) {
                        return candidate->active && candidate->interval.count() && !candidate->paused;
                    });
                    if (periodic) changed_.wait_for(lock, std::chrono::milliseconds(10), ready);
                    else changed_.wait(lock, ready);
                    continue;
                }
                // The dispatcher owns the sessions even when no transfer is
                // running. Never hold the queue lock across network callbacks.
                lock.unlock(); idle_(); lock.lock();
                changed_.wait_for(lock, std::chrono::milliseconds(10), ready);
            }
            if (stopping_ && !job) return;
            job->active = job->item.active = true; job->item.state = QueueState::Running;
        }
        std::string error;
        bool cancelled = false, failed = false, complete = true;
        try {
            OperationContext context;
            context.cancelled = [&] { return Checkpoint(job); };
            context.progress = [&](std::uint64_t bytes) { std::lock_guard<std::mutex> lock(mutex_); job->item.transferred = bytes; changed_.notify_all(); };
            context.transferProgress = [&](const OperationContext::TransferProgress& value) {
                std::lock_guard<std::mutex> lock(mutex_); job->item.transfer = value; changed_.notify_all();
            };
            if (job->factory) {
                if (context.cancelled()) throw OperationCancelled();
                if (!job->step) job->step = job->factory();
                if (!job->step) throw std::runtime_error("Queue step factory returned no operation");
                complete = job->step(context);
                if (!complete && idle_) idle_();
            } else job->task(context);
        } catch (const OperationCancelled&) { cancelled = true; }
        catch (const std::exception& failure) { failed = true; error = failure.what(); }
        catch (...) { failed = true; error = "Queue task failed with an unknown error"; }
        if (complete || cancelled || failed) job->step = {};
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (job->factory) lastStep_ = job->item.id;
            if (!complete && !cancelled && !failed) {
                job->due = std::chrono::steady_clock::now() + job->interval;
                changed_.notify_all(); continue;
            }
            job->active = job->item.active = false;
            job->item.state = cancelled || (failed && (job->cancelled || stopping_)) ? QueueState::Cancelled : failed ? QueueState::Failed : QueueState::Completed;
            job->item.error = std::move(error); changed_.notify_all();
        }
    }
}
void TransferQueue::Shutdown()
{
    if (std::this_thread::get_id() == worker_.get_id()) throw std::logic_error("Queue cannot join its own worker");
    std::lock_guard<std::mutex> shutdownLock(shutdownMutex_);
    {
        std::lock_guard<std::mutex> lock(mutex_); stopping_ = true;
        for (const auto& job : jobs_) if (!Finished(job->item.state)) {
            job->cancelled = true; job->paused = false;
            job->item.state = job->active ? QueueState::Cancelling : QueueState::Cancelled;
        }
        changed_.notify_all();
    }
    if (worker_.joinable()) worker_.join();
}
}
