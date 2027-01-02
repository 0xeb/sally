// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IFileSystem.h"
#include "PaneCopyOptions.h"
#include "PathFullName.h"
#include "PathModel.h"
#include "text/MaskName.h"

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <functional>
#include <set>
#include <string>
#include <vector>

struct PaneCopyTarget
{
    int errorTextId = 0;
    std::wstring folder;
    std::wstring mask;
    std::wstring createFrom;
    bool askNonsense = false;
    bool copyToItself = false;
    bool renameInPlace = false;
    std::wstring nextFocus;
};

inline bool PaneHasWildcard(const std::wstring& text)
{
    return text.find_first_of(L"*?") != std::wstring::npos;
}

using PaneCopyKind = std::function<int(const std::wstring& path)>;

inline PaneCopyTarget PaneCopyResolveTarget(PathFlavor flavor, const std::wstring& typed, const std::wstring& sourceFolder,
                                            const std::vector<std::wstring>& names, const PaneCopyKind& kind,
                                            const std::function<std::wstring(wchar_t)>& defaultDirForDrive,
                                            const std::function<bool(const std::wstring& item, const std::wstring& typed)>& sameItem = {})
{
    PaneCopyTarget t;
    const wchar_t sep = PathSeparator(flavor);
    std::wstring text = typed;
    if (flavor == PathFlavor::Windows)
        for (wchar_t& c : text)
            if (c == L'/')
                c = L'\\';
    {
        std::wstring single;
        for (size_t i = 0; i < text.size(); i++)
            if (!(text[i] == sep && i > 0 && text[i - 1] == sep && !(flavor == PathFlavor::Windows && i == 1)))
                single += text[i];
        text = single;
    }
    if (text.empty())
        text = sourceFolder;
    const bool trailingSep = !text.empty() && text.back() == sep;
    if (names.size() == 1)
    {
        const std::wstring bare = trailingSep ? text.substr(0, text.size() - 1) : text;
        if (!bare.empty() && bare.find(sep) == std::wstring::npos && (flavor != PathFlavor::Windows || bare.find(L':') == std::wstring::npos) &&
            !PaneHasWildcard(bare))
            t.nextFocus = bare;
    }
    std::wstring path = text;
    std::wstring mask;
    {
        const size_t slash = path.rfind(sep);
        const std::wstring last = slash == std::wstring::npos ? path : path.substr(slash + 1);
        if (PaneHasWildcard(last))
        {
            mask = last;
            path = slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
            if (path.empty())
                path = sourceFolder;
        }
    }
    const int err = PathFullName(flavor, path, sourceFolder.c_str(), nullptr, nullptr, false, defaultDirForDrive);
    if (err != 0)
    {
        t.errorTextId = err;
        return t;
    }
    const int what = kind(path);
    if (what != 0 && sameItem && mask.empty() && !trailingSep && names.size() == 1 && PathLeaf(flavor, path) != names.front())
    {
        const std::optional<std::wstring> parent = PathParent(flavor, path);
        const std::wstring folder = PathTrimTrailingSeparators(flavor, sourceFolder);
        if (parent && *parent == folder && sameItem(PathJoin(flavor, folder, names.front()), path))
        {
            t.folder = *parent;
            t.mask = PathLeaf(flavor, path);
            t.renameInPlace = true;
            return t;
        }
    }
    if (what == 2)
    {
        const std::wstring leaf = PathLeaf(flavor, path);
        auto sameButCase = [](const std::wstring& a, const std::wstring& b) {
            if (a.size() != b.size())
                return false;
            for (size_t i = 0; i < a.size(); i++)
                if (std::towlower(a[i]) != std::towlower(b[i]))
                    return false;
            return true;
        };
        if (mask.empty() && !trailingSep && names.size() == 1 && sameButCase(leaf, names.front()))
        {
            const std::optional<std::wstring> parent = PathParent(flavor, path);
            if (parent && *parent == PathTrimTrailingSeparators(flavor, sourceFolder))
            {
                t.folder = *parent;
                if (leaf == names.front())
                {
                    t.mask = names.front();
                    t.copyToItself = true;
                    return t;
                }
                if (!sameItem && flavor == PathFlavor::Windows)
                {
                    t.mask = leaf;
                    t.renameInPlace = true;
                    return t;
                }
            }
        }
        t.folder = path;
        t.mask = mask.empty() ? L"*.*" : mask;
        return t;
    }
    if (what == 1)
    {
        if (!mask.empty() || trailingSep)
        {
            t.errorTextId = IDS_NOTARCHIVEPATH;
            return t;
        }
        const std::optional<std::wstring> parent = PathParent(flavor, path);
        t.folder = parent ? *parent : sourceFolder;
        t.mask = PathLeaf(flavor, path);
        t.askNonsense = names.size() > 1;
        t.copyToItself = names.size() == 1 && t.mask == names.front() &&
                         PathTrimTrailingSeparators(flavor, t.folder) == PathTrimTrailingSeparators(flavor, sourceFolder);
        return t;
    }
    std::wstring existing = path;
    std::vector<std::wstring> missing;
    while (kind(existing) == 0)
    {
        const std::optional<std::wstring> parent = PathParent(flavor, existing);
        if (!parent || *parent == existing)
        {
            t.errorTextId = IDS_PATHISINVALID;
            return t;
        }
        missing.insert(missing.begin(), PathLeaf(flavor, existing));
        existing = *parent;
    }
    if (kind(existing) == 1)
    {
        t.errorTextId = IDS_NOTARCHIVEPATH;
        return t;
    }
    if (mask.empty() && !trailingSep)
    {
        t.mask = missing.back();
        missing.pop_back();
        t.askNonsense = names.size() > 1;
    }
    else
        t.mask = mask.empty() ? L"*.*" : mask;
    t.folder = existing;
    for (const std::wstring& name : missing)
        t.folder = PathJoin(flavor, t.folder, name);
    if (!missing.empty())
        t.createFrom = PathJoin(flavor, existing, missing.front());
    return t;
}

