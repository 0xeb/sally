// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IRegistry.h"
#include "configuration/RegistryWriteBatch.h"

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <optional>
#include <string>
#include <vector>

constexpr DWORD SalCurrentConfigVersion = 107;

constexpr const wchar_t* SalConfigLeftPanelKey = L"Left Panel";
constexpr const wchar_t* SalConfigRightPanelKey = L"Right Panel";
constexpr const wchar_t* SalConfigWindowKey = L"Window";
constexpr const wchar_t* SalConfigVersionKey = L"Version";
constexpr const wchar_t* SalConfigVersionValue = L"Configuration";
constexpr const wchar_t* SalConfigConfigurationKey = L"Configuration";
constexpr const wchar_t* SalConfigRightPanelFocused = L"Right Panel Focused";
constexpr const wchar_t* SalConfigSaveOnExit = L"Save Configuration On Exit";
constexpr const wchar_t* SalConfigSaveHistory = L"Save History";

namespace sal_config_detail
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

inline std::optional<DWORD> ReadDWord(IRegistry& registry, HKEY key, const wchar_t* name)
{
    DWORD value = 0;
    if (!ReadDWord(registry, key, name, value))
        return std::nullopt;
    return value;
}

inline std::optional<double> ReadSplit(IRegistry& registry, HKEY key, const wchar_t* name)
{
    std::wstring text;
    if (!registry.GetString(key, name, text).success || text.size() > 18)
        return std::nullopt;
    wchar_t* end = nullptr;
    const double percent = std::wcstod(text.c_str(), &end);
    if (end == text.c_str())
        return std::nullopt;
    double split = percent / 100;
    if (split < 0)
        split = 0;
    if (split > 1)
        split = 1;
    return split;
}

inline std::wstring SplitText(double split)
{
    wchar_t buf[20];
    swprintf(buf, sizeof(buf) / sizeof(buf[0]), L"%.1lf", split * 100);
    return buf;
}
}

struct SalPanelConfigValues
{
    std::wstring path;
    std::optional<DWORD> headerLine, viewTemplate, sortType, reverseSort, directoryLine, statusLine, filterEnabled;
    std::optional<std::wstring> filter;
};

inline bool SalReadPanelConfig(IRegistry& registry, HKEY root, const wchar_t* keyName, DWORD configVersion,
                               SalPanelConfigValues& out)
{
    using namespace sal_config_detail;
    HKEY key = NULL;
    if (!registry.OpenKeyReadWrite(root, keyName, key).success)
        return false;
    const bool loaded = registry.GetString(key, L"Path", out.path).success;
    if (loaded)
    {
        out.headerLine = ReadDWord(registry, key, L"Header Line");
        out.viewTemplate = ReadDWord(registry, key, L"View Type");
        if (out.viewTemplate && configVersion < 13 && *out.viewTemplate == 0)
            out.viewTemplate = 2;
        out.reverseSort = ReadDWord(registry, key, L"Reverse Sort");
        out.sortType = ReadDWord(registry, key, L"Sort Type");
        if (out.sortType && *out.sortType > 4)
            out.sortType = 0;
        out.directoryLine = ReadDWord(registry, key, L"Directory Line");
        out.statusLine = ReadDWord(registry, key, L"Status Line");
        out.filterEnabled = ReadDWord(registry, key, L"Enable Filter");
        std::wstring filter;
        if (registry.GetString(key, L"Filter", filter).success)
            out.filter = filter;
    }
    registry.CloseKey(key);
    return loaded;
}

inline RegistryResult SalWritePanelConfig(IRegistry& registry, HKEY root, const wchar_t* keyName, const SalPanelConfigValues& in)
{
    sally::configuration::RegistryWriteBatch writes;
    HKEY key = NULL;
    if (!writes.Add(registry.CreateKey(root, keyName, key)))
        return writes.result;
    auto dword = [&](const wchar_t* name, const std::optional<DWORD>& value) {
        if (value)
            writes.Add(registry.SetDWord(key, name, *value));
    };
    dword(L"Header Line", in.headerLine);
    writes.Add(registry.SetString(key, L"Path", in.path.c_str()));
    dword(L"View Type", in.viewTemplate);
    dword(L"Sort Type", in.sortType);
    dword(L"Reverse Sort", in.reverseSort);
    dword(L"Directory Line", in.directoryLine);
    dword(L"Status Line", in.statusLine);
    dword(L"Enable Filter", in.filterEnabled);
    if (in.filter)
        writes.Add(registry.SetString(key, L"Filter", in.filter->c_str()));
    registry.CloseKey(key);
    return writes.result;
}

struct SalConfigRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

struct SalWindowConfigValues
{
    SalConfigRect normal;
    DWORD show = 1;
    std::optional<double> split, beforeZoomSplit;
};

