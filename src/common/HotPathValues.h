// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The hot paths' key (Hot Paths\1..30) as CHotPathItems::Save writes it and Load reads it,
// toolkit-neutral, on an IRegistry: native's hot path items and the Qt frontend keep the same
// values. A slot's path is its stored expression (a '$' doubled, $(SalDir), $[VARIABLE]), never
// expanded here.

#include "IRegistry.h"
#include "HotPathState.h" // HotPathLiteralExpression
#include "ui/HotPathMenu.h" // HotPathsCount

#include <array>
#include <cstring>
#include <string>
#include <vector>

constexpr const wchar_t* SalConfigHotPathsKey = L"Hot Paths";

struct SalHotPathValue
{
    bool present = false; // the slot's key was there
    std::wstring name, path;
    DWORD visible = TRUE;
};

using SalHotPathValues = std::array<SalHotPathValue, HotPathsCount>;

// CHotPathItems::Load: the keys "0" to "30" ("0" the tenth of the old ten hot paths, "10" over it);
// in each the wide pair ("Name W", "Path W", either half enough: ShouldUseWidePair), else the
// legacy one ("Name" trimmed of spaces: CleanName; "Path" with its '$' doubled before configuration
// version 47), and Visible
inline void SalReadHotPaths(IRegistry& registry, HKEY key, DWORD configVersion, SalHotPathValues& out)
{
    for (int i = 0; i <= HotPathsCount; i++)
    {
        HKEY slot = NULL;
        if (!registry.OpenKeyReadWrite(key, std::to_wstring(i).c_str(), slot).success)
            continue;
        SalHotPathValue& value = out[static_cast<size_t>(i == 0 ? 9 : i - 1)];
        std::wstring name, path;
        registry.GetString(slot, L"Name", name);
        registry.GetString(slot, L"Path", path);
        const size_t first = name.find_first_not_of(L' ');
        name = first == std::wstring::npos ? std::wstring() : name.substr(first, name.find_last_not_of(L' ') - first + 1);
        if (!path.empty() && configVersion < 47)
            path = HotPathLiteralExpression(path);
        DWORD visible = TRUE;
        RegValueType type = RegValueType::None;
        std::vector<uint8_t> data;
        if (registry.GetValue(slot, L"Visible", type, data).success && type == RegValueType::DWord && data.size() <= sizeof(DWORD) &&
            !data.empty())
            memcpy(&visible, data.data(), data.size());
        std::wstring nameW, pathW;
        const bool gotName = registry.GetString(slot, L"Name W", nameW).success;
        const bool gotPath = registry.GetString(slot, L"Path W", pathW).success;
        value.present = true;
        value.name = gotName || gotPath ? nameW : name;
        value.path = gotName || gotPath ? pathW : path;
        value.visible = visible;
        registry.CloseKey(slot);
    }
}

// CHotPathItems::Save: the keys "1" to "30"; an empty visible slot's key removed, else the wide pair,
// the legacy values removed, Visible
inline void SalWriteHotPaths(IRegistry& registry, HKEY key, const SalHotPathValues& values)
{
    for (int i = 0; i < HotPathsCount; i++)
    {
        const std::wstring keyName = std::to_wstring(i + 1);
        const SalHotPathValue& value = values[static_cast<size_t>(i)];
        if (value.name.empty() && value.path.empty() && value.visible == TRUE)
        {
            registry.DeleteKeyRecursive(key, keyName.c_str());
            continue;
        }
        HKEY slot = NULL;
        if (!registry.CreateKey(key, keyName.c_str(), slot).success)
            continue;
        registry.SetString(slot, L"Name W", value.name.c_str());
        registry.SetString(slot, L"Path W", value.path.c_str());
        registry.DeleteValue(slot, L"Name");
        registry.DeleteValue(slot, L"Path");
        registry.SetDWord(slot, L"Visible", value.visible);
        registry.CloseKey(slot);
    }
}
