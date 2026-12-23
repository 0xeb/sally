// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Copying a panel's items to a typed target, toolkit-neutral: what native's FilesAction(atCopy)
// decides from the Copy dialog's text (SalParsePathW, SalSplitWindowsPathOwnedW) and the plan its
// script builder makes for a disk to disk copy (BuildScriptMain: a folder created, then what is in
// it, all of it read before anything is created). Running the plan, its questions and its messages
// are the caller's.
//
// The target: relative to the source panel's folder; an existing folder (with or without its
// separator, with a mask: the dialog's "...\*.*") takes the items under their names; a new name
// (no wildcard, no separator after it) copies the one item under it; "name\" is a new folder to
// create; a wildcard in the last part renames the items through it ("*.bak"); the missing folders
// before it are created (after the caller's question). Several items onto one new or existing
// name is native's "nonsense" question first.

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
    int errorTextId = 0;        // the target cannot be used (IDS_*): the dialog again
    std::wstring folder;        // where the items go
    std::wstring mask;          // "*.*" (their names), a wildcard mask, or the one item's new name
    std::wstring createFrom;    // the first missing folder ("" when none is missing)
    bool askNonsense = false;   // several items onto one name: native asks first (IDS_MOVECOPY_NONSENSE)
    bool copyToItself = false;  // the one item onto itself ("Cannot copy a file to itself.")
    bool renameInPlace = false; // the one item itself, named in another case (sameItem): a move renames it,
                                // a copy would land on itself
    std::wstring nextFocus;     // the source panel's row to focus afterwards (a typed single name)
};

inline bool PaneHasWildcard(const std::wstring& text)
{
    return text.find_first_of(L"*?") != std::wstring::npos;
}

// what a path is on the disk: 0 nothing, 1 a file, 2 a folder
using PaneCopyKind = std::function<int(const std::wstring& path)>;

// The Copy dialog's text read against the source folder and the selection ('names': the items'
// names, 'sourceFolder' their folder). 'sameItem' (optional): whether a typed path that exists is the
// selected item itself, named in another case - a volume that does not tell the two apart (macOS's
// APFS) finds "Sub" where "sub" is, and that is a rename in place, not a move into the folder.
// Without it a Windows path's folder named in another case is that folder (its names fold the case).
inline PaneCopyTarget PaneCopyResolveTarget(PathFlavor flavor, const std::wstring& typed, const std::wstring& sourceFolder,
                                            const std::vector<std::wstring>& names, const PaneCopyKind& kind,
                                            const std::function<std::wstring(wchar_t)>& defaultDirForDrive,
                                            const std::function<bool(const std::wstring& item, const std::wstring& typed)>& sameItem = {})
{
    PaneCopyTarget t;
    const wchar_t sep = PathSeparator(flavor);
    // '/' read as '\', doubled separators one (a Windows path's); empty: the source folder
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
    // a typed name without a separator (or with only a trailing one) is the row to focus later
    if (names.size() == 1)
    {
        const std::wstring bare = trailingSep ? text.substr(0, text.size() - 1) : text;
        if (!bare.empty() && bare.find(sep) == std::wstring::npos && (flavor != PathFlavor::Windows || bare.find(L':') == std::wstring::npos) &&
            !PaneHasWildcard(bare))
            t.nextFocus = bare;
    }
    // a wildcard in the last part is the mask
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
            // the item itself, its name in another case: renamed in place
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
                    // the item's own name in its own folder: a copy onto itself
                    t.mask = names.front();
                    t.copyToItself = true;
                    return t;
                }
                // the folder's own name in another case, the folder itself: a rename in place
                // (SalSplitGeneralPath, sally_path_validation.cpp:862-881), not a move into it; with
                // 'sameItem' decided above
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
        // an existing file: the one item copied over it (the overwrite question comes with the copy)
        const std::optional<std::wstring> parent = PathParent(flavor, path);
        t.folder = parent ? *parent : sourceFolder;
        t.mask = PathLeaf(flavor, path);
        t.askNonsense = names.size() > 1;
        t.copyToItself = names.size() == 1 && t.mask == names.front() &&
                         PathTrimTrailingSeparators(flavor, t.folder) == PathTrimTrailingSeparators(flavor, sourceFolder);
        return t;
    }
    // nothing there: the longest existing part of the path, the rest to create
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
        t.errorTextId = IDS_NOTARCHIVEPATH; // a file inside the path
        return t;
    }
    if (mask.empty() && !trailingSep)
    {
        // the last part is the new name, the rest folders to create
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

// A top-level item's name at the target: its own ("*.*"), through a wildcard mask, or the new name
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
    CreateFolder, // ocCreateDir
    CopyFile,     // ocCopyFile
    Move,         // a move's item renamed into place (ocMoveFile, ocMoveDir on one volume)
    MoveCopy,     // a move's file to another volume: copied, then its source deleted (DoMoveFile's DoCopyFile)
    DeleteFile,   // a delete's file (ocDeleteFile; a link to a folder on POSIX too)
    DeleteFolder, // a delete's folder, its contents gone first (ocDeleteDir; a Windows link: ocDeleteDirLink)
    CopyDirTime,  // a folder the operation created given its source's last write time (ocCopyDirTime)
    CreateLink,   // a link to a folder copied as the link itself (ocCreateDirLink: its clone at the target)
    Convert,      // a file converted in place (ocConvert: common/PaneConvert.h)
};

