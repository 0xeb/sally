// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneCopy.h"
#include "PathDisplayUtils.h"

#include <functional>
#include <string>
#include <vector>

struct PaneChangeCaseOptions
{
    int format = 2;
    int change = 0;
    bool subDirs = false;
};

struct PaneChangeCaseItem
{
    std::wstring name;
    bool folder = false;
};

inline bool PaneChangeCasePlan(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder,
                               const std::vector<PaneChangeCaseItem>& items, const PaneChangeCaseOptions& options,
                               std::vector<PaneCopyItem>& plan, const PaneCopyPlanHooks& hooks = PaneCopyPlanHooks())
{
    auto rename = [&](const std::wstring& parent, const std::wstring& name, bool isDir, DWORD attributes) {
        const std::wstring altered = AlterFileNameW(name.c_str(), options.format, options.change, isDir);
        if (altered.empty() || altered == name)
            return;
        plan.push_back({PaneCopyStep::Move, PathJoin(flavor, parent, name), PathJoin(flavor, parent, altered), 0, attributes});
    };
    std::function<bool(const std::wstring&, const std::wstring&)> folderTree = [&](const std::wstring& parent,
                                                                                    const std::wstring& name) {
        if (hooks.Stopped())
            return false;
        const std::wstring path = PathJoin(flavor, parent, name);
        const DWORD attributes = fs.GetFileAttributes(path.c_str());
        const bool link = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        std::vector<std::wstring> children;
        if (options.subDirs && !link)
        {
            if (!PaneListFolder(flavor, fs, path, hooks, children))
                return false;
            for (const std::wstring& child : children)
            {
                const DWORD a = fs.GetFileAttributes(PathJoin(flavor, path, child).c_str());
                if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0)
                {
                    if (!folderTree(path, child))
                        return false;
                }
                else
                    rename(path, child, false, a);
            }
        }
        rename(parent, name, true, attributes);
        return true;
    };
    for (const PaneChangeCaseItem& item : items)
    {
        if (hooks.Stopped())
            return false;
        if (item.folder)
        {
            if (!folderTree(folder, item.name))
                return false;
        }
        else
            rename(folder, item.name, false, fs.GetFileAttributes(PathJoin(flavor, folder, item.name).c_str()));
    }
    return true;
}
