// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "command_actions_resources.h"
#include "common/BuiltinLanguages.h"
#include "plugins/shared/spl_actions.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <exception>
#include <filesystem>
#include <map>

namespace sally::commands
{
namespace
{
struct ResourceModule
{
    HMODULE Value;
    ~ResourceModule() { if (Value) FreeLibrary(Value); }
};

struct LanguageChoice
{
    std::array<LANGID, 4> Preferred;
    std::array<bool, 4> Present{};
    std::vector<LANGID> All;
    std::exception_ptr Error;
    bool Any = false;
    LANGID Lowest = 0;
};

BOOL CALLBACK CollectLanguage(HMODULE, LPCWSTR, LPCWSTR, WORD language, LONG_PTR parameter)
{
    auto& choice = *reinterpret_cast<LanguageChoice*>(parameter);
    try
    {
        choice.All.push_back(language);
    }
    catch (...)
    {
        choice.Error = std::current_exception();
        return FALSE;
    }
    if (!choice.Any || language < choice.Lowest)
        choice.Lowest = language;
    choice.Any = true;
    for (std::size_t i = 0; i < choice.Preferred.size(); ++i)
        if (language == choice.Preferred[i])
            choice.Present[i] = true;
    return TRUE;
}

LanguageChoice Languages(HMODULE module, LPCWSTR type, LPCWSTR name, LANGID language)
{
    LanguageChoice choice{{language, static_cast<LANGID>(MAKELANGID(PRIMARYLANGID(language), SUBLANG_NEUTRAL)),
                           MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL)}};
    EnumResourceLanguagesW(module, type, name, CollectLanguage, reinterpret_cast<LONG_PTR>(&choice));
    if (choice.Error)
        std::rethrow_exception(choice.Error);
    std::sort(choice.All.begin(), choice.All.end());
    return choice;
}

struct ResourceBytes
{
    const void* Data = nullptr;
    std::size_t Size = 0;
};

ResourceBytes Bytes(HMODULE module, LPCWSTR type, LPCWSTR name, LANGID language)
{
    const auto resource = FindResourceExW(module, type, name, language);
    const auto loaded = resource ? LoadResource(module, resource) : nullptr;
    return {loaded ? LockResource(loaded) : nullptr, resource ? SizeofResource(module, resource) : 0};
}

bool ValidText(const std::wstring& text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const auto unit = static_cast<unsigned>(text[i]);
        if (unit == 0 || (unit >= 0xdc00 && unit <= 0xdfff))
            return false;
        if (unit >= 0xd800 && unit <= 0xdbff)
        {
            if (++i == text.size() || text[i] < 0xdc00 || text[i] > 0xdfff)
                return false;
        }
    }
    return true;
}

PluginResourceStatus Text(HMODULE module, std::uint32_t id, LANGID language, std::wstring& text, const ISalStringSource* catalog)
{
    if (catalog && catalog->FindString(id, text) && !text.empty())
        return ValidText(text) ? PluginResourceStatus::Loaded : PluginResourceStatus::InvalidString;
    if (!module)
        return PluginResourceStatus::MissingString;
    const auto name = MAKEINTRESOURCEW(id / 16 + 1);
    const auto type = MAKEINTRESOURCEW(6);
    const auto languages = Languages(module, type, name, language);
    std::vector<LANGID> candidates;
    for (std::size_t i = 0; i < languages.Preferred.size(); ++i)
        if (languages.Present[i] && std::find(candidates.begin(), candidates.end(), languages.Preferred[i]) == candidates.end())
            candidates.push_back(languages.Preferred[i]);
    for (const auto available : languages.All)
        if (std::find(candidates.begin(), candidates.end(), available) == candidates.end())
            candidates.push_back(available);
    for (const auto candidate : candidates)
    {
        const auto bytes = Bytes(module, type, name, candidate);
        if (!bytes.Data || bytes.Size % sizeof(wchar_t))
            return PluginResourceStatus::InvalidString;
        const auto units = static_cast<const wchar_t*>(bytes.Data);
        const auto count = bytes.Size / sizeof(wchar_t);
        std::size_t cursor = 0;
        std::wstring selected;
        for (unsigned index = 0; index < 16; ++index)
        {
            if (cursor == count)
                return PluginResourceStatus::InvalidString;
            const auto length = static_cast<unsigned>(units[cursor++]);
            if (length > count - cursor)
                return PluginResourceStatus::InvalidString;
            if (index == id % 16)
                selected.assign(units + cursor, length);
            cursor += length;
        }
        if (selected.empty())
            continue;
        if (!ValidText(selected))
            return PluginResourceStatus::InvalidString;
        text = std::move(selected);
        return PluginResourceStatus::Loaded;
    }
    return PluginResourceStatus::MissingString;
}
}