struct PaneCopyItem
{
    PaneCopyStep step = PaneCopyStep::CopyFile;
    std::wstring source;
    std::wstring target;
    std::uint64_t size = 0;
    std::uint32_t attributes = 0; // a copied file's (op->Attr, given to its copy); a delete's: hidden or
                                  // system asks first, a link is removed as itself
    std::uint64_t time = 0;       // CopyDirTime: the source folder's last write time (op->DirTime; SalFileTimeValue)
};

// BuildScript's refusal of a file landing on itself: the whole operation is refused when any file of
// the plan would be copied onto itself ("Cannot copy a file to itself.", AreSourceAndTargetSamePath:
// as the platform names files) or moved onto itself (AreSourceAndTargetExactlySamePath: a case-only
// rename is a real move). An empty target, or the source folder typed, leads there.
enum class PaneSelfOperation
{
    None,
    CopyFileToItself, // IDS_CANNOTCOPYFILETOITSELF
    MoveFileToItself, // IDS_CANNOTMOVEFILETOITSELF
    MoveDirToItself,  // IDS_CANNOTMOVEDIRTOITSELF: a folder moved into the folder that holds it
};
template <class SamePath>
PaneSelfOperation PaneFindSelfOperation(const std::vector<PaneCopyItem>& plan, SamePath samePath, bool move = false)
{
    for (const PaneCopyItem& item : plan)
    {
        // a move's folder "created" where it already is: itself (its contents onto themselves, then the
        // folder removed - an empty one would simply be deleted)
        if (move && item.step == PaneCopyStep::CreateFolder && item.source == item.target)
            return PaneSelfOperation::MoveDirToItself;
        if (item.step == PaneCopyStep::CopyFile && samePath(item.source, item.target))
            return PaneSelfOperation::CopyFileToItself;
        if ((item.step == PaneCopyStep::Move || item.step == PaneCopyStep::MoveCopy) && item.source == item.target)
            return PaneSelfOperation::MoveFileToItself;
    }
    return PaneSelfOperation::None;
}

// What an item weighs in the operation's progress (COperation::Size, worker.h's estimates of the
// worker's time): a file copied (or moved by a copy) its size, at least COPY_MIN_FILE_SIZE; a folder
// made CREATE_DIR_SIZE; a file renamed MOVE_FILE_SIZE, a folder MOVE_DIR_SIZE; a folder removed
// DELETE_DIR_SIZE
inline std::uint64_t PaneCopyWeight(const PaneCopyItem& item, bool folder)
{
    switch (item.step)
    {
    case PaneCopyStep::CopyFile:
    case PaneCopyStep::MoveCopy: return item.size < 4096 ? 4096 : item.size;
    case PaneCopyStep::CreateFolder: return 4096;
    case PaneCopyStep::Move: return folder ? 5050 : 6500;
    case PaneCopyStep::DeleteFile: return 2300;   // DELETE_FILE_SIZE
    case PaneCopyStep::DeleteFolder: return 2400; // DELETE_DIR_SIZE, DELETE_DIRLINK_SIZE
    case PaneCopyStep::CopyDirTime: return 500;   // CHATTRS_FILE_SIZE
    case PaneCopyStep::CreateLink: return 2400;   // CREATE_DIRLINK_SIZE
    case PaneCopyStep::Convert: return item.size < 4096 ? 4096 : item.size; // CONVERT_MIN_FILE_SIZE
    }
    return 0;
}

// _wcsicmp in the C locale (ASCII letters folded): the order BuildScript takes a folder's entries in
inline bool PaneNameLessNoCase(const std::wstring& a, const std::wstring& b)
{
    auto fold = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a' - L'A')) : c; };
    const size_t n = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; i++)
        if (fold(a[i]) != fold(b[i]))
            return fold(a[i]) < fold(b[i]);
    return a.size() < b.size();
}

// a folder's entries (no "." and ".."), in BuildScript's order (EnumerateDirectoryEntries). False when the folder
// could not be read, or not to its end: 'names' holds what was read, 'error' why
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

// The answer about a link to a folder (SnapshotLinkContentPrompt: Yes/All follow it, Skip/Skip All copy the
// link itself, Cancel stops the build)
enum class PaneLinkChoice
{
    Follow,
    Clone,
    Cancel,
};

