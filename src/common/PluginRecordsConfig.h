// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainConfigValues.h"
#include "PluginMenuModel.h"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace sally::plugins
{
    using ConfigurationOperation = std::function<RegistryResult(IRegistry&, const std::wstring&)>;
    using ConfigurationStore = std::function<RegistryResult(bool write, const ConfigurationOperation&)>;

    template <class Taken>
    std::wstring UniqueConfigurationKey(const std::wstring& base, Taken taken)
    {
        std::wstring key = base;
        for (unsigned suffix = 2; !key.empty() && taken(key); ++suffix)
            key = base + L" (" + std::to_wstring(suffix) + L")";
        return key;
    }

constexpr std::uint32_t FunctionPanelArchiverView = 0x0001, FunctionPanelArchiverEdit = 0x0002;
constexpr std::uint32_t FunctionCustomArchiverPack = 0x0004, FunctionCustomArchiverUnpack = 0x0008;
constexpr std::uint32_t FunctionDynamicMenuExt = 0x0100;
constexpr std::uint32_t FunctionViewer = 0x0040;
constexpr std::uint32_t FunctionFileSystem = 0x0080;

struct PluginRecordValues
{
    std::wstring dll;
    std::wstring name;
    std::wstring version;
    std::wstring copyright;
    std::wstring extensions;
    std::wstring viewerMasks;
    std::wstring description;
    std::wstring regKeyName;
    std::uint32_t functions = 0;
    bool loadOnStart = false;
    bool showInBar = true;
    int pluginIconIndex = -1;
    int submenuIconIndex = -1;
    std::vector<PluginMenuItem> menu;
    std::wstring homePage;
    std::vector<std::uint8_t> iconStrip;
    std::vector<std::wstring> fsNames;
    std::wstring changeDriveTitle;
    int changeDriveIcon = -1;
    bool showInDrive = true;
    bool isNethood = false;
    bool usesPasswordManager = false;
};

inline std::wstring DriveCommandLabel(const std::wstring& title)
{
    const size_t tab = title.find(L'\t');
    const size_t start = tab == std::wstring::npos ? 0 : tab + 1;
    return title.substr(start, title.find(L'\t', start) - start);
}

inline std::vector<std::wstring> DecodeFsNames(const std::wstring& names)
{
    std::vector<std::wstring> result;
    for (size_t start = 0; start < names.size();)
    {
        const auto end = names.find(L':', start);
        if (end != start)
            result.push_back(names.substr(start, end - start));
        if (end == std::wstring::npos)
            break;
        start = end + 1;
    }
    return result;
}

inline std::wstring EncodeFsNames(const std::vector<std::wstring>& names)
{
    std::wstring result;
    for (const auto& name : names)
    {
        if (!result.empty())
            result += L':';
        result += name;
    }
    return result;
}

struct PluginsConfigValues
{
    std::vector<PluginRecordValues> records;
    bool stored = false;
    int lastPluginVer = 0;
    std::wstring removed;
    bool keepSorted = true;
};

constexpr const wchar_t* PluginsKey = L"Plugins";
constexpr const wchar_t* LastPluginVerName = L"Plugins.ver Version (x64)";
constexpr const wchar_t* RemovedBundledPluginsName = L"Removed Bundled Plugins";
constexpr const wchar_t* KeepPluginsSortedName = L"Keep Plugins Sorted";

inline std::uint32_t PluginMenuItemStateMask(const PluginMenuItem& item)
{
    return item.callGetState ? 0xFFFFFFFFu : ((item.stateOr & 0xFFFFu) << 16) | (item.stateAnd & 0xFFFFu);
}

inline void SalWritePluginRecords(IRegistry& registry, HKEY root, const std::vector<PluginRecordValues>& records)
{
    registry.DeleteKeyRecursive(root, PluginsKey);
    HKEY plugins = NULL;
    if (!registry.CreateKey(root, PluginsKey, plugins).success)
        return;
    for (size_t i = 0; i < records.size(); i++)
    {
        const PluginRecordValues& p = records[i];
        HKEY item = NULL;
        if (!registry.CreateKey(plugins, std::to_wstring(i + 1).c_str(), item).success)
            break;
        registry.SetString(item, L"Name", p.name.c_str());
        registry.SetString(item, L"DLL", p.dll.c_str());
        registry.SetString(item, L"Version", p.version.c_str());
        registry.SetString(item, L"Copyright", p.copyright.c_str());
        registry.SetString(item, L"Extensions", p.extensions.c_str());
        if (!p.viewerMasks.empty())
            registry.SetString(item, L"Viewer Masks", p.viewerMasks.c_str());
        registry.SetString(item, L"Description", p.description.c_str());
        if (!p.homePage.empty())
            registry.SetString(item, L"HomePage", p.homePage.c_str());
        if (!p.iconStrip.empty())
            registry.SetBinary(item, L"PluginIconList", p.iconStrip.data(), p.iconStrip.size());
        registry.SetString(item, L"Configuration Key", p.regKeyName.c_str());
        registry.SetDWord(item, L"Functions", p.functions);
        if (p.loadOnStart)
            registry.SetDWord(item, L"Load On Start", 1);
        if (p.pluginIconIndex != -1)
            registry.SetDWord(item, L"PluginIconIndex", static_cast<DWORD>(p.pluginIconIndex));
        if (p.submenuIconIndex != -1)
            registry.SetDWord(item, L"SubmenuIconIndex", static_cast<DWORD>(p.submenuIconIndex));
        if (!p.showInBar)
            registry.SetDWord(item, L"SubmenuInPluginsBar", 0);
        if (!p.fsNames.empty())
            registry.SetString(item, L"FS Name", EncodeFsNames(p.fsNames).c_str());
        if (!p.changeDriveTitle.empty())
        {
            registry.SetString(item, L"FS Cmd Name", p.changeDriveTitle.c_str());
            if (p.changeDriveIcon >= 0)
                registry.SetDWord(item, L"FS Cmd Icon", static_cast<DWORD>(p.changeDriveIcon));
        }
        if (!p.showInDrive)
            registry.SetDWord(item, L"FS Cmd Visible", 0);
        if (p.isNethood)
            registry.SetDWord(item, L"Is Nethood", 1);
        if (p.usesPasswordManager)
            registry.SetDWord(item, L"Uses Password Manager", 1);
        HKEY menu = NULL;
        if (!p.menu.empty() && registry.CreateKey(item, L"Menu", menu).success)
        {
            const bool dynamic = (p.functions & FunctionDynamicMenuExt) != 0;
            for (size_t m = 0; m < p.menu.size(); m++)
            {
                const PluginMenuItem& mi = p.menu[m];
                HKEY key = NULL;
                if (!registry.CreateKey(menu, std::to_wstring(m + 1).c_str(), key).success)
                    continue;
                if (!mi.name.empty() || mi.callGetState)
                {
                    registry.SetDWord(key, L"State", dynamic ? 0xFFFFFFFFu : PluginMenuItemStateMask(mi));
                    registry.SetDWord(key, L"ID", static_cast<DWORD>(mi.id));
                }
                if (!mi.name.empty())
                    registry.SetString(key, L"Name", mi.name.c_str());
                if (mi.skillLevel != 7)
                    registry.SetDWord(key, L"Skill", mi.skillLevel);
                if (!dynamic && mi.iconIndex != -1)
                    registry.SetDWord(key, L"Icon", static_cast<DWORD>(mi.iconIndex));
                if (mi.type != PluginMenuItemType::ItemOrSeparator)
                    registry.SetDWord(key, L"Type", mi.type == PluginMenuItemType::StartSubmenu ? 1u : 2u);
                if (mi.hotKey != 0)
                    registry.SetDWord(key, L"HotKey", mi.hotKey);
                registry.CloseKey(key);
            }
            registry.CloseKey(menu);
        }
        registry.CloseKey(item);
    }
    registry.CloseKey(plugins);
}

inline std::vector<PluginRecordValues> SalReadPluginRecords(IRegistry& registry, HKEY root, bool& stored)
{
    std::vector<PluginRecordValues> records;
    HKEY plugins = NULL;
    stored = registry.OpenKeyRead(root, PluginsKey, plugins).success;
    if (!stored)
        return records;
    auto text = [&](HKEY key, const wchar_t* name) {
        std::wstring value;
        if (!registry.GetString(key, name, value).success)
            value.clear();
        return value;
    };
    for (int i = 1;; i++)
    {
        HKEY item = NULL;
        if (!registry.OpenKeyRead(plugins, std::to_wstring(i).c_str(), item).success)
            break;
        PluginRecordValues p;
        p.dll = text(item, L"DLL");
        p.name = text(item, L"Name");
        p.version = text(item, L"Version");
        p.copyright = text(item, L"Copyright");
        p.extensions = text(item, L"Extensions");
        p.viewerMasks = text(item, L"Viewer Masks");
        p.description = text(item, L"Description");
        p.homePage = text(item, L"HomePage");
        if (!registry.GetBinary(item, L"PluginIconList", p.iconStrip).success)
            p.iconStrip.clear();
        p.regKeyName = text(item, L"Configuration Key");
        DWORD value = 0;
        if (sal_config_detail::ReadDWord(registry, item, L"Functions", value))
            p.functions = value;
        p.loadOnStart = sal_config_detail::ReadDWord(registry, item, L"Load On Start", value) && value != 0;
        if (sal_config_detail::ReadDWord(registry, item, L"PluginIconIndex", value))
            p.pluginIconIndex = static_cast<int>(value);
        if (sal_config_detail::ReadDWord(registry, item, L"SubmenuIconIndex", value))
            p.submenuIconIndex = static_cast<int>(value);
        if (sal_config_detail::ReadDWord(registry, item, L"SubmenuInPluginsBar", value))
            p.showInBar = value != 0;
        p.usesPasswordManager = sal_config_detail::ReadDWord(registry, item, L"Uses Password Manager", value) && value != 0;
        if (p.functions & FunctionFileSystem)
        {
            p.fsNames = DecodeFsNames(text(item, L"FS Name"));
            p.changeDriveTitle = text(item, L"FS Cmd Name");
            if (sal_config_detail::ReadDWord(registry, item, L"FS Cmd Icon", value))
                p.changeDriveIcon = static_cast<int>(value);
            if (sal_config_detail::ReadDWord(registry, item, L"FS Cmd Visible", value))
                p.showInDrive = value != 0;
            if (sal_config_detail::ReadDWord(registry, item, L"Is Nethood", value))
                p.isNethood = value != 0;
        }
        HKEY menu = NULL;
        if (registry.OpenKeyRead(item, L"Menu", menu).success)
        {
            for (int m = 1;; m++)
            {
                HKEY key = NULL;
                if (!registry.OpenKeyRead(menu, std::to_wstring(m).c_str(), key).success)
                    break;
                PluginMenuItem mi;
                mi.name = text(key, L"Name");
                DWORD state = 0;
                if (sal_config_detail::ReadDWord(registry, key, L"State", state))
                {
                    mi.callGetState = state == 0xFFFFFFFFu;
                    if (!mi.callGetState)
                    {
                        mi.stateOr = state >> 16;
                        mi.stateAnd = state & 0xFFFFu;
                    }
                }
                if (sal_config_detail::ReadDWord(registry, key, L"ID", value))
                    mi.id = static_cast<int>(value);
                mi.skillLevel = sal_config_detail::ReadDWord(registry, key, L"Skill", value) ? value : 7;
                if (sal_config_detail::ReadDWord(registry, key, L"Icon", value))
                    mi.iconIndex = static_cast<int>(value);
                if (sal_config_detail::ReadDWord(registry, key, L"Type", value))
                    mi.type = value == 1 ? PluginMenuItemType::StartSubmenu
                              : value == 2 ? PluginMenuItemType::EndSubmenu
                                           : PluginMenuItemType::ItemOrSeparator;
                if (sal_config_detail::ReadDWord(registry, key, L"HotKey", value))
                    mi.hotKey = value;
                mi.defaultsKnown = (mi.hotKey & HotKeyDirty) == 0;
                if (mi.defaultsKnown)
                    mi.declaredHotKey = static_cast<std::uint16_t>(mi.hotKey);
                p.menu.push_back(mi);
                registry.CloseKey(key);
            }
            registry.CloseKey(menu);
        }
        registry.CloseKey(item);
        if (!p.dll.empty())
            records.push_back(std::move(p));
    }
    registry.CloseKey(plugins);
    return records;
}

inline PluginsConfigValues SalReadPluginsConfig(IRegistry& registry, HKEY root)
{
    PluginsConfigValues values;
    values.records = SalReadPluginRecords(registry, root, values.stored);
    if (const auto sorted = SalReadConfigurationDWord(registry, root, KeepPluginsSortedName))
        values.keepSorted = *sorted != 0;
    else
        values.keepSorted = std::is_sorted(values.records.begin(), values.records.end(),
                                           [](const auto& a, const auto& b)
                                           { return a.name < b.name; });
    if (const std::optional<DWORD> ver = SalReadConfigurationDWord(registry, root, LastPluginVerName))
        values.lastPluginVer = static_cast<int>(*ver);
    if (HKEY configuration = SalOpenConfiguration(registry, root, false))
    {
        if (!registry.GetString(configuration, RemovedBundledPluginsName, values.removed).success)
            values.removed.clear();
        registry.CloseKey(configuration);
    }
    return values;
}

inline void SalWritePluginsConfig(IRegistry& registry, HKEY root, const PluginsConfigValues& values)
{
    SalWritePluginRecords(registry, root, values.records);
    SalWriteConfigurationDWord(registry, root, KeepPluginsSortedName, values.keepSorted ? 1 : 0);
    SalWriteConfigurationDWord(registry, root, LastPluginVerName, static_cast<DWORD>(values.lastPluginVer));
    if (HKEY configuration = SalOpenConfiguration(registry, root, true))
    {
        registry.SetString(configuration, RemovedBundledPluginsName, values.removed.c_str());
        registry.CloseKey(configuration);
    }
}
}
