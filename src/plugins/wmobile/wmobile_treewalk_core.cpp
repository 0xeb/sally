// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "wmobile_treewalk_core.h"

#include "wmobile_path_core.h"

namespace wmobile
{

namespace
{

bool IsSelfOrParent(const std::wstring& name)
{
    return name == L"." || name == L"..";
}

std::wstring Join(const std::wstring& base, const std::wstring& leaf)
{
    if (base.empty())
        return leaf;
    if (base.back() == L'\\')
        return base + leaf;
    return base + L'\\' + leaf;
}

bool WalkInto(DeviceEnumerator& device,
              const std::wstring& root,
              const std::wstring& relative,
              const wchar_t* pattern,
              const WalkOptions& options,
              int depth,
              std::vector<FoundItem>& found)
{
    if (depth > options.maxDepth)
        return false;

    const std::wstring searchPath = Join(Join(root, relative), pattern);
    if (options.maxPathChars != 0 && searchPath.size() >= options.maxPathChars)
        return false;

    std::vector<DeviceEntry> entries;
    if (!device.Enumerate(searchPath.c_str(), entries))
        return false;

    for (const DeviceEntry& entry : entries)
    {
        if (entry.name.empty() || IsSelfOrParent(entry.name))
            continue;

        FoundItem item;
        item.relativePath = Join(relative, entry.name);
        item.isDirectory = entry.isDirectory;
        item.sizeLow = entry.isDirectory ? 0 : entry.sizeLow;
        item.attributes = entry.attributes;

        if (options.maxPathChars != 0 && Join(root, item.relativePath).size() >= options.maxPathChars)
            return false;

        if (!entry.isDirectory)
        {
            found.push_back(item);
            continue;
        }

        if (options.directoriesFirst)
        {
            FoundItem marker = item;
            marker.isPreOrderMarker = true;
            found.push_back(marker);
        }

        if (!WalkInto(device, root, item.relativePath, L"*", options, depth + 1, found))
            return false;

        found.push_back(item);
    }

    return true;
}

}

bool WalkDeviceTree(DeviceEnumerator& device,
                    const wchar_t* root,
                    const wchar_t* pattern,
                    const WalkOptions& options,
                    std::vector<FoundItem>& found)
{
    if (root == nullptr || pattern == nullptr)
        return false;
    return WalkInto(device, root, std::wstring(), pattern, options, 0, found);
}

}
