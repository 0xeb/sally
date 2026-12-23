// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <string>

namespace sally::unicode
{

inline std::wstring MakeCompositePathTitle(std::wstring path, size_t rootLength, wchar_t separator = L'\\')
{
    rootLength = (std::min)(rootLength, path.size());
    const size_t lastSeparator = path.find_last_of(separator);
    if (lastSeparator != std::wstring::npos && lastSeparator > rootLength &&
        lastSeparator + 1 < path.size())
    {
        path.replace(rootLength, lastSeparator - rootLength, L"...");
    }
    return path;
}

inline std::wstring MakeDirectoryPathTitle(std::wstring path, size_t rootLength, wchar_t separator = L'\\')
{
    rootLength = (std::min)(rootLength, path.size());
    while (path.size() > rootLength && path.back() == separator)
        path.pop_back();

    const size_t lastSeparator = path.find_last_of(separator);
    if (lastSeparator != std::wstring::npos && lastSeparator + 1 >= rootLength &&
        lastSeparator + 1 < path.size())
    {
        path.erase(0, lastSeparator + 1);
    }
    return path;
}

inline std::wstring MainWindowTitlePrefix(bool useForced, const std::wstring& forced, bool use, const std::wstring& prefix)
{
    if (useForced && !forced.empty())
        return forced;
    if (use && !prefix.empty())
        return prefix;
    return std::wstring();
}

inline std::wstring MakeMainWindowTitle(bool usePrefix, const std::wstring& prefix, bool showPath,
                                        const std::wstring& path, const std::wstring& base)
{
    std::wstring title;
    if (usePrefix && !prefix.empty())
        title += prefix + L" - ";
    if (showPath && !path.empty())
        title += path + L" - ";
    return title + base;
}

}
