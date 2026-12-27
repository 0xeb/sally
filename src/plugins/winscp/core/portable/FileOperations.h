// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SftpFileSystem.h"
#include "Transfers.h"

namespace winscp {
struct MetadataStats { std::uint64_t updated = 0, skippedLinks = 0; };
class RemoteMutationTask {
public:
    RemoteMutationTask(SftpFileSystem&, std::string directory, std::vector<std::string>, const OperationContext& = {});
    RemoteMutationTask(SftpFileSystem&, std::string directory, std::vector<std::string>, const RemoteAttributes&,
        bool recursive, bool directoryExecute, const OperationContext& = {});
    ~RemoteMutationTask();
    RemoteMutationTask(const RemoteMutationTask&) = delete;
    RemoteMutationTask& operator=(const RemoteMutationTask&) = delete;
    bool Step(const OperationContext& = {});
    const MetadataStats& Stats() const noexcept;
    const std::vector<TransferItemResult>& Items() const noexcept;
private:
    struct State; std::unique_ptr<State> state_;
};
class RemoteTransferTask {
public:
    RemoteTransferTask(SftpFileSystem&, std::string sourceDirectory, std::vector<std::string>,
        std::string destinationDirectory, TransferOptions, const OperationContext& = {});
    ~RemoteTransferTask();
    RemoteTransferTask(const RemoteTransferTask&) = delete;
    RemoteTransferTask& operator=(const RemoteTransferTask&) = delete;
    bool Step(const OperationContext& = {});
    const TransferStats& Stats() const noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};
// Shared remote operations for a panel selection. Names are single components;
// callers copy the selection before dispatching it to the engine worker.
class FileOperations
{
public:
    FileOperations(SftpFileSystem&, std::string directory);
    void CreateDirectory(const std::string& name, const OperationContext& = {});
    void Rename(const std::string& oldName, const std::string& newName, const OperationContext& = {});
    void Delete(const std::vector<std::string>& names, const OperationContext& = {});
    TransferStats TransferWithin(const std::vector<std::string>& names, const std::string& targetDirectory,
        const TransferOptions&, const OperationContext& = {});
    MetadataStats ChangeAttributes(const std::vector<std::string>& names, const RemoteAttributes& changes,
        bool recursive, bool directoryExecute, const OperationContext& = {});
private:
    static void Name(const std::string&);
    std::string Path(const std::string&) const;
    SftpFileSystem& fs_;
    std::string directory_;
};
}
