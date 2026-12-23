// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// After an AutoImportConfig import, the plugins of the old configuration this version lacks: native's
// CPlugins::RemoveNoLongerExistingPlugins (plugins_registry_dispatch.cpp:3104-3145) as called by
// FindPluginsWithoutImportedCfg (sally_entry_lifecycle.cpp:3104-3124) - a plugin whose DLL is gone is named when it
// has a configuration key of its own (its settings would be lost), into ", "-joined names of at most 'maxNames'
// entries within 'namesSize' characters (with the terminator); the rest are counted as skipped. Then each plugin
// whose DLL is there is loaded (:3147-3186): one that fails to load is named the same way, after the missing ones.

#include <functional>
#include <string>
#include <vector>

namespace sally::plugins
{

struct ImportedPlugin
{
    std::wstring name;       // "Name"
    std::wstring dll;        // "DLL", relative to the plugins directory
    std::wstring regKeyName; // "Configuration Key": empty when the plugin keeps no settings
};

struct MissingPlugins
{
    std::wstring names; // native's notLoadedPluginNames
    int skipped = 0;    // numOfSkippedNotLoadedPluginNames
    bool any() const { return !names.empty() || skipped > 0; }
};

inline void AppendMissingImportedPlugin(MissingPlugins& out, int& counted,
                                        const std::wstring& regKeyName, const std::wstring& pluginName,
                                        int maxNames = 10, int namesSize = 1000)
{
    if (regKeyName.empty() || pluginName.empty()) // keeps no settings of its own: nothing lost
        return;
    counted++;
    const int needed = static_cast<int>(out.names.size()) + 2 /*", "*/ + static_cast<int>(pluginName.size()) + 1;
    if (counted <= maxNames && needed <= namesSize)
    {
        if (!out.names.empty())
            out.names += L", ";
        out.names += pluginName;
    }
    else
        out.skipped++;
}

inline MissingPlugins FindMissingImportedPlugins(const std::vector<ImportedPlugin>& plugins,
                                                 const std::function<bool(const std::wstring& dll)>& dllExists,
                                                 const std::function<bool(const ImportedPlugin& plugin)>& loads,
                                                 int maxNames = 10, int namesSize = 1000)
{
    MissingPlugins out;
    int counted = 0;
    for (const ImportedPlugin& p : plugins) // the DLL gone
        if (!dllExists(p.dll))
            AppendMissingImportedPlugin(out, counted, p.regKeyName, p.name, maxNames, namesSize);
    for (const ImportedPlugin& p : plugins) // there, but it does not load
        if (dllExists(p.dll) && !loads(p))
            AppendMissingImportedPlugin(out, counted, p.regKeyName, p.name, maxNames, namesSize);
    return out;
}

} // namespace sally::plugins
