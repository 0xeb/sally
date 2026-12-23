// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include "spl_actions.h"
#include "../shared/actions/DynamicActionPublisher.h"

namespace pictview
{
enum class RecentActionKind { File, Directory };
struct RecentActionInput
{
    RecentActionKind Kind = RecentActionKind::File;
    std::wstring Path;
    bool operator==(const RecentActionInput& other) const { return Kind == other.Kind && Path == other.Path; }
};
struct RecentAction
{
    RecentActionKind Kind = RecentActionKind::File;
    std::wstring Id;
    std::wstring Path;
    std::wstring Label;
    std::uint64_t Adapter = 0;
};
struct RecentActionSnapshot
{
    std::uint64_t Generation = 0;
    std::vector<RecentActionInput> Input;
    std::vector<RecentAction> Actions;
    const RecentAction* Find(std::uint64_t adapter) const;
    const RecentAction* Find(RecentActionKind kind, const std::wstring& path) const;
};

bool HashRecentPath(const std::wstring& path, std::wstring& digest);
std::wstring DisplayRecentPath(const std::wstring& path);

class RecentActionCatalog
{
public:
    using Hasher = std::function<bool(const std::wstring&, std::wstring&)>;
    explicit RecentActionCatalog(Hasher hasher = HashRecentPath);
    std::shared_ptr<const RecentActionSnapshot> Replace(const std::vector<RecentActionInput>& input);
    std::shared_ptr<const RecentActionSnapshot> Read() const;

private:
    mutable std::mutex Mutex;
    Hasher Hash;
    std::shared_ptr<const RecentActionSnapshot> Current;
    struct KnownAction
    {
        RecentActionKind Kind;
        std::wstring Path;
        std::uint64_t Adapter;
    };
    std::map<std::wstring, KnownAction> KnownAdapters;
    std::uint64_t NextAdapter = 70000;
};

class RecentActionDescriptors
{
public:
    explicit RecentActionDescriptors(std::shared_ptr<const RecentActionSnapshot> snapshot,
        std::wstring fileAlias = {}, std::wstring directoryAlias = {});
    RecentActionDescriptors(const RecentActionDescriptors&) = delete;
    RecentActionDescriptors& operator=(const RecentActionDescriptors&) = delete;
    const SallyActionMetadataV1* const* Data() const { return Pointers.data(); }
    std::uint32_t Count() const { return static_cast<std::uint32_t>(Pointers.size()); }

private:
    const std::shared_ptr<const RecentActionSnapshot> Snapshot;
    const SallyActionTextV1 Context;
    const std::array<std::wstring, 2> AliasValues;
    const std::array<SallyActionTextV1, 2> Aliases;
    std::vector<SallyActionMetadataV1> Rows;
    std::vector<const SallyActionMetadataV1*> Pointers;
};

class RecentActionPublisher
{
public:
    bool Synchronize(const SallyActionHostV1& host, std::uint64_t connection,
        std::uint64_t endpoint, std::shared_ptr<const RecentActionSnapshot> snapshot,
        bool retryRejected = false, const std::wstring& fileAlias = {}, const std::wstring& directoryAlias = {}) noexcept;

private:
    sally::plugin_actions::DynamicActionPublisher Publisher;
};
}