inline std::wstring PaneCopyTargetName(const std::wstring& name, const std::wstring& mask)
{
    if (mask.empty() || mask == L"*.*" || mask == L"*")
        return name;
    if (PaneHasWildcard(mask))
        return MaskNameOwned(name.c_str(), mask.c_str());
    return mask;
}

enum class PaneCopyStep
{
    CreateFolder,
    CopyFile,
    Move,
    MoveCopy,
    DeleteFile,
    DeleteFolder,
    CopyDirTime,
    CreateLink,
    Convert,
};

struct PaneCopyItem
{
    PaneCopyStep step = PaneCopyStep::CopyFile;
    std::wstring source;
    std::wstring target;
    std::uint64_t size = 0;
    std::uint32_t attributes = 0;
    std::uint64_t time = 0;
};

enum class PaneSelfOperation
{
    None,
    CopyFileToItself,
    MoveFileToItself,
    MoveDirToItself,
};
template <class SamePath>
PaneSelfOperation PaneFindSelfOperation(const std::vector<PaneCopyItem>& plan, SamePath samePath, bool move = false)
{
    for (const PaneCopyItem& item : plan)
    {
        if (move && item.step == PaneCopyStep::CreateFolder && item.source == item.target)
            return PaneSelfOperation::MoveDirToItself;
        if (item.step == PaneCopyStep::CopyFile && samePath(item.source, item.target))
            return PaneSelfOperation::CopyFileToItself;
        if ((item.step == PaneCopyStep::Move || item.step == PaneCopyStep::MoveCopy) && item.source == item.target)
            return PaneSelfOperation::MoveFileToItself;
    }
    return PaneSelfOperation::None;
}

inline std::uint64_t PaneCopyWeight(const PaneCopyItem& item, bool folder)
{
    switch (item.step)
    {
    case PaneCopyStep::CopyFile:
    case PaneCopyStep::MoveCopy: return item.size < 4096 ? 4096 : item.size;
    case PaneCopyStep::CreateFolder: return 4096;
    case PaneCopyStep::Move: return folder ? 5050 : 6500;
    case PaneCopyStep::DeleteFile: return 2300;
    case PaneCopyStep::DeleteFolder: return 2400;
    case PaneCopyStep::CopyDirTime: return 500;
    case PaneCopyStep::CreateLink: return 2400;
    case PaneCopyStep::Convert: return item.size < 4096 ? 4096 : item.size;
    }
    return 0;
}

