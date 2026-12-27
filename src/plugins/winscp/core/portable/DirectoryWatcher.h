// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <chrono>
#include <filesystem>
#include <memory>

namespace winscp {
struct DirectoryWatchEvent { bool changed = false, overflow = false, lost = false; };
class DirectoryWatcher
{
public:
    DirectoryWatcher();
    ~DirectoryWatcher();
    DirectoryWatcher(const DirectoryWatcher&) = delete;
    DirectoryWatcher& operator=(const DirectoryWatcher&) = delete;
    void Start(const std::filesystem::path& root, bool recursive);
    DirectoryWatchEvent Poll(std::chrono::milliseconds timeout);
    void Stop() noexcept;
    bool Running() const noexcept;
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
