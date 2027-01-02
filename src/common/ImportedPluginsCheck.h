// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>
#include <vector>

namespace sally::plugins
{

struct ImportedPlugin
{
    std::wstring name;
    std::wstring dll;
    std::wstring regKeyName;
};

struct MissingPlugins
{
    std::wstring names;
    int skipped = 0;
    bool any() const { return !names.empty() || skipped > 0; }
};

inline void AppendMissingImportedPlugin(MissingPlugins& out, int& counted,
                                        const std::wstring& regKeyName, const std::wstring& pluginName,
                                        int maxNames = 10, int namesSize = 1000)
{
    if (regKeyName.empty() || pluginName.empty())
        return;
    counted++;
    const int needed = static_cast<int>(out.names.size()) + 2   + static_cast<int>(pluginName.size()) + 1;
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
    for (const ImportedPlugin& p : plugins)
        if (!dllExists(p.dll))
            AppendMissingImportedPlugin(out, counted, p.regKeyName, p.name, maxNames, namesSize);
    for (const ImportedPlugin& p : plugins)
        if (dllExists(p.dll) && !loads(p))
            AppendMissingImportedPlugin(out, counted, p.regKeyName, p.name, maxNames, namesSize);
    return out;
}

}
