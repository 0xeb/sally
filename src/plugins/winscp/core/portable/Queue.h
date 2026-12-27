// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SessionChannel.h"
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace winscp {
enum class QueueState { Queued, Running, Paused, Cancelling, Completed, Failed, Cancelled };
struct QueueItem
{
    std::uint64_t id = 0;
    std::string title;
    QueueState state = QueueState::Queued;
    std::uint64_t transferred = 0;
    std::string error;
    bool active = false;
    bool cooperative = false;
    std::optional<OperationContext::TransferProgress> transfer;
};
// TTerminalQueue's portable control and cleanup boundary. One dispatcher owns
// all embedded SSH sessions. Tasks create their thread-bound objects inside
// their callback and recreate streams/sessions when explicitly retried.
// Stepped transfers interleave bounded I/O on this dispatcher. Synchronous
// control operations run between steps, without crossing SSH thread ownership.
class TransferQueue
{
public:
    using Task = std::function<void(const OperationContext&)>;
    using Step = std::function<bool(const OperationContext&)>; // true: complete
    using StepFactory = std::function<Step()>; // constructed and released on the worker
    explicit TransferQueue(bool enabled = true, std::function<void()> idle = {});
    ~TransferQueue();
    TransferQueue(const TransferQueue&) = delete;
    TransferQueue& operator=(const TransferQueue&) = delete;
    std::uint64_t Add(std::string title, Task, bool initiallyPaused = false);
    std::uint64_t AddStepped(std::string title, StepFactory, bool initiallyPaused = false);
    // Periodic control work shares the SSH owner thread but never occupies a
    // transfer slot. Its state and handles are released on that thread on stop.
    std::uint64_t AddPeriodic(std::string title, StepFactory, std::chrono::milliseconds interval);
    void SetConcurrency(unsigned);
    unsigned Concurrency() const;
    QueueItem Get(std::uint64_t) const;
    std::vector<QueueItem> Items() const;
    bool Pause(std::uint64_t);
    bool Resume(std::uint64_t);
    bool Cancel(std::uint64_t);
    bool Retry(std::uint64_t);
    bool Remove(std::uint64_t);
    bool MoveBefore(std::uint64_t item, std::uint64_t before = 0);
    void SetEnabled(bool);
    bool Wait(std::uint64_t, std::chrono::milliseconds timeout);
    // Call from outside the worker. Returns after every started task has cleaned
    // up. Tasks must honor OperationContext's cancellation checkpoints.
    void Shutdown();
private:
    struct Job;
    std::shared_ptr<Job> Find(std::uint64_t) const;
    bool Checkpoint(const std::shared_ptr<Job>&);
    std::uint64_t AddSteppedJob(std::string, StepFactory, bool, std::chrono::milliseconds);
    void Run();
    mutable std::mutex mutex_;
    std::mutex shutdownMutex_;
    std::condition_variable changed_;
    std::vector<std::shared_ptr<Job>> jobs_;
    std::function<void()> idle_;
    std::uint64_t next_ = 0;
    std::uint64_t lastStep_ = 0;
    unsigned concurrency_ = 2;
    bool enabled_, stopping_ = false;
    std::thread worker_;
};
}
