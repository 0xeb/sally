// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "command_actions_resource_cache.h"
#include "common/IRegistry.h"

#include <cwctype>
#include <filesystem>
#include <system_error>
#include <vector>

namespace sally::commands
{
namespace
{
constexpr const wchar_t* kCacheKey = L"Software\\Sally\\Plugin Action Cache";

PluginFileStamp Stamp(const std::filesystem::path& file)
{
    std::error_code error;
    if (file.empty() || !std::filesystem::is_regular_file(file, error))
        return {};
    const auto size = std::filesystem::file_size(file, error);
    if (error)
        return {};
    const auto time = std::filesystem::last_write_time(file, error);
    if (error)
        return {};
    return {static_cast<std::uint64_t>(size), static_cast<std::uint64_t>(time.time_since_epoch().count())};
}

std::wstring ValueName(const std::wstring& path)
{
    std::wstring name = path;
    for (auto& c : name)
        c = static_cast<wchar_t>(std::towlower(c));
    return name;
}

std::optional<PluginActionCacheEntry> LoadEntry(const std::wstring& path)
{
    if (!gRegistry)
        return std::nullopt;
    HKEY key = nullptr;
    if (!gRegistry->OpenKeyRead(HKEY_CURRENT_USER, kCacheKey, key).success)
        return std::nullopt;
    std::wstring text;
    const bool read = gRegistry->GetString(key, ValueName(path).c_str(), text).success;
    gRegistry->CloseKey(key);
    if (!read)
        return std::nullopt;
    return ParsePluginActionCacheEntry(text);
}

void StoreEntry(const std::wstring& path, const PluginActionCacheEntry& entry)
{
    if (!gRegistry)
        return;
    HKEY key = nullptr;
    if (!gRegistry->CreateKey(HKEY_CURRENT_USER, kCacheKey, key).success)
        return;
    gRegistry->SetString(key, ValueName(path).c_str(), SerializePluginActionCacheEntry(entry).c_str());
    gRegistry->CloseKey(key);
}
}

PluginResourceResult ReadPluginActionResourcesCached(const std::wstring& path, std::uint16_t language, PluginActionMetadata& result,
                                                     SalLanguageCatalogProvider catalogs, PluginResourceReadMode mode, bool* deferred)
{
    if (deferred)
        *deferred = false;
    PluginActionCacheEntry current;
    current.Module = Stamp(path);
    current.Language = language;
    if (catalogs)
    {
        std::filesystem::path english, translated;
        PluginActionCatalogPaths(path, language, english, translated);
        current.EnglishCatalog = Stamp(english);
        current.TranslatedCatalog = Stamp(translated);
    }
    if (current.Module.Size == 0)
        return ReadPluginActionResources(path, language, result, catalogs);
    if (const auto kept = LoadEntry(path); kept && kept->Matches(current))
    {
        if (!kept->Declared)
            return {PluginResourceStatus::Missing};
        PluginActionMetadata metadata;
        if (ParsePluginActionMetadata(kept->Declaration, metadata) == PluginMetadataError::None)
        {
            const PluginActionCachedTexts texts(kept->Texts);
            if (ResolvePluginActionResourceText(nullptr, language, metadata, 0, &texts) == PluginResourceStatus::Loaded)
            {
                result = std::move(metadata);
                return {PluginResourceStatus::Loaded};
            }
        }
    }
    if (mode == PluginResourceReadMode::CacheOnly)
    {
        if (deferred)
            *deferred = true;
        return {PluginResourceStatus::Missing};
    }
    const auto read = ReadPluginActionResourcesCapturing(path, language, result, catalogs, current.Declared, current.Declaration, current.Texts);
    if (read.Status == PluginResourceStatus::Loaded || read.Status == PluginResourceStatus::Missing)
        StoreEntry(path, current);
    return read;
}

void PrunePluginActionCache()
{
    if (!gRegistry)
        return;
    HKEY key = nullptr;
    if (!gRegistry->OpenKeyReadWrite(HKEY_CURRENT_USER, kCacheKey, key).success)
        return;
    std::vector<std::wstring> names;
    if (gRegistry->EnumValues(key, names).success)
        for (const auto& name : names)
        {
            std::error_code error;
            const auto status = std::filesystem::status(std::filesystem::path(name), error);
            if (status.type() == std::filesystem::file_type::not_found)
                gRegistry->DeleteValue(key, name.c_str());
        }
    gRegistry->CloseKey(key);
}
}
