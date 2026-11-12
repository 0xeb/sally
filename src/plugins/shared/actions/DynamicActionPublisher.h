// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../spl_actions.h"
#include <cstdint>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <vector>
namespace sally::plugin_actions
{
// One publisher per provider module. Host calls and descriptor allocation happen
// outside its lock. A queued replacement is rechecked against actual visibility.
class DynamicActionPublisher
{
public:
    bool Synchronize(const SallyActionHostV1& host, std::uint64_t connection, std::uint64_t endpoint,
        std::uint64_t contentGeneration, const wchar_t* contextValue, const std::vector<std::wstring>& identities,
        const std::function<SallyActionStatusV1()>& replace, bool retryRejected = false) noexcept;
private:
    std::mutex Mutex;
    bool Busy = false;
    std::uint64_t Connection = 0, SnapshotGeneration = UINT64_MAX, ProviderGeneration = 0;
    std::set<std::wstring> PossibleIds;
};
}
