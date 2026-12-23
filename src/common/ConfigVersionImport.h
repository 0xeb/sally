// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// An older version's configuration, copied under the current root, converted in the store by the shared rules
// (ConfigVersionConversions) as native's LoadConfig converts it in memory - so values a frontend never reads are
// converted too. 'root' is the copied root, 'version' its stored version (Version\Configuration).

#include "ConfigVersionConversions.h"
#include "MainConfigValues.h"
#include "ToolBarConfigValues.h"
#include "UserMenuItems.h"
#include "find/FindPreset.h"

#include <cstring>
#include <string>
#include <vector>

// LoadLegacyHistory's read of a history value (ReadConfigurationString, sally_strings_waitwindow.cpp:2157-2180): a
// REG_SZ of whole characters ended by its zero; a REG_EXPAND_SZ or an unterminated value is refused
inline bool SalReadLegacyHistoryString(IRegistry& registry, HKEY key, const wchar_t* name, std::wstring& text)
{
    RegValueType type = RegValueType::None;
    std::vector<uint8_t> data;
    if (!registry.GetValue(key, name, type, data).success || type != RegValueType::String ||
        data.size() < sizeof(wchar_t) || data.size() % sizeof(wchar_t) != 0)
        return false;
    std::wstring candidate(data.size() / sizeof(wchar_t), L'\0');
    std::memcpy(candidate.data(), data.data(), data.size());
    const size_t end = candidate.find(L'\0');
    if (end == std::wstring::npos)
        return false;
    candidate.resize(end);
    text.swap(candidate);
    return true;
}