namespace
{
void CatalogPathsOf(const std::wstring& path, std::uint16_t language, std::filesystem::path& english, std::filesystem::path& translated)
{
    const auto directory = std::filesystem::path(path).parent_path() / L"lang";
    english = directory / L"english.json";
    translated.clear();
    const auto* builtin = sally::languages::FindByLangId(language);
    if (builtin && language != sally::languages::kEnglishLangId)
    {
        translated = directory / builtin->PersistedName;
        translated.replace_extension(L".json");
    }
}

PluginResourceResult ReadModule(const std::wstring& path, std::uint16_t language, PluginActionMetadata& result,
                                SalLanguageCatalogProvider catalogs, bool* declared, std::string* declaration,
                                std::map<std::uint32_t, std::wstring>* texts)
{
    ResourceModule module{LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)};
    if (!module.Value)
        return {PluginResourceStatus::FileError, PluginMetadataError::None, GetLastError()};
    const auto type = MAKEINTRESOURCEW(10);
    const auto name = SALLY_ACTIONS_RESOURCE_NAME_W;
    const auto languages = Languages(module.Value, type, name, language);
    if (!languages.Any)
    {
        if (declared)
            *declared = false;
        return {PluginResourceStatus::Missing};
    }
    auto resourceLanguage = languages.Present[3] ? languages.Preferred[3] : languages.Lowest;
    if (!languages.Present[3])
        for (std::size_t i = 0; i < 3; ++i)
            if (languages.Present[i])
            {
                resourceLanguage = languages.Preferred[i];
                break;
            }
    const auto bytes = Bytes(module.Value, type, name, resourceLanguage);
    const std::string_view bytesView(bytes.Data ? static_cast<const char*>(bytes.Data) : "", bytes.Data ? bytes.Size : 0);
    PluginActionMetadata metadata;
    const auto error = ParsePluginActionMetadata(bytesView, metadata);
    if (error != PluginMetadataError::None)
        return {PluginResourceStatus::InvalidMetadata, error};
    std::shared_ptr<const ISalStringSource> catalog;
    if (catalogs)
    {
        std::filesystem::path english, translated;
        CatalogPathsOf(path, language, english, translated);
        if (!translated.empty())
            catalog = catalogs(translated.c_str());
        if (!catalog)
            catalog = catalogs(english.c_str());
    }
    std::map<std::uint32_t, std::wstring> resolved;
    const auto status = ResolvePluginActionResourceText(module.Value, language, metadata, 0, catalog.get(), texts ? &resolved : nullptr);
    if (status != PluginResourceStatus::Loaded)
        return {status};
    if (declared)
        *declared = true;
    if (declaration)
        declaration->assign(bytesView.data(), bytesView.size());
    if (texts)
        *texts = std::move(resolved);
    result = std::move(metadata);
    return {PluginResourceStatus::Loaded};
}

}

PluginResourceResult ReadPluginActionResources(const std::wstring& path, std::uint16_t language, PluginActionMetadata& result,
                                               SalLanguageCatalogProvider catalogs)
{
    return ReadModule(path, language, result, catalogs, nullptr, nullptr, nullptr);
}

PluginResourceResult ReadPluginActionResourcesCapturing(const std::wstring& path, std::uint16_t language, PluginActionMetadata& result,
                                                        SalLanguageCatalogProvider catalogs, bool& declared, std::string& declaration,
                                                        std::map<std::uint32_t, std::wstring>& texts)
{
    declared = false;
    declaration.clear();
    texts.clear();
    return ReadModule(path, language, result, catalogs, &declared, &declaration, &texts);
}

void PluginActionCatalogPaths(const std::wstring& path, std::uint16_t language, std::filesystem::path& english,
                              std::filesystem::path& translated)
{
    CatalogPathsOf(path, language, english, translated);
}

PluginResourceStatus ResolvePluginActionResourceText(HMODULE module, std::uint16_t language,
                                                     PluginActionMetadata& metadata, std::size_t firstAction, const ISalStringSource* catalog,
                                                     std::map<std::uint32_t, std::wstring>* resolved)
{
    const auto keep = [resolved](std::uint32_t id, const std::wstring& text) {
        if (resolved)
            (*resolved)[id] = text;
    };
    if (firstAction > metadata.Actions.size())
        return PluginResourceStatus::InvalidMetadata;
    for (std::size_t index = firstAction; index < metadata.Actions.size(); ++index)
    {
        auto& row = metadata.Actions[index];
        auto& action = row.Definition;
        if (action.Label.empty())
        {
            const auto status = Text(module, action.LabelResource, language, action.Label, catalog);
            if (status != PluginResourceStatus::Loaded)
                return status;
            keep(action.LabelResource, action.Label);
        }
        if (action.Category.empty() && action.CategoryResource)
        {
            const auto status = Text(module, action.CategoryResource, language, action.Category, catalog);
            if (status != PluginResourceStatus::Loaded)
                return status;
            keep(action.CategoryResource, action.Category);
        }
        for (const auto alias : row.AliasResources)
        {
            std::wstring text;
            const auto status = Text(module, alias, language, text, catalog);
            if (status != PluginResourceStatus::Loaded)
                return status;
            keep(alias, text);
            action.Aliases.push_back(std::move(text));
        }
    }
    return PluginResourceStatus::Loaded;
}
}
