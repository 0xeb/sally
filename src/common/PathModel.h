// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cwctype>
#include <optional>
#include <string>

enum class PathFlavor
{
    Windows,
    Posix,
};

constexpr PathFlavor NativePathFlavor()
{
#if defined(_WIN32)
    return PathFlavor::Windows;
#else
    return PathFlavor::Posix;
#endif
}

enum class PathCase
{
    Insensitive,
    Sensitive,
};

constexpr PathCase DefaultPathCase(PathFlavor flavor)
{
    return flavor == PathFlavor::Windows ? PathCase::Insensitive : PathCase::Sensitive;
}

constexpr bool IsPathSeparator(PathFlavor flavor, wchar_t c)
{
    return c == L'/' || (flavor == PathFlavor::Windows && c == L'\\');
}

constexpr wchar_t PathSeparator(PathFlavor flavor)
{
    return flavor == PathFlavor::Windows ? L'\\' : L'/';
}

inline std::size_t PathRootLength(PathFlavor flavor, const wchar_t* path, std::size_t len)
{
    if (path == nullptr || len == 0)
        return 0;
    if (flavor == PathFlavor::Posix)
        return path[0] == L'/' ? 1 : 0;

    if (len >= 2 && IsPathSeparator(flavor, path[0]) && IsPathSeparator(flavor, path[1]))
    {
        std::size_t pos = 2;
        while (pos < len && !IsPathSeparator(flavor, path[pos]))
            ++pos;
        if (pos == len)
            return len;
        ++pos;
        while (pos < len && !IsPathSeparator(flavor, path[pos]))
            ++pos;
        if (pos == len)
            return len;
        return pos + 1;
    }
    if (len >= 2 && path[1] == L':')
        return len >= 3 && IsPathSeparator(flavor, path[2]) ? 3 : 2;
    return IsPathSeparator(flavor, path[0]) ? 1 : 0;
}

inline std::size_t PathRootLength(PathFlavor flavor, const std::wstring& path)
{
    return PathRootLength(flavor, path.c_str(), path.size());
}

inline bool PathsHaveTheSameRoot(PathFlavor flavor, const wchar_t* path1, const wchar_t* path2)
{
    if (flavor == PathFlavor::Posix)
        return path1[0] == L'/' && path2[0] == L'/';
    if (std::towlower(path1[0]) == std::towlower(path2[0]) && path1[1] == path2[1])
    {
        if (path1[1] == L':')
            return true;
        if (path1[0] == L'\\' && path1[1] == L'\\')
        {
            const wchar_t* s1 = path1 + 2;
            const wchar_t* s2 = path2 + 2;
            while (*s1 != 0 && *s1 != L'\\')
            {
                if (std::towlower(*s1) == std::towlower(*s2))
                {
                    s1++;
                    s2++;
                }
                else
                    break;
            }
            if (*s1 != 0 && *s1++ == *s2++)
            {
                while (*s1 != 0 && *s1 != L'\\')
                {
                    if (std::towlower(*s1) == std::towlower(*s2))
                    {
                        s1++;
                        s2++;
                    }
                    else
                        break;
                }
                return (*s1 == 0 && (*s2 == 0 || *s2 == L'\\')) || *s1 == *s2 || (*s2 == 0 && (*s1 == 0 || *s1 == L'\\'));
            }
        }
    }
    return false;
}

inline bool PathIsAbsolute(PathFlavor flavor, const std::wstring& path)
{
    if (flavor == PathFlavor::Posix)
        return !path.empty() && path[0] == L'/';
    const std::size_t root = PathRootLength(flavor, path);
    return root >= 3 || (root >= 2 && IsPathSeparator(flavor, path[0]) && IsPathSeparator(flavor, path[1]));
}

inline std::wstring PathTrimTrailingSeparators(PathFlavor flavor, std::wstring path)
{
    const std::size_t root = PathRootLength(flavor, path);
    while (path.size() > root && IsPathSeparator(flavor, path.back()))
        path.pop_back();
    return path;
}

inline bool PathIsRoot(PathFlavor flavor, const std::wstring& path)
{
    const std::size_t root = PathRootLength(flavor, path);
    return root > 0 && PathTrimTrailingSeparators(flavor, path).size() <= root;
}

inline std::wstring PathJoin(PathFlavor flavor, const std::wstring& base, const std::wstring& name)
{
    std::size_t from = 0;
    while (from < name.size() && IsPathSeparator(flavor, name[from]))
        ++from;
    if (base.empty())
        return name.substr(from);
    std::wstring out = base;
    if (!IsPathSeparator(flavor, out.back()))
        out += PathSeparator(flavor);
    out.append(name, from, std::wstring::npos);
    return out;
}

inline std::wstring PathLeaf(PathFlavor flavor, const std::wstring& path)
{
    const std::wstring trimmed = PathTrimTrailingSeparators(flavor, path);
    const std::size_t root = PathRootLength(flavor, trimmed);
    std::size_t start = trimmed.size();
    while (start > root && !IsPathSeparator(flavor, trimmed[start - 1]))
        --start;
    return trimmed.substr(start);
}

inline std::optional<std::wstring> PathParent(PathFlavor flavor, const std::wstring& path)
{
    const std::wstring trimmed = PathTrimTrailingSeparators(flavor, path);
    const std::size_t root = PathRootLength(flavor, trimmed);
    if (trimmed.size() <= root)
        return std::nullopt;
    std::size_t end = trimmed.size();
    while (end > root && !IsPathSeparator(flavor, trimmed[end - 1]))
        --end;
    if (end == 0)
        return std::nullopt;
    while (end > root && IsPathSeparator(flavor, trimmed[end - 1]))
        --end;
    if (flavor == PathFlavor::Windows && end == root && root > 2 && IsPathSeparator(flavor, trimmed[0]) &&
        IsPathSeparator(flavor, trimmed[1]) && IsPathSeparator(flavor, trimmed[end - 1]))
        --end;
    return trimmed.substr(0, end);
}

inline bool PathHasUpDir(PathFlavor flavor, const std::wstring& path, bool networkPluginAvailable,
                         bool* uncRootUpDir = nullptr)
{
    if (uncRootUpDir != nullptr)
        *uncRootUpDir = false;
    if (flavor == PathFlavor::Posix)
        return !path.empty() && path[0] == L'/' && !PathIsRoot(flavor, path);

    if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\')
    {
        if (path.size() >= 6 && path[2] == L'.' && path[3] == L'\\' && path[4] != 0 && path[5] == L':')
            return path.size() > 7;
        std::size_t i = 2;
        while (i < path.size() && path[i] != L'\\')
            i++;
        if (i < path.size())
            i++;
        while (i < path.size() && path[i] != L'\\')
            i++;
        if (i < path.size() && path[i] == L'\\' && i + 1 < path.size())
            return true;
        if (networkPluginAvailable)
        {
            if (uncRootUpDir != nullptr)
                *uncRootUpDir = true;
            return true;
        }
        return false;
    }
    return path.size() > 3;
}