inline bool SalConvertImportedConfiguration(IRegistry& registry, HKEY root, unsigned version)
{
    HKEY colors = NULL;
    if (registry.OpenKeyReadWrite(root, L"Colors", colors).success)
    {
        DWORD scheme = 0;
        if (registry.GetDWord(colors, L"Color Scheme", scheme).success)
        {
            const DWORD converted = static_cast<DWORD>(sally::config::versions::ColorScheme(version, static_cast<int>(scheme)));
            if (converted != scheme)
                registry.SetDWord(colors, L"Color Scheme", converted);
        }
        HKEY highlighting = NULL;
        if (sally::config::versions::AddsEncryptedHighlighting(version) &&
            registry.OpenKeyReadWrite(colors, L"Panel Items Hilighting", highlighting).success)
        {
            // after the stored items "1", "2", ...: masks *.*, the encrypted attribute, Windows XP's green
            int next = 1;
            while (registry.KeyExists(highlighting, std::to_wstring(next).c_str()))
                next++;
            HKEY item = NULL;
            if (registry.CreateKey(highlighting, std::to_wstring(next).c_str(), item).success)
            {
                const DWORD encrypted = 0x4000; // FILE_ATTRIBUTE_ENCRYPTED
                const DWORD green = 19 | (143 << 8) | (13 << 16); // RGBF(19, 143, 13, 0)
                registry.SetString(item, L"Masks", L"*.*");
                registry.SetDWord(item, L"Attributes", encrypted);
                registry.SetDWord(item, L"Valid Attributes", encrypted);
                registry.SetDWord(item, L"Item Fg Normal", green);
                registry.SetDWord(item, L"Item Fg Focused", green);
                registry.CloseKey(item);
            }
            registry.CloseKey(highlighting);
        }
        registry.CloseKey(colors);
    }
    HKEY configuration = nullptr;
    const auto opened = registry.OpenKeyReadWrite(root, SalConfigConfigurationKey, configuration);
    if (!opened.success && !opened.notFound())
        return false;
    if (opened.success)
    {
        if (version <= 13)
        {
            std::vector<sally::find::FindPreset> items;
            if (!sally::find::ReadPresets(registry, configuration, version, items).success ||
                (!items.empty() && !sally::find::WritePresets(registry, configuration, items).success))
            {
                registry.CloseKey(configuration);
                return false;
            }
        }
        DWORD grep = 0;
        if (registry.GetDWord(configuration, L"Show Errors In Find Files", grep).success &&
            !sally::config::versions::ShowGrepErrors(version, grep != 0) && grep != 0)
            registry.SetDWord(configuration, L"Show Errors In Find Files", 0);
        if (!sally::config::versions::ReadsTopToolBar(version)) // older ones get the new toolbar
            registry.DeleteValue(configuration, L"Top ToolBar");
        // the right toolbar's old buttons, by the shared reader's conversion
        std::wstring right;
        if (registry.GetString(configuration, L"Right ToolBar", right).success)
        {
            SalToolBarConfigValues bars;
            SalReadToolBars(registry, configuration, version, bars);
            if (bars.right != right)
                registry.SetString(configuration, L"Right ToolBar", bars.right.c_str());
        }
        // the user menu bar: the items that load, counted by the shared reader (LoadConfig's loop stops at the first
        // item missing its name, command or shell flags, main_window_config_persistence.cpp:3076-3083, 3202-3205)
        int items = 0;
        if (HKEY userMenu = NULL; registry.OpenKeyReadWrite(root, SalConfigUserMenuKey, userMenu).success)
        {
            items = static_cast<int>(SalReadUserMenu(registry, userMenu, static_cast<DWORD>(version)).size());
            registry.CloseKey(userMenu);
        }
        DWORD shown = 0;
        const bool stored = registry.GetDWord(configuration, L"Show User Menu ToolBar", shown).success && shown != 0;
        if (sally::config::versions::UserMenuToolBarVisible(version, stored, items) != stored)
            registry.SetDWord(configuration, L"Show User Menu ToolBar", 1);
        registry.CloseKey(configuration);
    }
    if (version < 6) // the internal ZIP packer's key, retired
        registry.DeleteKeyRecursive(root, L"Internal ZIP Packer");
    // the viewer's text-mode masks
    if (HKEY viewer = NULL; registry.OpenKeyReadWrite(root, L"Viewer", viewer).success)
    {
        std::wstring masks;
        if (registry.GetString(viewer, L"Text Masks", masks).success)
        {
            const std::wstring converted = sally::config::versions::TextModeMasks(version, masks);
            if (converted != masks)
                registry.SetString(viewer, L"Text Masks", converted.c_str());
        }
        registry.CloseKey(viewer);
    }
    // removable drives' simple icons
    if (HKEY drives = NULL; registry.OpenKeyReadWrite(root, L"Drive Special Settings", drives).success)
    {
        DWORD simple = 0;
        if (registry.GetDWord(drives, L"Removable Simple Icons", simple).success &&
            sally::config::versions::DrvSpecRemovableSimple(version, simple != 0) != (simple != 0))
            registry.SetDWord(drives, L"Removable Simple Icons", 0);
        registry.CloseKey(drives);
    }
    // below 22 a panel without a "Filter" value takes its filter from "Filter History\\1" (native's fallback,
    // with the inverse rule below 14), written here as its "Filter" value
    for (const wchar_t* panel : {L"Left Panel", L"Right Panel"})
    {
        HKEY key = NULL;
        if (version >= 22 || !registry.OpenKeyReadWrite(root, panel, key).success)
            continue;
        std::wstring filter;
        HKEY history = NULL;
        if (!registry.GetString(key, L"Filter", filter).success &&
            registry.OpenKeyReadWrite(key, L"Filter History", history).success)
        {
            std::wstring first;
            if (SalReadLegacyHistoryString(registry, history, L"1", first))
            {
                DWORD enabled = 0, inverse = 0;
                registry.GetDWord(key, L"Enable Filter", enabled);
                if (enabled != 0 && version < 14)
                    registry.GetDWord(key, L"Inverse Filter", inverse);
                registry.SetString(key, L"Filter", sally::config::versions::PanelFilter(version, enabled != 0, inverse != 0, first).c_str());
            }
            registry.CloseKey(history);
        }
        registry.CloseKey(key);
    }
    return true;
}
