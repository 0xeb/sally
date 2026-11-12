// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DynamicActionPublisher.h"
#include <cwchar>
#include <memory>
namespace sally::plugin_actions
{
namespace
{
SallyActionTextV1 Text(const std::wstring& value)
{
    return {reinterpret_cast<const std::uint16_t*>(value.data()), static_cast<std::uint32_t>(value.size()), 0};
}
}
bool DynamicActionPublisher::Synchronize(const SallyActionHostV1& host, std::uint64_t connection, std::uint64_t endpoint,
    std::uint64_t contentGeneration, const wchar_t* contextValue, const std::vector<std::wstring>& identities,
    const std::function<SallyActionStatusV1()>& replace, bool retryRejected) noexcept
{
    if (!connection || !endpoint || !contextValue || !replace || !host.ReplaceDynamicActions || !host.CaptureOrigin || !host.FormatShortcut)
        return false;
    try
    {
        {
            std::lock_guard<std::mutex> lock(Mutex);
            if (Busy) return false;
            Busy = true;
        }
        const auto release = [](DynamicActionPublisher* owner) {
            std::lock_guard<std::mutex> lock(owner->Mutex);
            owner->Busy = false;
        };
        const std::unique_ptr<DynamicActionPublisher, decltype(release)> gate(this, release);
        SallyActionOriginV1 before{};
        before.Size = sizeof(before); before.Version = SALLY_ACTIONS_ABI_V1;
        if (host.CaptureOrigin(connection, endpoint, SALLY_ACTION_SOURCE_DIRECT, &before) != SALLY_ACTION_OK)
            return false;
        bool same = false;
        std::set<std::wstring> possible;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            if (Connection != connection)
            {
                Connection = connection;
                SnapshotGeneration = UINT64_MAX;
                ProviderGeneration = 0;
                PossibleIds.clear();
                if (identities.empty())
                {
                    SnapshotGeneration = contentGeneration;
                    ProviderGeneration = before.ConnectionGeneration;
                    return true; // a fresh connection has no additional rows
                }
            }
            same = SnapshotGeneration == contentGeneration && ProviderGeneration == before.ConnectionGeneration;
            possible = PossibleIds;
        }
        std::set<std::wstring> current;
        current.insert(identities.begin(), identities.end());
        if (same)
        {
            bool visible = true;
            const auto context = SallyActionTextV1{reinterpret_cast<const std::uint16_t*>(contextValue), static_cast<std::uint32_t>(std::wcslen(contextValue)), 0};
            for (const auto& id : possible)
            {
                std::uint32_t required = 0;
                std::uint64_t generation = 0;
                const auto status = host.FormatShortcut(connection, Text(id), context, nullptr, 0, &required, &generation);
                if (current.count(id)) visible = visible && (status == SALLY_ACTION_OK || status == SALLY_ACTION_BUFFER_TOO_SMALL);
                else visible = visible && status == SALLY_ACTION_MISSING;
            }
            if (visible)
            {
                std::lock_guard<std::mutex> lock(Mutex);
                PossibleIds = std::move(current);
                return true;
            }
            if (!retryRejected) return false; // pending/rejected; wait for delivery or explicit retry
        }
        {
            std::lock_guard<std::mutex> lock(Mutex);
            PossibleIds.insert(current.begin(), current.end());
        }
        const auto status = replace();
        if (status != SALLY_ACTION_OK && status != SALLY_ACTION_QUEUED) return false;
        SallyActionOriginV1 after{};
        after.Size = sizeof(after); after.Version = SALLY_ACTIONS_ABI_V1;
        const bool captured = host.CaptureOrigin(connection, endpoint, SALLY_ACTION_SOURCE_DIRECT, &after) == SALLY_ACTION_OK;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            SnapshotGeneration = contentGeneration;
            ProviderGeneration = captured ? after.ConnectionGeneration : 0;
        }
        return true;
    }
    catch (...) { return false; }
}
}