inline bool SalReadWindowConfig(IRegistry& registry, HKEY root, SalWindowConfigValues& out)
{
    using namespace sal_config_detail;
    HKEY key = NULL;
    if (!registry.OpenKeyReadWrite(root, SalConfigWindowKey, key).success)
        return false;
    DWORD left = 0, right = 0, top = 0, bottom = 0, show = 0;
    const bool placed = ReadDWord(registry, key, L"Left", left) && ReadDWord(registry, key, L"Right", right) &&
                        ReadDWord(registry, key, L"Top", top) && ReadDWord(registry, key, L"Bottom", bottom) &&
                        ReadDWord(registry, key, L"Show", show);
    if (placed)
    {
        out.normal.left = static_cast<int>(left);
        out.normal.right = static_cast<int>(right);
        out.normal.top = static_cast<int>(top);
        out.normal.bottom = static_cast<int>(bottom);
        out.show = show;
        out.split = ReadSplit(registry, key, L"Split Position");
        out.beforeZoomSplit = ReadSplit(registry, key, L"Before Zoom Split Position");
    }
    registry.CloseKey(key);
    return placed;
}

inline RegistryResult SalWriteWindowConfig(IRegistry& registry, HKEY root, const SalWindowConfigValues& in, double split,
                                           double beforeZoomSplit)
{
    sally::configuration::RegistryWriteBatch writes;
    HKEY key = NULL;
    if (!writes.Add(registry.CreateKey(root, SalConfigWindowKey, key)))
        return writes.result;
    writes.Add(registry.SetDWord(key, L"Left", static_cast<DWORD>(in.normal.left)));
    writes.Add(registry.SetDWord(key, L"Right", static_cast<DWORD>(in.normal.right)));
    writes.Add(registry.SetDWord(key, L"Top", static_cast<DWORD>(in.normal.top)));
    writes.Add(registry.SetDWord(key, L"Bottom", static_cast<DWORD>(in.normal.bottom)));
    writes.Add(registry.SetDWord(key, L"Show", in.show));
    writes.Add(registry.SetString(key, L"Split Position", sal_config_detail::SplitText(split).c_str()));
    writes.Add(registry.SetString(key, L"Before Zoom Split Position", sal_config_detail::SplitText(beforeZoomSplit).c_str()));
    registry.CloseKey(key);
    return writes.result;
}

inline std::optional<DWORD> SalReadConfigurationDWord(IRegistry& registry, HKEY root, const wchar_t* name)
{
    HKEY key = NULL;
    if (!registry.OpenKeyReadWrite(root, SalConfigConfigurationKey, key).success)
        return std::nullopt;
    std::optional<DWORD> value = sal_config_detail::ReadDWord(registry, key, name);
    registry.CloseKey(key);
    return value;
}

inline bool SalWriteConfigurationDWord(IRegistry& registry, HKEY root, const wchar_t* name, DWORD value)
{
    HKEY key = NULL;
    if (!registry.CreateKey(root, SalConfigConfigurationKey, key).success)
        return false;
    registry.SetDWord(key, name, value);
    registry.CloseKey(key);
    return true;
}

inline RegistryResult SalReadConfigVersion(IRegistry& registry, HKEY root, DWORD& version)
{
    HKEY key = NULL;
    version = 1;
    auto status = registry.OpenKeyRead(root, SalConfigVersionKey, key);
    if (!status.success)
        return status.notFound() ? RegistryResult::Ok() : status;
    version = 2;
    status = registry.GetDWord(key, SalConfigVersionValue, version);
    registry.CloseKey(key);
    return status.notFound() ? RegistryResult::Ok() : status;
}

inline DWORD SalReadConfigVersion(IRegistry& registry, HKEY root)
{
    DWORD version;
    SalReadConfigVersion(registry, root, version);
    return version;
}

inline bool SalWriteConfigVersion(IRegistry& registry, HKEY root, DWORD version)
{
    HKEY key = NULL;
    if (!registry.CreateKey(root, SalConfigVersionKey, key).success)
        return false;
    const auto written = registry.SetDWord(key, SalConfigVersionValue, version);
    registry.CloseKey(key);
    return written.success;
}

inline std::vector<std::wstring> SalReadHistoryList(IRegistry& registry, HKEY configuration, const wchar_t* name, int maxCount)
{
    std::vector<std::wstring> entries;
    HKEY key = NULL;
    if (!registry.OpenKeyReadWrite(configuration, name, key).success)
        return entries;
    for (int i = 1; i <= maxCount; i++)
    {
        std::wstring value;
        if (registry.GetString(key, (std::to_wstring(i) + L"W").c_str(), value).success)
            entries.push_back(value);
    }
    registry.CloseKey(key);
    return entries;
}

inline void SalWriteHistoryList(IRegistry& registry, HKEY configuration, const wchar_t* name,
                                const std::vector<std::wstring>& entries, int maxCount, bool onlyClear)
{
    HKEY key = NULL;
    if (!registry.CreateKey(configuration, name, key).success)
        return;
    std::vector<std::wstring> values;
    if (registry.EnumValues(key, values).success)
        for (const std::wstring& value : values)
            registry.DeleteValue(key, value.c_str());
    if (!onlyClear)
        for (int i = 0; i < maxCount && i < static_cast<int>(entries.size()); i++)
            registry.SetString(key, (std::to_wstring(i + 1) + L"W").c_str(), entries[static_cast<size_t>(i)].c_str());
    registry.CloseKey(key);
}

inline HKEY SalOpenConfiguration(IRegistry& registry, HKEY root, bool create)
{
    HKEY key = NULL;
    const RegistryResult r = create ? registry.CreateKey(root, SalConfigConfigurationKey, key)
                                    : registry.OpenKeyReadWrite(root, SalConfigConfigurationKey, key);
    return r.success ? key : NULL;
}
