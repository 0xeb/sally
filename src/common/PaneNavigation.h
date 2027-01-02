// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PathModel.h"
#include "SalWinTypes.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

enum class PaneOpenAction
{
    None,
    Refresh,
    Properties,
    Open,
};

struct PaneOpen
{
    PaneOpenAction action = PaneOpenAction::None;
    int index = -1;
};

inline PaneOpen PaneOpenIntent(bool enter, bool altHeld, int dirCount, int fileCount, int caret,
                               const std::function<bool(int fileIndex)>& opensLikeFolder)
{
    PaneOpen open;
    if (enter && altHeld)
    {
        open.action = PaneOpenAction::Properties;
        return open;
    }
    if (dirCount + fileCount == 0)
    {
        open.action = PaneOpenAction::Refresh;
        return open;
    }
    if (enter || (caret >= 0 && caret < dirCount) ||
        (caret >= dirCount && caret < fileCount + dirCount && opensLikeFolder && opensLikeFolder(caret - dirCount)))
    {
        open.action = PaneOpenAction::Open;
        open.index = caret;
    }
    return open;
}

inline PaneOpen PaneUpIntent(int dirCount, int fileCount, bool firstIsUpDir)
{
    PaneOpen open;
    if (dirCount + fileCount == 0)
        open.action = PaneOpenAction::Refresh;
    else if (dirCount > 0 && firstIsUpDir)
    {
        open.action = PaneOpenAction::Open;
        open.index = 0;
    }
    return open;
}

inline bool PathErrorCutsToParent(std::uint32_t error)
{
    return error == ERROR_NETWORK_ACCESS_DENIED || error == ERROR_ACCESS_DENIED || error == ERROR_SECTOR_NOT_FOUND ||
           error == ERROR_SHARING_VIOLATION || error == ERROR_BAD_PATHNAME || error == ERROR_FILE_NOT_FOUND ||
           error == ERROR_PATH_NOT_FOUND ||
           error == ERROR_INVALID_NAME ||
           error == ERROR_INVALID_FUNCTION;
}

struct PaneUpTarget
{
    std::wstring parent;
    std::wstring focusName;
};

inline std::optional<PaneUpTarget> PathUpTarget(PathFlavor flavor, const std::wstring& path)
{
    const std::optional<std::wstring> parent = PathParent(flavor, path);
    if (!parent)
        return std::nullopt;
    return PaneUpTarget{*parent, PathLeaf(flavor, path)};
}

inline std::wstring PathRootTarget(PathFlavor flavor, const std::wstring& path)
{
    std::wstring root = path.substr(0, PathRootLength(flavor, path));
    if (flavor == PathFlavor::Windows && root.size() > 2 && IsPathSeparator(flavor, root[0]) &&
        IsPathSeparator(flavor, root[1]) && IsPathSeparator(flavor, root.back()))
        root.pop_back();
    return root;
}

inline int PaneFindNamedRow(const std::wstring& wanted, int count, const std::function<std::wstring(int)>& name,
                            const std::function<bool(const std::wstring&, const std::wstring&)>& equalNoCase)
{
    int found = -1;
    for (int i = 0; i < count; i++)
    {
        const std::wstring n = name(i);
        if (!equalNoCase(n, wanted))
            continue;
        if (n == wanted)
            return i;
        if (found == -1)
            found = i;
    }
    return found;
}

class PaneTopIndexMemory
{
public:
    static constexpr int Size = 50;
    using Equal = std::function<bool(const std::wstring&, const std::wstring&)>;

    PaneTopIndexMemory(PathFlavor flavor, Equal equal) : flavor_(flavor), equal_(std::move(equal)) {}

    void Clear()
    {
        path_.clear();
        tops_.clear();
    }

    void Push(const std::wstring& path, int topIndex)
    {
        std::size_t s = path.size();
        if (s > 0 && IsPathSeparator(flavor_, path[s - 1]))
            s--;
        bool follows = false;
        if (s > 0)
        {
            if (s < path.size() && IsPathSeparator(flavor_, path[s]))
                s--;
            while (s > 0 && !IsPathSeparator(flavor_, path[s]))
                s--;
            std::size_t l = path_.size();
            if (l > 0 && IsPathSeparator(flavor_, path_[l - 1]))
                l--;
            follows = s == l && Same(path.substr(0, l), path_.substr(0, l));
        }
        if (!follows)
            tops_.clear();
        else if (static_cast<int>(tops_.size()) == Size)
            tops_.erase(tops_.begin());
        path_ = path;
        tops_.push_back(topIndex);
    }

    bool FindAndPop(const std::wstring& path, int& topIndex)
    {
        std::size_t l1 = path.size();
        if (l1 > 0 && IsPathSeparator(flavor_, path[l1 - 1]))
            l1--;
        std::size_t l2 = path_.size();
        if (l2 > 0 && IsPathSeparator(flavor_, path_[l2 - 1]))
            l2--;
        if (l1 != l2 || !Same(path.substr(0, l1), path_.substr(0, l1)) || tops_.empty())
        {
            Clear();
            return false;
        }
        std::size_t len = path_.size();
        if (len > 0 && IsPathSeparator(flavor_, path_[len - 1]))
            len--;
        std::size_t separator = std::wstring::npos;
        for (std::size_t i = len; i > 0; i--)
            if (IsPathSeparator(flavor_, path_[i - 1]))
            {
                separator = i - 1;
                break;
            }
        if (separator == std::wstring::npos)
            path_.clear();
        else
            path_.resize(separator);
        topIndex = tops_.back();
        tops_.pop_back();
        return true;
    }

private:
    bool Same(const std::wstring& a, const std::wstring& b) const { return equal_ ? equal_(a, b) : a == b; }

    PathFlavor flavor_;
    Equal equal_;
    std::wstring path_;
    std::vector<int> tops_;
};
