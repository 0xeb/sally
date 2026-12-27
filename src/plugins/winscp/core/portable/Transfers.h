// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "LocalFiles.h"
#include "Terminal.h"
#include "CopyNames.h"

namespace winscp {
enum class TransferDecision { Ask, Overwrite, Skip, Cancel, Resume, Append, NewerOnly, DifferentSize };
enum class ResumeSupport { On, Smart, Off };
struct TransferConflict { std::string path; bool upload; TreeEntry source, destination; };
enum class TransferItemState { Pending, Completed, Skipped, Failed, Cancelled };
struct TransferItemResult { std::string path; TransferItemState state = TransferItemState::Pending; std::string error; };
struct TransferOptions
{
    CopyParam copy;
    bool preserveTime = true, move = false;
    ResumeSupport resumeSupport = ResumeSupport::Smart;
    std::uint64_t resumeThreshold = 100 * 1024;
    std::uint64_t bytesPerSecond = 0;
    std::string nameMask = "*";
    CopyNameOptions names;
    std::function<int(std::string_view, std::string_view)> destinationCompare;
    TransferDecision existing = TransferDecision::Ask;
    std::function<TransferDecision(const TransferConflict&, const OperationContext&)> conflict;
    std::function<bool(const TreeEntry&)> include;
    std::function<bool(const TreeEntry&)> textMode;
    std::function<void(const TransferItemResult&)> itemResult;
    // Synchronization binds the source and destination to its preview snapshots.
    std::function<void(const TreeEntry&, const std::optional<TreeEntry>&)> validate;
};
struct TransferStats {
    std::uint64_t files = 0, directories = 0, skipped = 0, bytes = 0;
    std::uint64_t resumedBytes = 0;
    std::vector<TransferItemResult> items;
};

// A transfer's streams and remote handles live on the SSH dispatcher. Each
// step advances one bounded data block or one directory entry, then yields.
class TransferTask
{
public:
    TransferTask(LocalFiles&, SftpFileSystem&, std::string remoteDirectory,
        std::vector<std::string> names, bool upload, TransferOptions, const OperationContext& = {},
        const std::vector<std::string>& exactTargets = {});
    ~TransferTask();
    TransferTask(const TransferTask&) = delete;
    TransferTask& operator=(const TransferTask&) = delete;
    bool Step(const OperationContext& = {});
    const TransferStats& Stats() const noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};

// TTerminal's foreground selection orchestration. Each file uses exclusive
// temporary output and a checked publish. Completed files survive a later error.
class Transfers
{
public:
    Transfers(LocalFiles&, SftpFileSystem&, std::string remoteDirectory, const OperationContext& = {});
    TransferStats Upload(const std::vector<std::string>& names, const TransferOptions& = {}, const OperationContext& = {});
    TransferStats Download(const std::vector<std::string>& names, const TransferOptions& = {}, const OperationContext& = {});
private:
    LocalFiles& local_;
    SftpFileSystem& fs_;
    std::string remoteDirectory_;
};
}
