// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Moving a pane between folders, toolkit-neutral: what Enter, Ctrl+PageDown, Backspace and
// Ctrl+PageUp do on the caret's row (CtrlPageDnOrEnter, CtrlPageUpOrBackspace), where "up" and
// "root" go and which row the caret lands on (Execute's ".." branch, GotoRoot), and the memory of
// each parent's first row shown, so that going back up restores it (CTopIndexMem). Native's panel
// and the Qt panes decide alike; each reads its folders and shows its own errors.

#include "PathModel.h"
#include "SalWinTypes.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// What a key asks of the caret's row
enum class PaneOpenAction
{
    None,
    Refresh,    // an empty panel: read it again
    Properties, // Alt+Enter
    Open,       // the row at 'index': a folder entered, ".." up, a file run
};

struct PaneOpen
{
    PaneOpenAction action = PaneOpenAction::None;
    int index = -1;
};

// CtrlPageDnOrEnter: Enter opens the caret's row whatever it is; Ctrl+PageDown only a folder (or
// '..'), or a file that opens like one ('opensLikeFolder': an archive, a server in the network
// plugin's listing). 'dirCount' rows come first, then 'fileCount'.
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

// CtrlPageUpOrBackspace: up through the ".." row (always the first), if the folder lists one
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

// IsDirError: a folder that cannot be reached for one of these reasons is cut to its parent and
// tried again (the nearest existing folder is listed, then the error shown)
inline bool PathErrorCutsToParent(std::uint32_t error)
{
    return error == ERROR_NETWORK_ACCESS_DENIED || error == ERROR_ACCESS_DENIED || error == ERROR_SECTOR_NOT_FOUND ||
           error == ERROR_SHARING_VIOLATION || error == ERROR_BAD_PATHNAME || error == ERROR_FILE_NOT_FOUND ||
           error == ERROR_PATH_NOT_FOUND ||
           error == ERROR_INVALID_NAME || // a diacritic in a path on English Windows reports this, not PATH_NOT_FOUND
           error == ERROR_INVALID_FUNCTION; // a network drive's vanished path reported so (WinXP)
}

// Going up from 'path': the parent, and the name of the folder left (the caret goes on it). None
// at a root (native then offers a share's server through the network plugin, a Windows matter).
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

// GotoRoot's folder: the path's root as native lists it (a share's without its separator)
inline std::wstring PathRootTarget(PathFlavor flavor, const std::wstring& path)
{
    std::wstring root = path.substr(0, PathRootLength(flavor, path));
    if (flavor == PathFlavor::Windows && root.size() > 2 && IsPathSeparator(flavor, root[0]) &&
        IsPathSeparator(flavor, root[1]) && IsPathSeparator(flavor, root.back()))
        root.pop_back(); // "\\server\share"
    return root;
}

// The row of a name to put the caret on (CommonRefresh): the exact name among the folders, else
// among the files, else the first equal but for case (folders first). -1 when none.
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

// CTopIndexMem: the first row shown of each folder on a chain of entered subfolders, so that
// going back up shows each parent as it was. Entering a subfolder pushes the folder left; going
// up pops the parent's; anything else (a jump) restarts the chain. 'flavor' splits the paths,
// 'equal' compares two of them as the platform names them (native: Windows, case-insensitive,
// StrNICmpW; POSIX: exactly).
class PaneTopIndexMemory
{
public:
    static constexpr int Size = 50; // TOP_INDEX_MEM_SIZE: the levels remembered, at least 1
    using Equal = std::function<bool(const std::wstring&, const std::wstring&)>;

    PaneTopIndexMemory(PathFlavor flavor, Equal equal) : flavor_(flavor), equal_(std::move(equal)) {}

    void Clear()
    {
        path_.clear();
        tops_.clear();
    }

    // 'path' (the folder left for a subfolder) and its first row shown: the chain goes on when
    // 'path' is one level below the folder remembered last, else it starts again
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
            tops_.erase(tops_.begin()); // the oldest level goes
        path_ = path;
        tops_.push_back(topIndex);
    }

    // The first row shown of 'path' (the parent gone up to): only when it is the folder remembered
    // last; anything else was a jump and clears the memory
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
    std::wstring path_;     // the folder remembered last
    std::vector<int> tops_; // its chain's first rows shown, the deepest last
};
