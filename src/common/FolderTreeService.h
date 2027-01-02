// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "FolderTree.h"
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <vector>

namespace sally::tree
{

class DirectoryReader
{
public:
    virtual ~DirectoryReader() = default;
    virtual Listing Read(const Request& request, const std::atomic<bool>& cancelled) = 0;
};

class FolderTreeService
{
public:
    using CompletionMailbox = std::function<void(std::vector<Listing>&, Listing&&)>;
    FolderTreeService(std::shared_ptr<DirectoryReader> reader, std::function<void()> wake, CompletionMailbox mailbox = {});
    ~FolderTreeService();
    FolderTreeService(const FolderTreeService&) = delete;
    FolderTreeService& operator=(const FolderTreeService&) = delete;
    bool Submit(const Request& request);
    void Cancel(std::uint64_t pair, std::uint64_t lifetime, bool filesOnly = false);
    std::vector<Listing> Drain();
    bool TakeDeliveryFailure();
    void Close();
    void CloseAndWait();
    bool CloseAndWait(std::chrono::milliseconds limit);

private:
    struct State;
    std::shared_ptr<State> Shared;
    static void Worker(std::shared_ptr<State> state);
};

std::shared_ptr<DirectoryReader> MakeWin32TreeReader();
std::shared_ptr<DirectoryReader> MakeWin32PanelReader();
std::shared_ptr<DirectoryReader> MakePosixTreeReader();
bool IsLocalTreeLocation(const std::wstring& path);

}
