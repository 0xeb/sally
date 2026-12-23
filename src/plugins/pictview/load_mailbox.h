// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>

namespace pictview
{
enum class CanceledLoadDisposition { CloseViewer, RestoreImage };

struct ViewerLoadOwnerState
{
    bool Loading = false;
    bool PreservesImage = false;

    CanceledLoadDisposition FinishCanceled()
    {
        Loading = false;
        const bool preserve = PreservesImage;
        PreservesImage = false;
        return preserve ? CanceledLoadDisposition::RestoreImage : CanceledLoadDisposition::CloseViewer;
    }
};

template<class Result>
class ViewerLoadMailbox
{
public:
    struct Update
    {
        bool ProgressChanged = false;
        std::uint32_t Progress = 0;
        std::unique_ptr<Result> Completion;
    };

    std::uint64_t Begin()
    {
        std::unique_ptr<Result> retired;
        std::uint64_t generation = 0;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            retired = std::move(Completion);
            Active = false;
            ProgressChanged = false;
            Progress = 0;
            if (!Closed && Generation != (std::numeric_limits<std::uint64_t>::max)())
            {
                generation = ++Generation;
                Active = true;
            }
        }
        return generation;
    }

    bool PublishProgress(std::uint64_t generation, std::uint32_t percent)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Active || generation != Generation || Completion) return false;
        percent = (std::min)(percent, std::uint32_t{100});
        if (percent != Progress)
        {
            Progress = percent;
            ProgressChanged = true;
        }
        return true;
    }

    bool Publish(std::uint64_t generation, std::unique_ptr<Result> result)
    {
        if (!result) return false;
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Active || generation != Generation || Completion) return false;
        Completion = std::move(result);
        return true;
    }

    Update Take(std::uint64_t generation)
    {
        Update update;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            if (!Active || generation != Generation) return update;
            update.ProgressChanged = ProgressChanged;
            update.Progress = Progress;
            ProgressChanged = false;
            update.Completion = std::move(Completion);
            if (update.Completion) Active = false;
        }
        return update;
    }

    void Cancel() { Retire(false); }
    void Close() { Retire(true); }

private:
    void Retire(bool close)
    {
        std::unique_ptr<Result> retired;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            Closed = Closed || close;
            Active = false;
            ProgressChanged = false;
            retired = std::move(Completion);
        }
    }

    std::mutex Mutex;
    std::uint64_t Generation = 0;
    bool Closed = false;
    bool Active = false;
    bool ProgressChanged = false;
    std::uint32_t Progress = 0;
    std::unique_ptr<Result> Completion;
};
}
