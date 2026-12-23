// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../FilterCriteria.h"
#include "../commands/SavedFindActions.h"
#include "../configuration/CheckedRegistryWriter.h"

namespace sally::find
{
    template <class Filter>
    struct BasicFindPreset
    {
        std::wstring ItemName;
        Filter Criteria;
        int SubDirectories = 1, WholeWords = 0, CaseSensitive = 0, HexMode = 0;
        int RegularExpresions = 0, FileTypeMode = 0;
        BOOL AutoLoad = FALSE;
        std::wstring NamedText;
        std::wstring LookInText;
        std::wstring GrepText;

        commands::SavedFindDefinition ActionDefinition() const
        {
            commands::SavedFindDefinition value{NamedText, LookInText, GrepText, {}};
            value.Values = {SubDirectories != 0, WholeWords != 0, CaseSensitive != 0, HexMode != 0,
                            RegularExpresions != 0, static_cast<std::uint64_t>(FileTypeMode), AutoLoad != 0};
            const auto criteria = Criteria.PersistentValues();
            value.Values.insert(value.Values.end(), criteria.begin(), criteria.end());
            return value;
        }

        std::wstring DefaultName(const std::wstring& in) const
        {
            return L"\"" + NamedText + L"\" " + in + L" \"" + LookInText + L"\"";
        }

        // A cleared numbered subkey; the spelling of RegularExpresions is part of the file format.
        RegistryResult SaveTo(IRegistry& registry, HKEY key) const
        {
            configuration::CheckedRegistryWriter out(registry);
            const auto text = [&](const wchar_t* name, const std::wstring& field)
            {
                if (!field.empty())
                    out.SetString(key, name, field.c_str());
            };
            text(L"ItemName", ItemName);
            text(L"Named", NamedText);
            text(L"LookIn", LookInText);
            text(L"Grep", GrepText);
            if (!SubDirectories)
                out.SetDWord(key, L"SubDirectories", 0);
            if (WholeWords)
                out.SetDWord(key, L"WholeWords", WholeWords);
            if (CaseSensitive)
                out.SetDWord(key, L"CaseSensitive", CaseSensitive);
            if (HexMode)
                out.SetDWord(key, L"HexMode", HexMode);
            if (RegularExpresions)
                out.SetDWord(key, L"RegularExpresions", RegularExpresions);
            if (FileTypeMode)
                out.SetDWord(key, L"FileTypeMode", FileTypeMode);
            if (AutoLoad)
                out.SetDWord(key, L"AutoLoad", AutoLoad);
            Criteria.SaveTo(out, key);
            return out.Result();
        }

        RegistryResult LoadFrom(IRegistry& registry, HKEY key, unsigned version)
        {
            auto status = RegistryResult::Ok();
            const auto optional = [&](RegistryResult result)
            {
                if (!result.success && !result.notFound() && status.success)
                    status = result;
                return result.success;
            };
            auto number = [&](const wchar_t* name, int fallback = 0)
            {
                DWORD value = 0;
                return optional(registry.GetDWord(key, name, value)) ? static_cast<int>(value) : fallback;
            };
            auto text = [&](const wchar_t* name, const wchar_t* migration)
            {
                std::wstring value;
                if (!optional(registry.GetString(key, migration, value)) || value.empty())
                    optional(registry.GetString(key, name, value));
                return value;
            };
            optional(registry.GetString(key, L"ItemName", ItemName));
            NamedText = text(L"Named", L"NamedTextW");
            LookInText = text(L"LookIn", L"LookInW");
            GrepText = text(L"Grep", L"GrepTextW");
            SubDirectories = number(L"SubDirectories", 1);
            WholeWords = number(L"WholeWords");
            CaseSensitive = number(L"CaseSensitive");
            HexMode = number(L"HexMode");
            RegularExpresions = number(L"RegularExpresions");
            FileTypeMode = number(L"FileTypeMode");
            if (FileTypeMode < 0 || FileTypeMode > 2)
                FileTypeMode = 0;
            AutoLoad = number(L"AutoLoad");
            if (version <= 13 && number(L"ExcludeMask"))
                NamedText.insert(NamedText.begin(), L'|');
            if (!status.success)
                return status;
            return version <= 13 ? Criteria.LoadLegacy(registry, key) : Criteria.LoadFrom(registry, key);
        }
    };
    using FindPreset = BasicFindPreset<SalFilterCriteria>;

