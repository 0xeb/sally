// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// How a path is built, for each platform's own paths: separators, the root, joining, the parent,
// the leaf, whether a folder has an up-dir. Windows paths ("C:\dir", "\\server\share\dir") and
// POSIX paths ("/home/dir", Linux and macOS) are two flavors of the same rules, so shared code is
// written once and takes the flavor of the path it holds: a live folder has the platform's
// (NativePathFlavor), a path replayed from a Windows capture keeps the Windows flavor wherever
// Sally runs.
//
// Native Windows Sally's rules are the Windows flavor: RootLengthW and IsPathSeparatorW
// (common/unicode/PanelPathPolicy.h) are these functions, and native's up-dir rule is
// PathHasUpDir. Name comparison (case-insensitive on Windows, exact on POSIX, per volume on
// macOS) is the caller's: the flavor gives the default rule.

#include <cstddef>
#include <cwctype>
#include <optional>
#include <string>

enum class PathFlavor
{
    Windows, // "C:\dir", "\\server\share\dir"; '\' and '/' separate, '\' is written
    Posix,   // "/home/dir"; '/' separates; Linux and macOS
};

// The platform's own paths: the one place the platform is chosen for path rules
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
    Insensitive, // Windows: "A" and "a" name the same file
    Sensitive,   // POSIX: names compare exactly (macOS volumes may say otherwise: the volume decides)
};

constexpr PathCase DefaultPathCase(PathFlavor flavor)
{
    return flavor == PathFlavor::Windows ? PathCase::Insensitive : PathCase::Sensitive;
}

constexpr bool IsPathSeparator(PathFlavor flavor, wchar_t c)
{
    return c == L'/' || (flavor == PathFlavor::Windows && c == L'\\');
}

// The separator written between names
constexpr wchar_t PathSeparator(PathFlavor flavor)
{
    return flavor == PathFlavor::Windows ? L'\\' : L'/';
}

// How many characters of 'path' are its root: Windows "C:\" 3, "C:" 2, "\\server\share\" up to and
// with the separator after the share (the whole path when it ends sooner), "\" 1; POSIX "/" 1.
// 0: a relative path.
inline std::size_t PathRootLength(PathFlavor flavor, const wchar_t* path, std::size_t len)
{
    if (path == nullptr || len == 0)
        return 0;
    if (flavor == PathFlavor::Posix)
        return path[0] == L'/' ? 1 : 0;

    if (len >= 2 && IsPathSeparator(flavor, path[0]) && IsPathSeparator(flavor, path[1]))
    {
        std::size_t pos = 2; // UNC: the server, then the share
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

// HasTheSameRootPath: the same drive letter ("c:\a", "C:\b"), or the same server and share ("\\server\share",
// case-insensitively); POSIX paths share the one root. Used where native asks whether two panels may be on
// one volume (the free space shown) without the cost of asking the volume.
inline bool PathsHaveTheSameRoot(PathFlavor flavor, const wchar_t* path1, const wchar_t* path2)
{
    if (flavor == PathFlavor::Posix)
        return path1[0] == L'/' && path2[0] == L'/';
    if (std::towlower(path1[0]) == std::towlower(path2[0]) && path1[1] == path2[1])
    {
        if (path1[1] == L':')
            return true; // a drive's path
        if (path1[0] == L'\\' && path1[1] == L'\\') // both UNC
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
                    break; // other servers
            }
            if (*s1 != 0 && *s1++ == *s2++) // the '\\' between the server and the share
            {
                while (*s1 != 0 && *s1 != L'\\')
                {
                    if (std::towlower(*s1) == std::towlower(*s2))
                    {
                        s1++;
                        s2++;
                    }
                    else
                        break; // other shares
                }
                return (*s1 == 0 && (*s2 == 0 || *s2 == L'\\')) || *s1 == *s2 || (*s2 == 0 && (*s1 == 0 || *s1 == L'\\'));
            }
        }
    }
    return false;
}

// Absolute: rooted at a drive ("C:\"), a share or the POSIX root
inline bool PathIsAbsolute(PathFlavor flavor, const std::wstring& path)
{
    if (flavor == PathFlavor::Posix)
        return !path.empty() && path[0] == L'/';
    const std::size_t root = PathRootLength(flavor, path);
    return root >= 3 || (root >= 2 && IsPathSeparator(flavor, path[0]) && IsPathSeparator(flavor, path[1]));
}

// The path without separators after its last name; a root keeps its own ("C:\", "/")
inline std::wstring PathTrimTrailingSeparators(PathFlavor flavor, std::wstring path)
{
    const std::size_t root = PathRootLength(flavor, path);
    while (path.size() > root && IsPathSeparator(flavor, path.back()))
        path.pop_back();
    return path;
}

// Nothing but its root: "C:\", "\\server\share", "/"
inline bool PathIsRoot(PathFlavor flavor, const std::wstring& path)
{
    const std::size_t root = PathRootLength(flavor, path);
    return root > 0 && PathTrimTrailingSeparators(flavor, path).size() <= root;
}

// 'name' (a name or a relative path) inside 'base'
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

// The last name: "C:\a\b" -> "b"; a root has none
inline std::wstring PathLeaf(PathFlavor flavor, const std::wstring& path)
{
    const std::wstring trimmed = PathTrimTrailingSeparators(flavor, path);
    const std::size_t root = PathRootLength(flavor, trimmed);
    std::size_t start = trimmed.size();
    while (start > root && !IsPathSeparator(flavor, trimmed[start - 1]))
        --start;
    return trimmed.substr(start);
}

// The folder that holds 'path': "C:\a\b" -> "C:\a", "C:\a" -> "C:\", "/a" -> "/"; none for a
// root or a single relative name. A share's root comes without its separator,
// "\\server\share\dir" -> "\\server\share", as native's CutDirectoryW gives it.
inline std::optional<std::wstring> PathParent(PathFlavor flavor, const std::wstring& path)
{
    const std::wstring trimmed = PathTrimTrailingSeparators(flavor, path);
    const std::size_t root = PathRootLength(flavor, trimmed);
    if (trimmed.size() <= root)
        return std::nullopt;
    std::size_t end = trimmed.size();
    while (end > root && !IsPathSeparator(flavor, trimmed[end - 1]))
        --end; // the leaf
    if (end == 0)
        return std::nullopt; // a relative name alone
    while (end > root && IsPathSeparator(flavor, trimmed[end - 1]))
        --end; // its separators
    if (flavor == PathFlavor::Windows && end == root && root > 2 && IsPathSeparator(flavor, trimmed[0]) &&
        IsPathSeparator(flavor, trimmed[1]) && IsPathSeparator(flavor, trimmed[end - 1]))
        --end; // a share's root, as native writes it
    return trimmed.substr(0, end);
}

// Whether a folder lists "..": below a root. Windows (native's rule): below a drive's root; on a
// UNC path below the share, at the share itself only when a Network plugin can go up from it (then
// *uncRootUpDir); on a "\\.\C:\" path below its root. POSIX: anything below "/".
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
            return path.size() > 7; // "\\.\C:\" type path
        std::size_t i = 2; // UNC: skip the server and the share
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
