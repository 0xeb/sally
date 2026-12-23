// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "command_actions_resources.h"
#include "common/SalStringSource.h"

#include <cstdint>
#include <cwchar>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace sally::commands
{
struct PluginFileStamp
{
    std::uint64_t Size = 0;
    std::uint64_t WriteTime = 0;
    bool operator==(const PluginFileStamp& other) const { return Size == other.Size && WriteTime == other.WriteTime; }
    bool operator!=(const PluginFileStamp& other) const { return !(*this == other); }
};

struct PluginActionCacheEntry
{
    PluginFileStamp Module;
    PluginFileStamp EnglishCatalog;
    PluginFileStamp TranslatedCatalog;
    std::uint16_t Language = 0;
    bool Declared = false;
    std::string Declaration;
    std::map<std::uint32_t, std::wstring> Texts;

    bool Matches(const PluginActionCacheEntry& current) const
    {
        return Module == current.Module && EnglishCatalog == current.EnglishCatalog &&
               TranslatedCatalog == current.TranslatedCatalog && Language == current.Language && Module.Size != 0;
    }
};

class PluginActionCachedTexts final : public ISalStringSource
{
public:
    explicit PluginActionCachedTexts(const std::map<std::uint32_t, std::wstring>& texts) : texts_(texts) {}
    bool FindString(unsigned id, std::wstring& text) const override
    {
        const auto found = texts_.find(id);
        if (found == texts_.end())
        {
            text.clear();
            return false;
        }
        text = found->second;
        return true;
    }

private:
    const std::map<std::uint32_t, std::wstring>& texts_;
};

namespace plugin_action_cache_detail
{
inline void Field(std::wstring& out, std::wstring_view value)
{
    out += std::to_wstring(value.size());
    out += L':';
    out.append(value.data(), value.size());
}

inline bool ReadField(std::wstring_view& in, std::wstring_view& value)
{
    const auto colon = in.find(L':');
    if (colon == std::wstring_view::npos || colon == 0 || colon > 9)
        return false;
    std::uint64_t length = 0;
    for (std::size_t i = 0; i < colon; ++i)
    {
        if (in[i] < L'0' || in[i] > L'9')
            return false;
        length = length * 10 + static_cast<std::uint64_t>(in[i] - L'0');
    }
    if (length > in.size() - colon - 1)
        return false;
    value = in.substr(colon + 1, static_cast<std::size_t>(length));
    in.remove_prefix(colon + 1 + static_cast<std::size_t>(length));
    return true;
}

inline bool ReadNumber(std::wstring_view& in, std::uint64_t& number)
{
    std::wstring_view value;
    if (!ReadField(in, value) || value.empty() || value.size() > 20)
        return false;
    std::uint64_t result = 0;
    for (const wchar_t c : value)
    {
        if (c < L'0' || c > L'9')
            return false;
        const std::uint64_t digit = static_cast<std::uint64_t>(c - L'0');
        if (result > (UINT64_MAX - digit) / 10)
            return false;
        result = result * 10 + digit;
    }
    number = result;
    return true;
}
}

inline std::wstring SerializePluginActionCacheEntry(const PluginActionCacheEntry& entry)
{
    using plugin_action_cache_detail::Field;
    std::wstring out = L"sally-plugin-actions-1;";
    for (const std::uint64_t number : {entry.Module.Size, entry.Module.WriteTime, entry.EnglishCatalog.Size,
                                       entry.EnglishCatalog.WriteTime, entry.TranslatedCatalog.Size,
                                       entry.TranslatedCatalog.WriteTime, static_cast<std::uint64_t>(entry.Language),
                                       static_cast<std::uint64_t>(entry.Declared ? 1 : 0)})
        Field(out, std::to_wstring(number));
    std::wstring bytes;
    bytes.reserve(entry.Declaration.size());
    for (const char c : entry.Declaration)
        bytes += static_cast<wchar_t>(static_cast<unsigned char>(c));
    Field(out, bytes);
    Field(out, std::to_wstring(entry.Texts.size()));
    for (const auto& text : entry.Texts)
    {
        Field(out, std::to_wstring(text.first));
        Field(out, text.second);
    }
    return out;
}

inline std::optional<PluginActionCacheEntry> ParsePluginActionCacheEntry(std::wstring_view in)
{
    using namespace plugin_action_cache_detail;
    const std::wstring_view version = L"sally-plugin-actions-1;";
    if (in.substr(0, version.size()) != version)
        return std::nullopt;
    in.remove_prefix(version.size());
    std::uint64_t numbers[8] = {};
    for (auto& number : numbers)
        if (!ReadNumber(in, number))
            return std::nullopt;
    if (numbers[6] > 0xffff || numbers[7] > 1)
        return std::nullopt;
    PluginActionCacheEntry entry;
    entry.Module = {numbers[0], numbers[1]};
    entry.EnglishCatalog = {numbers[2], numbers[3]};
    entry.TranslatedCatalog = {numbers[4], numbers[5]};
    entry.Language = static_cast<std::uint16_t>(numbers[6]);
    entry.Declared = numbers[7] == 1;
    std::wstring_view bytes;
    if (!ReadField(in, bytes))
        return std::nullopt;
    entry.Declaration.reserve(bytes.size());
    for (const wchar_t c : bytes)
    {
        if (static_cast<unsigned>(c) > 0xff)
            return std::nullopt;
        entry.Declaration += static_cast<char>(static_cast<unsigned char>(c));
    }
    std::uint64_t count = 0;
    if (!ReadNumber(in, count) || count > 100000)
        return std::nullopt;
    for (std::uint64_t i = 0; i < count; ++i)
    {
        std::uint64_t id = 0;
        std::wstring_view text;
        if (!ReadNumber(in, id) || id > UINT32_MAX || !ReadField(in, text) ||
            !entry.Texts.emplace(static_cast<std::uint32_t>(id), std::wstring(text)).second)
            return std::nullopt;
    }
    if (!in.empty())
        return std::nullopt;
    return entry;
}
enum class PluginResourceReadMode
{
    ReadOnMiss, CacheOnly
};
PluginResourceResult ReadPluginActionResourcesCached(const std::wstring& path, std::uint16_t language, PluginActionMetadata& result,
                                                     SalLanguageCatalogProvider catalogs, PluginResourceReadMode mode,
                                                     bool* deferred = nullptr);

void PrunePluginActionCache();
}
