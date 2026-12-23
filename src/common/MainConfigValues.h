// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The main window's part of the configuration as CMainWindow::SaveConfig writes it and LoadConfig
// reads it, toolkit-neutral, on an IRegistry: each panel's key (Left Panel, Right Panel), the
// Window key (the normal rectangle, showCmd, the split), the configuration's version. Native's
// SavePanelConfig/LoadPanelConfig and its Window key read and write through these, and the Qt
// frontend keeps the same values in the same keys.

#include "IRegistry.h"
#include "configuration/RegistryWriteBatch.h"

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <optional>
#include <string>
#include <vector>

// THIS_CONFIG_VERSION: one more for each change of the configuration's shape (the history above it
// in main_window_config_persistence.cpp)
constexpr DWORD SalCurrentConfigVersion = 106;

constexpr const wchar_t* SalConfigLeftPanelKey = L"Left Panel";
constexpr const wchar_t* SalConfigRightPanelKey = L"Right Panel";
constexpr const wchar_t* SalConfigWindowKey = L"Window";
constexpr const wchar_t* SalConfigVersionKey = L"Version";             // SALAMANDER_VERSION_REG
constexpr const wchar_t* SalConfigVersionValue = L"Configuration";     // SALAMANDER_VERSIONREG_REG
constexpr const wchar_t* SalConfigConfigurationKey = L"Configuration"; // SALAMANDER_CONFIG_REG
constexpr const wchar_t* SalConfigRightPanelFocused = L"Right Panel Focused";
constexpr const wchar_t* SalConfigSaveOnExit = L"Save Configuration On Exit";
constexpr const wchar_t* SalConfigSaveHistory = L"Save History";

namespace sal_config_detail
{
// GetValueW's contract: the value of exactly this type, no larger than the buffer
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

// A split stored as "%.1lf" percent (REG_SZ of at most 18 characters: native's 20-character
// buffer less a terminator, read with its last place kept free), back to 0..1; nothing when it is
// missing, longer or no number
inline std::optional<double> ReadSplit(IRegistry& registry, HKEY key, const wchar_t* name)
{
    std::wstring text;
    if (!registry.GetString(key, name, text).success || text.size() > 18)
        return std::nullopt;
    // swscanf's "%lf": leading space skipped, the longest number at the start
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

// A panel's key. Native reads nothing else when Path is missing, and converts two values: the
// Detailed view stored as 0 by configurations before version 13, an order beyond stAttr (4) taken
// as stName.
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
        if (out.viewTemplate && configVersion < 13 && *out.viewTemplate == 0) // the Detailed view was stored as FALSE
            out.viewTemplate = 2;
        out.reverseSort = ReadDWord(registry, key, L"Reverse Sort");
        out.sortType = ReadDWord(registry, key, L"Sort Type");
        if (out.sortType && *out.sortType > 4) // beyond stAttr: stName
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

// Every value SavePanelConfig writes, in its order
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

// The Window key: the normal rectangle and showCmd (read only all five together), the split and
// the split before a zoom (each on its own, only with the five)
struct SalConfigRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

struct SalWindowConfigValues
{
    SalConfigRect normal;
    DWORD show = 1; // SW_SHOWNORMAL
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

// A DWORD of the Configuration key or the Version key's version (1: a configuration from 1.52 or
// older without the key; 2: the key without the value)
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

// A history list (LoadHistory, SaveHistory) under the Configuration key's 'name' ("Copy History W",
// ...): the entries as "1W", "2W", ... (UTF-16 REG_SZ, common/HistoryValueIo.h's honest shape; the
// legacy "1", "2", ... are native's Windows-only import). Reading takes the slots 1..maxCount, a
// missing one left out. Writing clears the key first, then writes the entries; 'onlyClear' (Save
// History off) leaves it empty.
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

// The Configuration key, opened or made under the root
inline HKEY SalOpenConfiguration(IRegistry& registry, HKEY root, bool create)
{
    HKEY key = NULL;
    const RegistryResult r = create ? registry.CreateKey(root, SalConfigConfigurationKey, key)
                                    : registry.OpenKeyReadWrite(root, SalConfigConfigurationKey, key);
    return r.success ? key : NULL;
}
