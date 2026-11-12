// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "common.h"
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>
namespace sally::zip_actions
{
struct Favorite
{
    CFavoriteSfx Value{};
    std::wstring Identity;
    std::uint64_t Adapter = 0;
};
struct FavoriteSnapshot
{
    std::uint64_t Generation = 0;
    std::vector<Favorite> Values;
};
// Owned settings outlive native menu rebuilds and nested dialogs. Commits compare
// a captured generation and publish the entire candidate atomically.
class FavoriteSettings
{
public:
    FavoriteSettings();
    std::shared_ptr<const FavoriteSnapshot> Read() const;
    bool Commit(std::uint64_t expected, std::vector<Favorite> values) noexcept;
    static std::wstring NewIdentity();
    static std::wstring LegacyIdentity(const char* name);
private:
    mutable std::mutex Mutex;
    std::shared_ptr<const FavoriteSnapshot> Current;
    std::map<std::wstring, std::uint64_t> Known;
    std::uint64_t Next = 0x100000000ull;
};
struct LastUsedSnapshot
{
    std::uint64_t Generation = 0;
    std::optional<CSfxSettings> Value;
};
class LastUsedSettings
{
public:
    LastUsedSettings();
    std::shared_ptr<const LastUsedSnapshot> Read() const;
    bool Publish(const CSfxSettings* value) noexcept;
private:
    mutable std::mutex Mutex;
    std::shared_ptr<const LastUsedSnapshot> Current;
};
LastUsedSettings& LastUsed();
FavoriteSettings& Favorites();
FavoriteSnapshot SortedFavorites();
}
