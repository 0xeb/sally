// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "LocalFiles.h"
#include "Terminal.h"

namespace winscp {
class SynchronizeScanTask
{
public:
    SynchronizeScanTask(LocalFiles&, SftpFileSystem&, std::string remoteRoot, SynchronizeOptions, const OperationContext& = {});
    ~SynchronizeScanTask();
    bool Step(const OperationContext& = {});
    const std::vector<SynchronizeItem>& Items() const noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};
// TTerminal's synchronization execution, shared by foreground synchronization
// and TSynchronizeController's full reconciliation callback.
class Synchronizer
{
public:
    Synchronizer(LocalFiles&, SftpFileSystem&, std::string remoteRoot, const OperationContext& = {});
    std::vector<SynchronizeItem> Collect(const SynchronizeOptions&, const OperationContext& = {});
    SynchronizeReport Apply(const std::vector<SynchronizeItem>&, const OperationContext& = {});
    std::unique_ptr<SynchronizeApplyTask> BeginApply(std::vector<SynchronizeItem>);
private:
    std::optional<TreeEntry> RemoteInfo(const std::string&, const OperationContext&);
    void Execute(const SynchronizeItem&, const OperationContext&);
    std::string RemotePath(const std::string&) const;
    LocalFiles& local_;
    SftpFileSystem& fs_;
    std::string remoteRoot_;
};
}
