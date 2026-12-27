// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "RemoteFiles.h"
#include "SessionChannel.h"
#include <memory>

namespace winscp {
struct TreeEntry
{
    std::string path;
    RemoteFileType type = RemoteFileType::Unknown;
    std::uint64_t size = 0;
    std::optional<RemoteTime> modified;
    std::int64_t precisionNanoseconds = 1000000000;
    std::optional<std::uint32_t> permissions{};
    bool readOnly = false, archive = false;
};
enum class SynchronizeDirection { Remote, Local, Both };
enum class SynchronizeAction
{
    UploadNew, UploadUpdate, DownloadNew, DownloadUpdate, DeleteLocal,
    DeleteRemote, UploadTimestamp, DownloadTimestamp, Conflict
};
struct SynchronizeOptions
{
    SynchronizeDirection direction = SynchronizeDirection::Remote;
    bool compareTime = true, compareSize = false, mirror = false;
    bool existingOnly = false, deleteExtraneous = false, timestampsOnly = false;
    bool recurse = true, includeDirectoriesWhenNonRecursive = false;
    std::function<bool(const TreeEntry&)> include;
    // The local adapter supplies its filesystem's name comparison. Collisions
    // are errors, never an arbitrary choice between two remote names.
    std::function<std::string(const std::string&)> comparisonKey;
};
struct SynchronizeItem
{
    std::string path;
    SynchronizeAction action = SynchronizeAction::Conflict;
    bool checked = false;
    std::optional<TreeEntry> local, remote;
    std::string reason;
};
// Port of TTerminal::SynchronizeCollect's comparison policy. Collection is pure:
// selecting a checklist item never changes either tree.
std::vector<SynchronizeItem> SynchronizeCollect(const std::vector<TreeEntry>& local,
    const std::vector<TreeEntry>& remote, const SynchronizeOptions&);
class SynchronizeCollectTask
{
public:
    SynchronizeCollectTask(std::vector<TreeEntry> local, std::vector<TreeEntry> remote, SynchronizeOptions);
    ~SynchronizeCollectTask();
    bool Step(const OperationContext& = {});
    const std::vector<SynchronizeItem>& Items() const noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};

enum class SynchronizeItemState { Pending, Skipped, Completed, Failed };
struct SynchronizeItemResult { SynchronizeItemState state = SynchronizeItemState::Pending; std::string error; };
struct SynchronizeReport
{
    bool complete = false, cancelled = false;
    std::string error;
    std::vector<SynchronizeItemResult> items;
};
struct SynchronizeOperations
{
    using Step = std::function<bool(const OperationContext&)>;
    std::function<std::optional<TreeEntry>(const std::string&)> readLocal, readRemote;
    std::function<void(const SynchronizeItem&, const OperationContext&)> execute;
    std::function<Step(const SynchronizeItem&, const OperationContext&)> beginExecute;
    std::function<std::optional<TreeEntry>(const std::string&, const OperationContext&)> readRemoteWithContext;
};
class SynchronizeApplyTask
{
public:
    SynchronizeApplyTask(std::vector<SynchronizeItem>, SynchronizeOperations);
    bool Step(const OperationContext& = {});
    const SynchronizeReport& Report() const noexcept { return report_; }
private:
    void Check(const SynchronizeItem&, const OperationContext&);
    std::vector<SynchronizeItem> checklist_;
    SynchronizeOperations operations_;
    SynchronizeOperations::Step execute_;
    SynchronizeReport report_;
    std::size_t index_ = 0;
    bool applying_ = false, done_ = false;
};
// Preflight the entire selected checklist, then recheck each file immediately
// before executing it. Partial results survive any operation failure.
SynchronizeReport SynchronizeApply(const std::vector<SynchronizeItem>&,
    const SynchronizeOperations&, const OperationContext& = {});

// TSynchronizeController's debounce/reconciliation lifecycle. A platform watcher
// feeds notifications on the engine thread. Its overflow and reconnect paths call
// NotifyOverflow; the callback performs a full local/remote comparison.
class KeepUpToDate
{
public:
    using Clock = std::chrono::steady_clock;
    KeepUpToDate(std::chrono::milliseconds debounce, std::function<void()> reconcile);
    void Start(Clock::time_point, bool initialSynchronize);
    void Stop() noexcept;
    void NotifyChange(Clock::time_point);
    void NotifyOverflow(Clock::time_point);
    bool Tick(Clock::time_point);
    bool Pending() const noexcept { return running_ && pending_; }
    bool Running() const noexcept { return running_; }
private:
    std::chrono::milliseconds debounce_;
    std::function<void()> reconcile_;
    Clock::time_point due_{};
    std::uint64_t generation_ = 0;
    bool running_ = false, pending_ = false, reconciling_ = false;
};
}
