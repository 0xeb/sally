// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The queue of the disk Copy and Move operations (COperationsQueue, worker.cpp), toolkit-neutral: the
// operations in their order, each running, paused by its queue (auto-paused) or paused by the user. An
// operation that starts "on idle" starts auto-paused when another runs or was paused by hand; when an
// operation ends, or one is sent to wait for the others ("Wait Until All Other Copy/Move Operations are
// Finished": moved to the end, auto-paused), the first is resumed if none runs and none was paused by
// hand. The caller keeps the lock and posts the resume.

#include <cstddef>
#include <optional>
#include <vector>

enum class SalQueuedState
{
    Running = 0,
    AutoPaused = 1,
    ManuallyPaused = 2,
};

template <class Id> class SalOperationsQueue
{
public:
    // AddOperation: false when it is queued already; 'startPaused' set when it must start auto-paused
    bool Add(Id id, bool startOnIdle, bool& startPaused)
    {
        for (const Entry& e : ops_)
            if (e.id == id)
                return false;
        startPaused = false;
        if (startOnIdle)
        {
            size_t j = 0;
            for (; j < ops_.size() && ops_[j].state == SalQueuedState::AutoPaused; j++)
                ; // another running or paused by hand: this one waits
            startPaused = j < ops_.size();
        }
        ops_.push_back({id, startPaused ? SalQueuedState::AutoPaused : SalQueuedState::Running});
        return true;
    }

    // OperationEnded: removed; unless 'doNotResume', the operation to resume (the first, when none runs
    // and none was paused by hand)
    std::optional<Id> Ended(Id id, bool doNotResume)
    {
        bool found = false;
        for (size_t i = 0; i < ops_.size(); i++)
            if (ops_[i].id == id)
            {
                ops_.erase(ops_.begin() + static_cast<std::ptrdiff_t>(i));
                found = true;
                break;
            }
        if (!found || doNotResume)
            return std::nullopt;
        return FirstToResume();
    }

    // SetPaused: the user's Pause or Resume
    void SetPaused(Id id, SalQueuedState state)
    {
        for (Entry& e : ops_)
            if (e.id == id)
            {
                e.state = state;
                return;
            }
    }

    // AutoPauseOperation: moved to the end, auto-paused; the operation to resume, if any
    std::optional<Id> AutoPause(Id id)
    {
        for (size_t i = 0; i < ops_.size(); i++)
            if (ops_[i].id == id)
            {
                ops_.erase(ops_.begin() + static_cast<std::ptrdiff_t>(i));
                ops_.push_back({id, SalQueuedState::AutoPaused});
                break;
            }
        return FirstToResume();
    }

    bool Empty() const { return ops_.empty(); }
    int Count() const { return static_cast<int>(ops_.size()); } // GetNumOfOperations
    bool Contains(Id id) const
    {
        for (const Entry& e : ops_)
            if (e.id == id)
                return true;
        return false;
    }

private:
    struct Entry
    {
        Id id;
        SalQueuedState state;
    };

    std::optional<Id> FirstToResume() const
    {
        size_t j = 0;
        for (; j < ops_.size() && ops_[j].state == SalQueuedState::AutoPaused; j++)
            ;
        if (j == ops_.size() && !ops_.empty())
            return ops_[0].id;
        return std::nullopt;
    }

    std::vector<Entry> ops_;
};
