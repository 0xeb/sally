// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <string>
namespace sally::regedt_actions
{
// One copied request per never-reused private SDK command. No worker-owned
// std::wstring is shared with the main thread, and late delivery cannot consume
// a newer request. Host destination validation is a separate admission boundary.
class FocusRequests
{
public:
    using Clock = std::chrono::steady_clock;
    static constexpr unsigned First = 900000, Last = 999999;
    struct Request { std::wstring Path, Name; Clock::time_point Expires; };
    std::optional<unsigned> Prepare(std::wstring path, std::wstring name, Clock::time_point now = Clock::now())
    {
        if (path.empty()) return {};
        std::lock_guard<std::mutex> lock(Mutex);
        for (auto row = Pending.begin(); row != Pending.end();)
            if (row->second.Expires <= now) row = Pending.erase(row); else ++row;
        if (Next > Last || Pending.size() >= 64) return {};
        const auto command = Next++;
        Pending.emplace(command, Request{std::move(path), std::move(name), now + std::chrono::milliseconds(500)});
        return command;
    }
    std::optional<Request> Take(unsigned command, Clock::time_point now = Clock::now())
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto row = Pending.find(command);
        if (row == Pending.end()) return {};
        auto request = std::move(row->second); Pending.erase(row);
        return request.Expires > now ? std::optional<Request>(std::move(request)) : std::nullopt;
    }
    void Clear() { std::lock_guard<std::mutex> lock(Mutex); Pending.clear(); }
private:
    std::mutex Mutex;
    unsigned Next = First;
    std::map<unsigned, Request> Pending;
};
}
