// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Copy/Move options saved as defaults (CopyMoveOptions: Configuration\Copy Move Options\1) as
// CCriteriaData::Save writes them and Load reads them, toolkit-neutral, on an IRegistry: native's
// CCriteriaData and the Qt frontend's PaneCopyOptions keep the same values.

#include "IRegistry.h"
#include "PaneCopyOptions.h"

#include <cstring>
#include <optional>
#include <string>
#include <vector>

constexpr const wchar_t* SalConfigCopyMoveOptionsKey = L"Copy Move Options"; // under Configuration

namespace sal_copy_options_detail
{
inline bool ReadDWord(IRegistry& registry, HKEY key, const wchar_t* name, DWORD& value)
{
    RegValueType type = RegValueType::None;
    std::vector<uint8_t> data;
    if (!registry.GetValue(key, name, type, data).success || type != RegValueType::DWord || data.size() > sizeof(DWORD))
        return false;
    DWORD read = value;
    if (!data.empty())
        memcpy(&read, data.data(), data.size());
    value = read;
    return true;
}

inline void ReadFlag(IRegistry& registry, HKEY key, const wchar_t* name, bool& flag)
{
    DWORD value = flag ? 1 : 0;
    if (ReadDWord(registry, key, name, value))
        flag = value != 0;
}

// ClearKey: every subkey (emptied first) and every value removed
inline bool ClearKey(IRegistry& registry, HKEY key)
{
    std::vector<std::wstring> subKeys;
    if (!registry.EnumSubKeys(key, subKeys).success)
        return false;
    for (const std::wstring& name : subKeys)
    {
        HKEY subKey = NULL;
        if (!registry.OpenKeyReadWrite(key, name.c_str(), subKey).success)
            return false;
        const bool cleared = ClearKey(registry, subKey);
        registry.CloseKey(subKey);
        if (!cleared || !registry.DeleteKey(key, name.c_str()).success)
            return false;
    }
    std::vector<std::wstring> values;
    if (!registry.EnumValues(key, values).success)
        return false;
    for (const std::wstring& name : values)
        if (!registry.DeleteValue(key, name.c_str()).success)
            return false;
    return true;
}
}

// CCriteriaData::Save: only the values that differ from the defaults (the key cleared before), then
// the Advanced Options' (CFilterCriteria::Save)
inline void SalWriteCopyOptions(IRegistry& registry, HKEY key, const PaneCopyOptions& options)
{
    const PaneCopyOptions def;
    auto flag = [&](const wchar_t* name, bool value, bool defValue) {
        if (value != defValue)
            registry.SetDWord(key, name, value ? 1 : 0);
    };
    flag(L"Overwrite Older", options.overwriteOlder, def.overwriteOlder);
    flag(L"Start On Idle", options.startOnIdle, def.startOnIdle);
    flag(L"Copy Security", options.copySecurity, def.copySecurity);
    flag(L"Copy Attributes", options.copyAttrs, def.copyAttrs);
    flag(L"Preserve Dir Time", options.preserveDirTime, def.preserveDirTime);
    flag(L"Ignore ADS", options.ignoreADS, def.ignoreADS);
    flag(L"Skip Empty Dirs", options.skipEmptyDirs, def.skipEmptyDirs);
    flag(L"Use Name Masks", options.useMasks, def.useMasks);
    if (options.masks != def.masks)
        registry.SetString(key, L"Name Masks", options.masks.c_str());
    flag(L"Use Speed Limit", options.useSpeedLimit, def.useSpeedLimit);
    if (options.speedLimit != def.speedLimit)
        registry.SetDWord(key, L"Speed Limit", options.speedLimit);
    flag(L"Use Advanced", options.useAdvanced, def.useAdvanced);
    options.criteria.SaveTo(registry, key);
}

// CCriteriaData::Load: a missing Name Masks leaves the constructor's "*.*" intact.
inline void SalReadCopyOptions(IRegistry& registry, HKEY key, PaneCopyOptions& options)
{
    using namespace sal_copy_options_detail;
    ReadFlag(registry, key, L"Overwrite Older", options.overwriteOlder);
    ReadFlag(registry, key, L"Start On Idle", options.startOnIdle);
    ReadFlag(registry, key, L"Copy Security", options.copySecurity);
    ReadFlag(registry, key, L"Copy Attributes", options.copyAttrs);
    ReadFlag(registry, key, L"Preserve Dir Time", options.preserveDirTime);
    ReadFlag(registry, key, L"Ignore ADS", options.ignoreADS);
    ReadFlag(registry, key, L"Skip Empty Dirs", options.skipEmptyDirs);
    ReadFlag(registry, key, L"Use Name Masks", options.useMasks);
    std::wstring masks;
    if (registry.GetString(key, L"Name Masks", masks).success)
        options.masks = masks;
    ReadFlag(registry, key, L"Use Speed Limit", options.useSpeedLimit);
    ReadDWord(registry, key, L"Speed Limit", options.speedLimit);
    ReadFlag(registry, key, L"Use Advanced", options.useAdvanced);
    options.criteria.LoadFrom(registry, key);
}

// CCopyMoveOptions::Save over 'key' (Configuration\Copy Move Options): cleared, then the one item
// (the defaults saved) under "1", or none
inline void SalWriteCopyMoveDefaults(IRegistry& registry, HKEY key, const PaneCopyOptions* item)
{
    sal_copy_options_detail::ClearKey(registry, key);
    if (item == nullptr)
        return;
    HKEY subKey = NULL;
    if (!registry.CreateKey(key, L"1", subKey).success)
        return;
    SalWriteCopyOptions(registry, subKey, *item);
    registry.CloseKey(subKey);
}

// CCopyMoveOptions::Load: the first item (only it is read), over the defaults
inline std::optional<PaneCopyOptions> SalReadCopyMoveDefaults(IRegistry& registry, HKEY key)
{
    HKEY subKey = NULL;
    if (!registry.OpenKeyReadWrite(key, L"1", subKey).success)
        return std::nullopt;
    PaneCopyOptions item;
    SalReadCopyOptions(registry, subKey, item);
    registry.CloseKey(subKey);
    return item;
}
