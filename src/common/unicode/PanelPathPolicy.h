// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <utility>
#include "../SalWinTypes.h"

#include "../PathModel.h"

namespace sally::unicode
{
inline bool HasWidePathW(const wchar_t* widePath)
{
    return widePath != NULL && widePath[0] != L'\0';
}

inline bool IsPathSeparatorW(wchar_t ch)
{
    return IsPathSeparator(PathFlavor::Windows, ch);
}

inline size_t RootLengthW(const wchar_t* path, size_t len)
{
    return PathRootLength(PathFlavor::Windows, path, len);
}

inline std::wstring TrimTrailingPathSeparatorsW(std::wstring path)
{
    return PathTrimTrailingSeparators(PathFlavor::Windows, std::move(path));
}

inline bool HasTrailingSlashW(const std::wstring& path)
{
    return !path.empty() && (path.back() == L'\\' || path.back() == L'/');
}

inline std::wstring BuildPanelChildPathW(const std::wstring& parentPathW,
                                         const wchar_t* childName_)
{
    std::wstring childName = childName_ != nullptr ? std::wstring(childName_) : std::wstring();
    if (parentPathW.empty())
        return childName;
    if (childName.empty())
        return parentPathW;

    std::wstring result = parentPathW;
    if (!HasTrailingSlashW(result))
        result.push_back(L'\\');
    result += childName;
    return result;
}

}
