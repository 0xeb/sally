// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/TaskListTypes.h"

#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sally::tasks
{

class TaskRegistry
{
public:
    using Probe = std::function<std::optional<std::uint64_t>(int pid)>;

    TaskRegistry(std::filesystem::path folder, Probe probe, std::function<bool(int)> possiblyAlive = {})
        : folder_(std::move(folder)), probe_(std::move(probe)), possiblyAlive_(std::move(possiblyAlive)) {}

    bool Register(int pid, std::uint64_t start, bool checksProfileUsage = false)
    {
        if (!Prepare())
            return false;
        return Locked([&] {
            const std::uint64_t order = Bump();
            return Write(Name(pid, ".process"), std::to_string(pid) + " " + std::to_string(start) + " " +
                         std::to_string(order) + (checksProfileUsage ? " profiles-v1" : ""));
        });
    }

    void Unregister(int pid)
    {
        Locked([&] {
            std::error_code error;
            if (std::filesystem::remove(Name(pid, ".process"), error))
                Bump();
            std::filesystem::remove(Name(pid, ".request"), error);
            std::filesystem::remove(Name(pid, ".ack"), error);
            return true;
        });
    }

    std::vector<TaskProcess> List()
    {
        std::vector<TaskProcess> out;
        Locked([&] {
            std::error_code error;
            bool dropped = false;
            for (const auto& entry : std::filesystem::directory_iterator(folder_, error))
            {
                if (entry.path().extension() != ".process")
                    continue;
                TaskProcess process;
                std::ifstream file(entry.path());
                if (!(file >> process.pid >> process.start >> process.order))
                    continue;
                const std::optional<std::uint64_t> now = probe_ ? probe_(process.pid) : std::nullopt;
                if (!now && possiblyAlive_ && possiblyAlive_(process.pid))
                    continue;
                if (!now || *now != process.start)
                {
                    std::filesystem::remove(entry.path(), error);
                    dropped = true;
                    continue;
                }
                out.push_back(process);
            }
            if (dropped)
                Bump();
            return true;
        });
        std::sort(out.begin(), out.end(), [](const TaskProcess& a, const TaskProcess& b) { return a.order < b.order; });
        return out;
    }

    std::uint64_t Generation() const
    {
        std::ifstream file(folder_ / "generation");
        std::uint64_t value = 0;
        file >> value;
        return value;
    }

    bool HasUnknownProfilePeer(int ownPid)
    {
        return !Locked([&] {
            std::error_code error;
            std::filesystem::directory_iterator it(folder_, error), end;
            for (; !error && it != end; it.increment(error))
            {
                if (it->path().extension() != ".process") continue;
                TaskProcess peer;
                std::string marker;
                std::ifstream file(it->path());
                if (!(file >> peer.pid >> peer.start >> peer.order)) return false;
                if (peer.pid == ownPid) continue;
                const auto now = probe_ ? probe_(peer.pid) : std::nullopt;
                if (!now && possiblyAlive_ && possiblyAlive_(peer.pid)) return false;
                if (now && *now == peer.start && (!(file >> marker) || marker != "profiles-v1")) return false;
            }
            return !error;
        });
    }

    bool Request(int pid, TaskCommand command, std::uint64_t nowMs)
    {
        std::error_code error;
        std::filesystem::remove(Name(pid, ".ack"), error);
        return Write(Name(pid, ".request"),
                     std::to_string(static_cast<int>(command)) + " " + std::to_string(nowMs + RequestValidMs));
    }

    std::optional<TaskCommand> TakeRequest(int pid, std::uint64_t nowMs)
    {
        const std::filesystem::path request = Name(pid, ".request"), ack = Name(pid, ".ack");
        int command = 0;
        std::uint64_t deadline = 0;
        {
            std::ifstream file(request);
            if (!(file >> command >> deadline))
                return std::nullopt;
        }
        std::error_code error;
        if (nowMs > deadline || command < 1 || command > 3)
        {
            std::filesystem::remove(request, error);
            return std::nullopt;
        }
        std::filesystem::rename(request, ack, error);
        if (error)
            return std::nullopt;
        return static_cast<TaskCommand>(command);
    }

    bool Acknowledged(int pid) const { return std::filesystem::exists(Name(pid, ".ack")); }

    const std::filesystem::path& Folder() const { return folder_; }

private:
    std::filesystem::path Name(int pid, const char* suffix) const { return folder_ / (std::to_string(pid) + suffix); }

    bool Prepare()
    {
        std::error_code error;
        std::filesystem::create_directories(folder_, error);
        std::filesystem::permissions(folder_, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace,
                                     error);
        return std::filesystem::is_directory(folder_);
    }

    template <typename F>
    bool Locked(F&& work)
    {
        const std::string lock = (folder_ / "lock").string();
        std::FILE* file = std::fopen(lock.c_str(), "a");
        if (file == nullptr)
            return false;
        if (flock(fileno(file), LOCK_EX) != 0)
        {
            std::fclose(file);
            return false;
        }
        const bool result = work();
        flock(fileno(file), LOCK_UN);
        std::fclose(file);
        return result;
    }

    std::uint64_t Bump()
    {
        const std::uint64_t next = Generation() + 1;
        Write(folder_ / "generation", std::to_string(next));
        return next;
    }

    static bool Write(const std::filesystem::path& path, const std::string& text)
    {
        const std::filesystem::path temporary = path.string() + ".tmp";
        {
            std::ofstream file(temporary, std::ios::trunc);
            if (!(file << text))
                return false;
        }
        std::error_code error;
        std::filesystem::rename(temporary, path, error);
        return !error;
    }

    std::filesystem::path folder_;
    Probe probe_;
    std::function<bool(int)> possiblyAlive_;
};
}