inline bool PaneNameLessNoCase(const std::wstring& a, const std::wstring& b)
{
    auto fold = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a' - L'A')) : c; };
    const size_t n = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; i++)
        if (fold(a[i]) != fold(b[i]))
            return fold(a[i]) < fold(b[i]);
    return a.size() < b.size();
}

inline bool PaneReadFolder(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder, std::vector<std::wstring>& names, DWORD& error)
{
    names.clear();
    error = ERROR_SUCCESS;
    WIN32_FIND_DATAW data;
    SalSetLastError(ERROR_FILE_NOT_FOUND);
    HANDLE find = fs.FindFirstFile(PathJoin(flavor, folder, L"*").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE)
        error = SalGetLastError();
    else
    {
        do
        {
            const std::wstring name = data.cFileName;
            if (name != L"." && name != L"..")
                names.push_back(name);
            SalSetLastError(ERROR_NO_MORE_FILES);
        } while (fs.FindNextFile(find, &data));
        error = SalGetLastError();
        fs.CloseFind(find);
    }
    std::stable_sort(names.begin(), names.end(), PaneNameLessNoCase);
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_NO_MORE_FILES)
        error = ERROR_SUCCESS;
    return error == ERROR_SUCCESS;
}
inline std::vector<std::wstring> PaneFolderEntries(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder)
{
    std::vector<std::wstring> names;
    DWORD error = ERROR_SUCCESS;
    PaneReadFolder(flavor, fs, folder, names, error);
    return names;
}

enum class PaneLinkChoice
{
    Follow,
    Clone,
    Cancel,
};

struct PaneCopyPlanHooks
{
    std::function<bool()> stop;
    std::function<PaneLinkChoice(const std::wstring& link)> followLink;
    std::function<bool(const std::wstring& folder, DWORD error)> listError;
    bool Stopped() const { return stop && stop(); }
};

inline bool PaneListFolder(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder, const PaneCopyPlanHooks& hooks,
                           std::vector<std::wstring>& names, bool* incomplete = nullptr)
{
    DWORD error = ERROR_SUCCESS;
    if (PaneReadFolder(flavor, fs, folder, names, error))
        return true;
    if (incomplete != nullptr)
        *incomplete = true;
    return !hooks.listError || hooks.listError(folder, error);
}

class PaneLeftBehind
{
public:
    void Add(PathFlavor flavor, std::wstring path)
    {
        while (kept_.insert(path).second)
        {
            const std::optional<std::wstring> parent = PathParent(flavor, path);
            if (!parent || *parent == path)
                return;
            path = *parent;
        }
    }
    bool Keeps(const std::wstring& source) const { return kept_.count(source) != 0; }

private:
    std::set<std::wstring> kept_;
};

inline bool PaneCopyPlan(PathFlavor flavor, IFileSystem& fs, const std::wstring& sourceFolder,
                         const std::vector<std::wstring>& names, const std::wstring& targetFolder, const std::wstring& mask,
                         std::vector<PaneCopyItem>& plan, std::wstring& failedPath, DWORD& error,
                         const PaneCopyOptions& options = PaneCopyOptions(), const PaneCopyFilter& filter = PaneCopyFilter(),
                         const PaneCopyPlanHooks& hooks = PaneCopyPlanHooks(), bool* leftOut = nullptr)
{
    const auto left = [leftOut] {
        if (leftOut != nullptr)
            *leftOut = true;
    };
    std::function<bool(const std::wstring&, const std::wstring&, bool&)> add = [&](const std::wstring& source,
                                                                                    const std::wstring& target, bool& emitted) {
        if (hooks.Stopped())
        {
            failedPath.clear();
            return false;
        }
        const DWORD attributes = fs.GetFileAttributes(source.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
        {
            failedPath = source;
            error = SalGetLastError();
            return false;
        }
        if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        {
            PaneCopyItem item;
            item.step = PaneCopyStep::CopyFile;
            item.source = source;
            item.target = target;
            item.attributes = attributes;
            FileInfo info{};
            if (fs.GetFileInfo(source.c_str(), info).success)
                item.size = info.size;
            if (filter.Active() && !filter.Accepts(PathLeaf(flavor, source), attributes, item.size, info.lastWriteTime))
            {
                left();
                return true;
            }
            plan.push_back(item);
            emitted = true;
            return true;
        }
        if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && hooks.followLink)
        {
            switch (hooks.followLink(source))
            {
            case PaneLinkChoice::Cancel: failedPath.clear(); return false;
            case PaneLinkChoice::Clone:
                plan.push_back({PaneCopyStep::CreateLink, source, target, 0, attributes});
                emitted = true;
                return true;
            case PaneLinkChoice::Follow: break;
            }
        }
        const size_t created = plan.size();
        plan.push_back({PaneCopyStep::CreateFolder, source, target, 0, attributes});
        bool inside = false, incomplete = false;
        std::vector<std::wstring> children;
        if (!PaneListFolder(flavor, fs, source, hooks, children, &incomplete))
        {
            failedPath.clear();
            return false;
        }
        if (incomplete)
            left();
        for (const std::wstring& child : children)
            if (!add(PathJoin(flavor, source, child), PathJoin(flavor, target, child), inside))
                return false;
        if (options.skipEmptyDirs && !inside)
        {
            plan.resize(created);
            left();
            return true;
        }
        if (options.preserveDirTime)
        {
            FileInfo info{};
            fs.GetFileInfo(source.c_str(), info);
            PaneCopyItem time{PaneCopyStep::CopyDirTime, source, target, 0, 0};
            time.time = info.lastWriteTime;
            plan.push_back(time);
        }
        emitted = true;
        return true;
    };
    for (const std::wstring& name : names)
    {
        bool emitted = false;
        if (!add(PathJoin(flavor, sourceFolder, name), PathJoin(flavor, targetFolder, PaneCopyTargetName(name, mask)), emitted))
            return false;
    }
    return true;
}