    inline RegistryResult ReadPresets(IRegistry& store, HKEY config, unsigned version, std::vector<FindPreset>& out)
    {
        HKEY presets = nullptr;
        auto status = store.OpenKeyRead(config, L"Find Options", presets);
        if (!status.success)
            return status.notFound() ? RegistryResult::Ok() : status;
        std::vector<FindPreset> items;
        for (size_t i = 1;; ++i)
        {
            HKEY key = nullptr;
            status = store.OpenKeyRead(presets, std::to_wstring(i).c_str(), key);
            if (!status.success)
                break;
            status = items.emplace_back().LoadFrom(store, key, version);
            store.CloseKey(key);
            if (!status.success)
                break;
        }
        store.CloseKey(presets);
        if (!status.notFound())
            return status;
        out = std::move(items);
        return RegistryResult::Ok();
    }

    inline RegistryResult WritePresets(IRegistry& store, HKEY config, const std::vector<FindPreset>& items)
    {
        configuration::CheckedRegistryWriter registry(store);
        registry.DeleteKeyRecursive(config, L"Find Options");
        HKEY presets = nullptr;
        if (!registry.Result().success || !registry.CreateKey(config, L"Find Options", presets).success)
            return registry.Result();
        for (size_t i = 0; i < items.size(); ++i)
        {
            HKEY key = nullptr;
            if (!registry.CreateKey(presets, std::to_wstring(i + 1).c_str(), key).success)
                break;
            const auto result = items[i].SaveTo(registry, key);
            registry.CloseKey(key);
            if (!result.success)
                break;
        }
        registry.CloseKey(presets);
        return registry.Result();
    }

    // Direct registry saves are not transactional. Keep the original numbered records,
    // including any legacy fields, until the entire replacement has been written.
    inline RegistryResult ReplacePresets(IRegistry& store, HKEY config, const std::vector<FindPreset>& items,
                                         const std::function<RegistryResult()>& stamp = {})
    {
        constexpr auto backup = L"Find Options.backup.63A7CD13";
        HKEY previous = nullptr;
        auto status = store.OpenKeyRead(config, L"Find Options", previous);
        if (!status.success)
        {
            if (!status.notFound())
                return status;
            status = WritePresets(store, config, items);
            if (status.success && stamp)
                status = stamp();
            if (!status.success)
                store.DeleteKeyRecursive(config, L"Find Options");
            return status;
        }
        store.CloseKey(previous);
        HKEY saved = nullptr;
        status = store.CreateKeyExclusive(config, backup, saved);
        if (!status.success)
            return status;
        status = store.CopyTree(config, L"Find Options", saved);
        store.CloseKey(saved);
        if (status.success)
        {
            status = WritePresets(store, config, items);
            if (status.success && stamp)
                status = stamp();
            if (!status.success)
            {
                const auto removed = store.DeleteKeyRecursive(config, L"Find Options");
                if (!removed.success && !removed.notFound())
                    return status;
                HKEY restored = nullptr;
                if (!store.CreateKey(config, L"Find Options", restored).success)
                    return status;
                const auto copied = store.CopyTree(config, backup, restored);
                store.CloseKey(restored);
                if (!copied.success)
                    return status;
            }
        }
        const auto cleanup = store.DeleteKeyRecursive(config, backup);
        return status.success ? cleanup : status;
    }
} // namespace sally::find
