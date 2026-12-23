// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneCopy.h"

#include <functional>
#include <string>
#include <vector>

struct PaneChangeAttrsItem
{
    std::wstring path;
    DWORD attributes = 0;
    bool folder = false;
};

inline bool PaneChangeAttrsPlan(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder, const std::vector<std::wstring>& names,
                                bool subDirs, std::vector<PaneChangeAttrsItem>& plan, const PaneCopyPlanHooks& hooks = PaneCopyPlanHooks())
{
    std::function<bool(const std::wstring&)> add = [&](const std::wstring& path) {
        if (hooks.Stopped())
            return false;
        const DWORD attributes = fs.GetFileAttributes(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
            return true;
        const bool directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        plan.push_back({path, attributes, directory});
        if (directory && subDirs && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
        {
            std::vector<std::wstring> children;
            if (!PaneListFolder(flavor, fs, path, hooks, children))
                return false;
            for (const std::wstring& child : children)
                if (!add(PathJoin(flavor, path, child)))
                    return false;
        }
        return true;
    };
    for (const std::wstring& name : names)
        if (!add(PathJoin(flavor, folder, name)))
            return false;
    return true;
}
