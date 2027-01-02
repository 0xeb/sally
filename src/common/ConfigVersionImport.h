// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConfigVersionConversions.h"
#include "MainConfigValues.h"
#include "ToolBarConfigValues.h"
#include "UserMenuItems.h"
#include "find/FindPreset.h"

#include <cstring>
#include <string>
#include <vector>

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
            int next = 1;
            while (registry.KeyExists(highlighting, std::to_wstring(next).c_str()))
                next++;
            HKEY item = NULL;
            if (registry.CreateKey(highlighting, std::to_wstring(next).c_str(), item).success)
            {
                const DWORD encrypted = 0x4000;
                const DWORD green = 19 | (143 << 8) | (13 << 16);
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
        if (!sally::config::versions::ReadsTopToolBar(version))
            registry.DeleteValue(configuration, L"Top ToolBar");
        std::wstring right;
        if (registry.GetString(configuration, L"Right ToolBar", right).success)
        {
            SalToolBarConfigValues bars;
            SalReadToolBars(registry, configuration, version, bars);
            if (bars.right != right)
                registry.SetString(configuration, L"Right ToolBar", bars.right.c_str());
        }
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
    if (version < 6)
        registry.DeleteKeyRecursive(root, L"Internal ZIP Packer");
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
    if (HKEY drives = NULL; registry.OpenKeyReadWrite(root, L"Drive Special Settings", drives).success)
    {
        DWORD simple = 0;
        if (registry.GetDWord(drives, L"Removable Simple Icons", simple).success &&
            sally::config::versions::DrvSpecRemovableSimple(version, simple != 0) != (simple != 0))
            registry.SetDWord(drives, L"Removable Simple Icons", 0);
        registry.CloseKey(drives);
    }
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
