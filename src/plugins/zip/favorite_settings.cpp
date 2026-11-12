// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "favorite_settings.h"
#include "../shared/actions/StableActionId.h"
#include <algorithm>
#include <set>
namespace sally::zip_actions
{
FavoriteSettings::FavoriteSettings() : Current(std::make_shared<FavoriteSnapshot>()) {}
std::shared_ptr<const FavoriteSnapshot> FavoriteSettings::Read() const
{
    std::lock_guard<std::mutex> lock(Mutex);
    return Current;
}
std::wstring FavoriteSettings::NewIdentity()
{
    GUID guid{};
    if (FAILED(CoCreateGuid(&guid))) return {};
    constexpr wchar_t hex[] = L"0123456789abcdef";
    std::wstring identity = L"sfx.favorite.";
    const auto bytes = reinterpret_cast<const unsigned char*>(&guid);
    for (unsigned i = 0; i < sizeof(guid); ++i) { identity += hex[bytes[i] >> 4]; identity += hex[bytes[i] & 15]; }
    return identity;
}
std::wstring FavoriteSettings::LegacyIdentity(const char* name)
{
    std::wstring digest;
    return name && *name && plugin_actions::HashUtf16ActionIdentity(ZipTextToWide(name), digest) ? L"sfx.favorite." + digest : L"";
}
bool FavoriteSettings::Commit(std::uint64_t expected, std::vector<Favorite> values) noexcept
{
    try
    {
        // Hashing, allocation and imported-record validation precede the lock.
        if (values.size() > 30000) return false; // Native menu command range 30000..59999.
        std::set<std::wstring> ids;
        for (auto& row : values)
        {
            if (!memchr(row.Value.Name, 0, sizeof(row.Value.Name))) return false;
            if (row.Identity.empty()) row.Identity = LegacyIdentity(row.Value.Name);
            if (row.Identity.compare(0, 13, L"sfx.favorite.") || (row.Identity.size() != 45 && row.Identity.size() != 77) ||
                row.Identity.find_first_not_of(L"0123456789abcdef", 13) != std::wstring::npos || !ids.insert(row.Identity).second) return false;
        }
        auto next = std::make_shared<FavoriteSnapshot>();
        next->Values = std::move(values);
        std::lock_guard<std::mutex> lock(Mutex);
        if (Current->Generation != expected || expected == UINT64_MAX) return false;
        auto known = Known;
        auto adapter = Next;
        for (auto& row : next->Values)
        {
            auto found = known.find(row.Identity);
            if (found == known.end())
            {
                if (adapter == UINT64_MAX) return false;
                found = known.emplace(row.Identity, adapter++).first;
            }
            row.Adapter = found->second;
        }
        next->Generation = expected + 1;
        Known.swap(known); Next = adapter; Current = std::move(next);
        return true;
    }
    catch (...) { return false; }
}
LastUsedSettings::LastUsedSettings() : Current(std::make_shared<LastUsedSnapshot>()) {}
std::shared_ptr<const LastUsedSnapshot> LastUsedSettings::Read() const
{
    std::lock_guard<std::mutex> lock(Mutex);
    return Current;
}
bool LastUsedSettings::Publish(const CSfxSettings* value) noexcept
{
    try
    {
        auto next = std::make_shared<LastUsedSnapshot>();
        if (value) next->Value = *value;
        std::shared_ptr<const LastUsedSnapshot> retired;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            if (Current->Generation == UINT64_MAX) return false;
            next->Generation = Current->Generation + 1;
            retired = std::move(Current); Current = std::move(next);
        }
        return true;
    }
    catch (...) { return false; }
}
LastUsedSettings& LastUsed() { static LastUsedSettings values; return values; }
FavoriteSettings& Favorites() { static FavoriteSettings values; return values; }
FavoriteSnapshot SortedFavorites()
{
    auto snapshot = *Favorites().Read();
    auto& values = snapshot.Values;
    const auto name = [](const Favorite& row) {
        auto text = ZipTextToWide(row.Value.Name);
        std::wstring label;
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] != L'&') label += text[i];
            else if (i + 1 < text.size() && text[i + 1] == L'&') { label += L'&'; ++i; }
        }
        return label;
    };
    // Host collation is a presentation operation and never runs under the store lock.
    std::stable_sort(values.begin(), values.end(), [&](const Favorite& left, const Favorite& right) {
        const auto a = name(left), b = name(right);
        const auto order = SalamanderGeneral->StrICmp(a.c_str(), b.c_str());
        return order ? order < 0 : left.Identity < right.Identity;
    });
    return snapshot;
}
}