// What the caller lends the build of a plan (BuildScript's callbacks): 'stop' is polled before each item
// (SnapshotCancelPoll: the wait window's Esc; true ends the build, the plan false with no failed path);
// 'followLink' is asked about each link to a folder the copy meets (AskLinkContent; without it a link is
// followed, as what it points to); 'listError' is asked about each folder that cannot be read
// (SnapshotListDirErrorPrompt: true goes on with what was read of it, false stops the build)
struct PaneCopyPlanHooks
{
    std::function<bool()> stop;
    std::function<PaneLinkChoice(const std::wstring& link)> followLink;
    std::function<bool(const std::wstring& folder, DWORD error)> listError;
    bool Stopped() const { return stop && stop(); }
};

// A folder's entries for a plan, the hooks asked when it cannot be read: false stops the plan. 'incomplete' is set
// when something in the folder stays unknown, so nothing may be removed on its account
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

// The sources a move left where they were (skipped, failed), with every folder above them: a source folder, or the
// link a followed copy came through, is removed only when nothing in it was left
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

// BuildDirectoryTree for a disk to disk copy: each item's folder created, then what is in it in
// _wcsicmp order (read now, before anything is created: a folder copied into itself is taken as it
// was), a file copied; a link to a file copied as what it points to (CopyFile), a link to a folder asked
// about (the hooks' followLink: followed, or copied as itself). With the Copy dialog's options
// (CCriteriaData): a file the filter rejects is left out (FilterAcceptsFile: files only, a selected
// one too); a folder in which nothing was put is left out with SkipEmptyDirs (its ocCreateDir
// deleted); with PreserveDirTime the folder's last write time is set after what it holds
// (AddDirectoryTimeOperation). A folder that cannot be read is the hooks' question. False when an item
// cannot be read (its path, its error), or when the hooks stopped it (no path). 'leftOut' is set when
// something of the sources is not in the plan (the filter, an empty folder, a folder not read).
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
            // a junction, a directory symbolic link (on POSIX a symbolic link to a folder): asked
            switch (hooks.followLink(source))
            {
            case PaneLinkChoice::Cancel: failedPath.clear(); return false;
            case PaneLinkChoice::Clone:
                plan.push_back({PaneCopyStep::CreateLink, source, target, 0, attributes});
                emitted = true;
                return true;
            case PaneLinkChoice::Follow: break; // an ordinary folder from here on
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

// BuildScript for a delete for good: each item at its place in the selection; a folder's entries in
// _wcsicmp order, each a file deleted or a folder emptied the same way, then the folder itself; a
// link (a reparse point) removed as itself, never followed - on POSIX a link is a file to unlink,
// on Windows a link to a folder a directory to remove. False when a folder cannot be read (its path,
// its error).
// 'skipped': folders the questions below were answered No for - left with their contents, and so are the
// folders holding them (BuildDirectoryTree: "do not delete this directory, nor let the parent remove itself")
inline bool PaneDeletePlan(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder, const std::vector<std::wstring>& names,
                           std::vector<PaneCopyItem>& plan, std::wstring& failedPath, DWORD& error,
                           const std::vector<std::wstring>* skipped = nullptr)
{
    // 'whole': false once something under the path stays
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

// The questions a delete for good asks while its script is built (BuildDirectoryTree with
// CnfrmSHDirDel and CnfrmNEDirDel), in the walk's order: for each folder (never a link), first "a hidden or
// system folder" at any depth ('hidden'), then, for a folder of the selection only, "not empty" when it holds
// anything ('hidden' false). The caller asks them in turn (Yes deletes, No skips the folder - and, so,
// every question under it -, Cancel stops) and builds PaneDeletePlan with the folders skipped.
struct PaneDeleteAsk
{
    bool hidden = false; // IDS_DELETESHDIR; else IDS_NONEMPTYDIRDELCONFIRM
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

// Whether 'path' is 'folder' or inside it (a question under a folder already skipped is not asked)
inline bool PaneDeleteUnder(PathFlavor flavor, const std::wstring& path, const std::wstring& folder)
{
    if (path == folder)
        return true;
    const wchar_t separator = flavor == PathFlavor::Windows ? L'\\' : L'/';
    const std::wstring prefix = folder.empty() || folder.back() == separator ? folder : folder + separator;
    return path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0;
}

// BuildScript for a move: an item renamed into place when it can be (a file on the same volume; a
// folder whose target does not exist, a link) - a folder only while the options let a folder be
// moved whole (no filter, no SkipEmptyDirs, no permissions copied: the fast directory move); to
// another volume a file is copied, then its source deleted (MoveCopy). A folder that is not renamed
// is created there (an existing one merged), its entries in _wcsicmp order moved the same way, then
// its last write time set (PreserveDirTime), then the source folder removed when everything in it
// went (a file the filter left, a folder left out keeps it) - after its contents, before the end its
// creation's Skip jumps to. A folder in which nothing was put is left out with SkipEmptyDirs. A link
// to a folder that cannot be renamed is copied as what it points to, then removed itself (native
// clones the link object), unless something behind it was left out. A folder that cannot be read is the
// hooks' question, and stays. False when an item cannot be read (its path, its error), or when the hooks
// stopped it (no path).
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
                    movedAll = false; // not all of it is copied: the link stays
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