inline bool PaneDeletePlan(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder, const std::vector<std::wstring>& names,
                           std::vector<PaneCopyItem>& plan, std::wstring& failedPath, DWORD& error,
                           const std::vector<std::wstring>* skipped = nullptr)
{
    std::function<bool(const std::wstring&, bool&)> add = [&](const std::wstring& path, bool& whole) {
        whole = true;
        if (skipped != nullptr && std::find(skipped->begin(), skipped->end(), path) != skipped->end())
        {
            whole = false;
            return true;
        }
        const DWORD attributes = fs.GetFileAttributes(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
        {
            failedPath = path;
            error = SalGetLastError();
            return false;
        }
        const bool directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const bool link = (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        if (!directory || (link && flavor != PathFlavor::Windows))
        {
            plan.push_back({PaneCopyStep::DeleteFile, path, std::wstring(), 0, attributes});
            return true;
        }
        if (!link)
            for (const std::wstring& child : PaneFolderEntries(flavor, fs, path))
            {
                bool childWhole = true;
                if (!add(PathJoin(flavor, path, child), childWhole))
                    return false;
                whole = whole && childWhole;
            }
        if (whole)
            plan.push_back({PaneCopyStep::DeleteFolder, path, std::wstring(), 0, attributes});
        return true;
    };
    for (const std::wstring& name : names)
    {
        bool whole = true;
        if (!add(PathJoin(flavor, folder, name), whole))
            return false;
    }
    return true;
}

struct PaneDeleteAsk
{
    bool hidden = false;
    std::wstring path;
};

inline std::vector<PaneDeleteAsk> PaneDeleteAsks(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder,
                                                           const std::vector<std::wstring>& names, bool nonEmpty, bool hidden)
{
    std::vector<PaneDeleteAsk> asked;
    if (!nonEmpty && !hidden)
        return asked;
    std::function<void(const std::wstring&, int)> walk = [&](const std::wstring& path, int depth) {
        const DWORD attributes = fs.GetFileAttributes(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
            (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            return;
        if (hidden && (attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
            asked.push_back({true, path});
        const std::vector<std::wstring> children = PaneFolderEntries(flavor, fs, path);
        if (nonEmpty && depth == 0 && !children.empty())
            asked.push_back({false, path});
        for (const std::wstring& child : children)
            walk(PathJoin(flavor, path, child), depth + 1);
    };
    for (const std::wstring& name : names)
        walk(PathJoin(flavor, folder, name), 0);
    return asked;
}

inline bool PaneDeleteUnder(PathFlavor flavor, const std::wstring& path, const std::wstring& folder)
{
    if (path == folder)
        return true;
    const wchar_t separator = flavor == PathFlavor::Windows ? L'\\' : L'/';
    const std::wstring prefix = folder.empty() || folder.back() == separator ? folder : folder + separator;
    return path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0;
}

inline bool PaneMoveTreePlan(PathFlavor flavor, IFileSystem& fs, const std::wstring& sourceFolder,
                             const std::vector<std::wstring>& names, const std::wstring& targetFolder, const std::wstring& mask,
                             bool sameVolume, std::vector<PaneCopyItem>& plan, std::wstring& failedPath, DWORD& error,
                             const PaneCopyOptions& options = PaneCopyOptions(), const PaneCopyFilter& filter = PaneCopyFilter(),
                             const PaneCopyPlanHooks& hooks = PaneCopyPlanHooks())
{
    std::function<bool(const std::wstring&, const std::wstring&, bool&, bool&)> add =
        [&](const std::wstring& source, const std::wstring& target, bool& emitted, bool& movedAll) {
            if (hooks.Stopped())
            {
                failedPath.clear();
                return false;
            }
            const DWORD attributes = fs.GetFileAttributes(source.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES)
            {
                failedPath = source;
                error = SalGetLastError();
                return false;
            }
            const bool directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            const bool link = (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            if (!directory)
            {
                PaneCopyItem item{sameVolume ? PaneCopyStep::Move : PaneCopyStep::MoveCopy, source, target, 0, attributes};
                FileInfo info{};
                const bool haveInfo = (!sameVolume || filter.Active()) && fs.GetFileInfo(source.c_str(), info).success;
                if (filter.Active() && !filter.Accepts(PathLeaf(flavor, source), attributes, haveInfo ? info.size : 0, info.lastWriteTime))
                {
                    movedAll = false;
                    return true;
                }
                if (!sameVolume && haveInfo)
                    item.size = info.size;
                plan.push_back(item);
                emitted = true;
                return true;
            }
            if (sameVolume && options.AllowFolderRename() && (link || fs.GetFileAttributes(target.c_str()) == INVALID_FILE_ATTRIBUTES))
            {
                plan.push_back({PaneCopyStep::Move, source, target, 0, attributes});
                emitted = true;
                return true;
            }
            if (link)
            {
                const std::optional<std::wstring> parent = PathParent(flavor, source);
                const std::optional<std::wstring> targetParent = PathParent(flavor, target);
                const size_t before = plan.size();
                bool leftOut = false;
                if (!parent || !targetParent ||
                    !PaneCopyPlan(flavor, fs, *parent, {PathLeaf(flavor, source)}, *targetParent, PathLeaf(flavor, target), plan,
                                  failedPath, error, options, filter, hooks, &leftOut))
                    return false;
                if (plan.size() == before || leftOut)
                {
                    movedAll = false;
                    emitted = emitted || plan.size() != before;
                    return true;
                }
                plan.push_back({flavor == PathFlavor::Windows ? PaneCopyStep::DeleteFolder : PaneCopyStep::DeleteFile, source, std::wstring(),
                                0, attributes});
                emitted = true;
                return true;
            }
            const size_t created = plan.size();
            plan.push_back({PaneCopyStep::CreateFolder, source, target, 0, attributes});
            bool inside = false, incomplete = false;
            std::vector<std::wstring> children;
            if (!PaneListFolder(flavor, fs, source, hooks, children, &incomplete))
            {
                failedPath.clear();
                return false;
            }
            bool all = !incomplete;
            for (const std::wstring& child : children)
                if (!add(PathJoin(flavor, source, child), PathJoin(flavor, target, child), inside, all))
                    return false;
            if (options.skipEmptyDirs && !inside)
            {
                plan.resize(created);
                movedAll = false;
                return true;
            }
            if (options.preserveDirTime)
            {
                FileInfo info{};
                fs.GetFileInfo(source.c_str(), info);
                PaneCopyItem time{PaneCopyStep::CopyDirTime, source, target, 0, 0};
                time.time = info.lastWriteTime;
                plan.push_back(time);
            }
            if (all)
                plan.push_back({PaneCopyStep::DeleteFolder, source, target, 0, attributes});
            else
                movedAll = false;
            emitted = true;
            return true;
        };
    for (const std::wstring& name : names)
    {
        bool emitted = false, movedAll = true;
        if (!add(PathJoin(flavor, sourceFolder, name), PathJoin(flavor, targetFolder, PaneCopyTargetName(name, mask)), emitted, movedAll))
            return false;
    }
    return true;
}
