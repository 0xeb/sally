// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PathModel.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::archives
{
inline bool PackIsSeparator(PathFlavor flavor, wchar_t c)
{
    return c == L'/' || (flavor == PathFlavor::Windows && c == L'\\');
}

inline std::wstring PackProposedStem(PathFlavor flavor, bool byItem, bool directory, const std::wstring& item,
                                     const std::wstring& folder, const std::wstring& newArchive)
{
    if (byItem)
    {
        const size_t dot = item.find_last_of(L'.');
        if (directory || dot == std::wstring::npos)
            return item + L'.';
        return item.substr(0, dot + 1);
    }
    std::wstring parent = PathTrimTrailingSeparators(flavor, folder);
    if (PathIsRoot(flavor, parent) || parent.empty())
        return newArchive;
    size_t cut = parent.size();
    while (cut > 0 && !PackIsSeparator(flavor, parent[cut - 1]))
        cut--;
    if (cut == 0 || cut == parent.size())
        return newArchive;
    return parent.substr(cut) + L'.';
}

inline std::wstring PackInFolder(PathFlavor flavor, const std::wstring& folder, const std::wstring& name)
{
    std::wstring prefix = folder;
    while (!prefix.empty() && PackIsSeparator(flavor, prefix.back()))
        prefix.pop_back();
    return prefix + (flavor == PathFlavor::Windows ? L'\\' : L'/') + name;
}

inline bool PackChangeExtension(PathFlavor flavor, std::wstring& name, const std::wstring& ext)
{
    if (name.empty() || PackIsSeparator(flavor, name.back()))
        return false;
    for (size_t i = name.size(); i > 0; i--)
    {
        if (name[i - 1] == L'.')
        {
            name.resize(i - 1);
            break;
        }
        if (PackIsSeparator(flavor, name[i - 1]))
            break;
    }
    name += L'.' + ext;
    return true;
}

inline void PackAddExtension(PathFlavor flavor, std::wstring& name, const std::wstring& ext)
{
    if (name.empty() || PackIsSeparator(flavor, name.back()))
        return;
    for (size_t i = name.size(); i > 0; i--)
    {
        if (name[i - 1] == L'.')
            return;
        if (PackIsSeparator(flavor, name[i - 1]))
            break;
    }
    name += L'.' + ext;
}

inline std::wstring ArchiveStem(const std::wstring& archiveName)
{
    std::wstring stem = archiveName;
    const size_t dot = stem.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0)
        stem.resize(dot);
    return stem;
}

inline int UnpackPreselect(int preferred, const std::vector<std::wstring>& masks,
                           const std::function<bool(const std::wstring& masks)>& matches)
{
    if (masks.empty())
        return -1;
    if (preferred < 0 || preferred >= static_cast<int>(masks.size()))
        preferred = 0;
    if (matches(masks[preferred]))
        return preferred;
    for (size_t i = 0; i < masks.size(); i++)
        if (matches(masks[i]))
            return static_cast<int>(i);
    return preferred;
}
}
