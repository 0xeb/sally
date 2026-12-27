// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A path typed into Change Directory, or given by a command (Open in the Other Panel, a link's
// target), made into what the panel shows, toolkit-neutral:
// - PostProcessPathFromUserW: the typed text cleaned (spaces and one pair of quotes around it, a
//   file: URL made a path, the environment's %variables% expanded); a plugin path ("fs:...") is
//   left as typed; a share (common/SmbLocation.h) told apart from both: an smb: URL made a UNC path on
//   Windows, an smb: URL or a UNC path given as its parts on Linux and macOS;
// - the disk part of CFilesWindow::ChangeDir: the separators (Windows: '/' made '\', doubled ones
//   removed), the full path from the panel's folder (common/PathFullName.h), then each name looked
//   up on the disk in turn: its case as the disk spells it, a folder shown, a file focused in its
//   folder, a file followed by more path refused, a missing or unreadable name reported with the
//   path up to it (the text the dialog shows again). A name the user cannot read is passed over
//   when a later one can be.
// The disk is asked through the caller's lookups.

#include "HistoryList.h"
#include "PathFullName.h"
#include "PathModel.h"
#include "SalWinTypes.h"
#include "SmbLocation.h"
#include "texts.rh2"

#include <cstdint>
#include <functional>
#include <string>

constexpr int ChangeDirHistorySize = 20; // CHANGEDIR_HISTORY_SIZE

// The folder button's menu (TrackDirectoryMenu) and the box's keys (OnDirectoryKeyDownW): the commands'
// ids (DIRECTORY_COMMAND_*): Browse... (Ctrl+B), the left and the right panel's path (Ctrl+[, Ctrl+]),
// the hot paths from 5 (Ctrl+1 .. Ctrl+0 the first ten)
constexpr unsigned ChangeDirMenuBrowse = 1;
constexpr unsigned ChangeDirMenuLeft = 3;
constexpr unsigned ChangeDirMenuRight = 4;
constexpr unsigned ChangeDirMenuHotPath = 5;
constexpr unsigned ChangeDirMenuHotPathLast = 34;

// IsFileURLPathW: "file:" after leading white space, any case
inline bool ChangeDirIsFileUrl(const std::wstring& text)
{
    size_t s = 0;
    while (s < text.size() && text[s] <= L' ')
        s++;
    if (text.size() - s < 5 || text[s + 4] != L':')
        return false;
    const wchar_t* file = L"file";
    for (size_t i = 0; i < 4; i++)
        if (static_cast<wchar_t>(std::towlower(text[s + i])) != file[i])
            return false;
    return true;
}

// IsPluginFSPath: "name:..." after leading white space, the name two or more of a-z, 0-9, '_', '-'
// and '+' (any case); 'fsName' gets the name
inline bool ChangeDirIsPluginPath(const std::wstring& text, std::wstring* fsName = nullptr)
{
    size_t start = 0;
    while (start < text.size() && text[start] >= 1 && text[start] <= L' ')
        start++;
    size_t name = start;
    while (name < text.size())
    {
        const wchar_t c = static_cast<wchar_t>(std::towlower(text[name]));
        if (!((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'-' || c == L'+'))
            break;
        name++;
    }
    if (name < text.size() && text[name] == L':' && name - start >= 2)
    {
        if (fsName != nullptr)
            fsName->assign(text, start, name - start);
        return true;
    }
    return false;
}

enum class ChangeDirPrepared
{
    Ok,         // 'text' is a path to resolve
    PluginPath, // a plugin file system's path, as typed
    InvalidUrl, // a file: URL that names no path ("The path is invalid.")
    Failed,     // the variables could not be expanded (nothing is shown)
    Share,      // a share to connect to (Linux and macOS), in 'share'
};

struct ChangeDirTextServices
{
    std::function<bool(const std::wstring& url, std::wstring& path)> pathFromFileUrl; // IPathService::QueryPathFromFileUrl
    std::function<bool(const std::wstring& text, std::wstring& expanded)> expandVariables; // ExpandEnvironmentStrings
    // Linux and macOS only (the Windows build keeps native's %NAME% alone): a variable's value, false when it is
    // not set; with it a leading '~' and $NAME / ${NAME} are expanded after the %NAME% ones (ChangeDirExpandPosix)
    std::function<bool(const std::wstring& name, std::wstring& value)> posixVariable;
};

// A shell's expansions of a typed path on Linux and macOS: a leading "~" (alone or before '/') as $HOME, then
// each $NAME and ${NAME} (NAME a letter or '_', then letters, digits, '_') as the variable's value; a variable that
// is not set is left as typed, as %NAME% is; a value is not expanded again
inline std::wstring ChangeDirExpandPosix(const std::wstring& text,
                                         const std::function<bool(const std::wstring& name, std::wstring& value)>& variable)
{
    auto nameStart = [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'_'; };
    auto nameChar = [&nameStart](wchar_t c) { return nameStart(c) || (c >= L'0' && c <= L'9'); };
    std::wstring out;
    size_t i = 0;
    std::wstring value;
    if (!text.empty() && text[0] == L'~' && (text.size() == 1 || text[1] == L'/') && variable(L"HOME", value))
    {
        out = value;
        i = 1;
    }
    while (i < text.size())
    {
        if (text[i] == L'$' && i + 1 < text.size())
        {
            size_t nameAt = i + 1, nameEnd = nameAt;
            bool braced = text[nameAt] == L'{';
            if (braced)
                nameAt++;
            nameEnd = nameAt;
            if (nameEnd < text.size() && nameStart(text[nameEnd]))
                while (nameEnd < text.size() && nameChar(text[nameEnd]))
                    nameEnd++;
            const bool closed = !braced || (nameEnd < text.size() && text[nameEnd] == L'}');
            if (nameEnd > nameAt && closed && variable(text.substr(nameAt, nameEnd - nameAt), value))
            {
                out += value;
                i = nameEnd + (braced ? 1 : 0);
                continue;
            }
        }
        out += text[i++];
    }
    return out;
}

// PostProcessPathFromUserW. 'share' (Linux and macOS): an smb: URL or a UNC path is given there as its parts and
// 'text' loses the URL's password; without it (Windows) an smb: URL is made a UNC path, which the system connects
inline ChangeDirPrepared ChangeDirPrepareText(std::wstring& text, const ChangeDirTextServices& services, SmbLocation* share = nullptr)
{
    if (share == nullptr)
    {
        // no variables in a URL: a '%' of the decoded name is the name's own
        const SmbParse parsed = SmbUrlToUnc(text);
        if (parsed != SmbParse::NotSmb)
            return parsed == SmbParse::Ok ? ChangeDirPrepared::Ok : ChangeDirPrepared::InvalidUrl;
    }
    else
    {
        std::wstring name = text;
        while (!name.empty() && name.back() <= L' ')
            name.pop_back();
        size_t from = 0;
        while (from < name.size() && name[from] <= L' ')
            from++;
        name.erase(0, from);
        if (name.size() >= 2 && name.front() == L'"' && name.back() == L'"')
            name = name.substr(1, name.size() - 2);
        if (SmbIsUrl(name))
            name = SmbTrimUrl(name); // a quote or a space left over: a share's URL all the same
        SmbParse parsed = SmbParseUrl(name, *share);
        if (parsed == SmbParse::NotSmb && SmbIsUnc(name))
        {
            // %NAME% as on Windows; a '$' is the share's own ("C$")
            std::wstring expanded;
            if (services.expandVariables && services.expandVariables(name, expanded))
                name = expanded.c_str();
            parsed = SmbParseUnc(name, *share);
        }
        if (parsed != SmbParse::NotSmb)
        {
            text = SmbWithoutPassword(name);
            return parsed == SmbParse::Ok ? ChangeDirPrepared::Share : ChangeDirPrepared::InvalidUrl;
        }
        text = SmbWithoutPassword(text); // "smb:/user:password@host" is shown in an error as well
    }
    if (!ChangeDirIsFileUrl(text) && ChangeDirIsPluginPath(text))
        return ChangeDirPrepared::PluginPath;
    size_t start = 0, end = text.size(); // TrimSpacesFromBothSidesW
    while (start < end && text[start] <= L' ')
        start++;
    while (end > start && text[end - 1] <= L' ')
        end--;
    text = text.substr(start, end - start);
    if (text.size() >= 2 && text.front() == L'"' && text.back() == L'"') // CutDoubleQuotesFromBothSidesW
        text = text.substr(1, text.size() - 2);
    if (ChangeDirIsFileUrl(text))
    {
        std::wstring local;
        if (!services.pathFromFileUrl || !services.pathFromFileUrl(text, local))
            return ChangeDirPrepared::InvalidUrl;
        text.swap(local);
    }
    else if (ChangeDirIsPluginPath(text))
        return ChangeDirPrepared::PluginPath;
    if (services.expandVariables)
    {
        std::wstring expanded;
        if (!services.expandVariables(text, expanded))
            return ChangeDirPrepared::Failed;
        text = expanded.c_str();
    }
    if (services.posixVariable)
        text = ChangeDirExpandPosix(text, services.posixVariable);
    return ChangeDirPrepared::Ok;
}

// The disk, as the walk asks it
struct ChangeDirLookup
{
    bool found = false;
    std::uint32_t attributes = 0; // the entry's (FILE_ATTRIBUTE_*)
    std::wstring name;            // its name as the disk spells it
    std::uint32_t error = 0;      // not found: why (a Win32 error code)
};

struct ChangeDirDisk
{
    std::function<ChangeDirLookup(const std::wstring& path)> find; // FindFirstFile of the path itself
    std::function<bool(const std::wstring& folder)> listable;      // FindFirstFile of folder\*.* succeeds
    std::function<std::uint32_t(const std::wstring& path)> attributes; // GetFileAttributes (INVALID_FILE_ATTRIBUTES)
    std::function<std::wstring(wchar_t)> defaultDirForDrive;         // a drive letter's remembered folder ("C:dir")
    std::function<bool(const std::wstring& file)> isArchive;         // PackIsArchive (none: no archives)
};

enum class ChangeDirOutcome
{
    Nothing,     // an empty text: nothing happens
    Folder,      // 'path' is shown (the panel's own move cuts a part that went since)
    FileFocused, // 'path' is shown with 'focusName' focused
    Archive,     // the archive 'path' is opened at 'archivePath' inside it (ChangePathToArchive)
    Error,       // "Error Changing Directory": 'path' and the reason ('textId', else the system's text of 'error')
};

struct ChangeDirTarget
{
    ChangeDirOutcome outcome = ChangeDirOutcome::Nothing;
    std::wstring path;
    std::wstring focusName;
    std::wstring archivePath; // Archive: the path inside the archive as typed after its name
    int textId = 0;
    std::uint32_t error = 0;
};

namespace change_dir_detail
{
inline bool NotFound(std::uint32_t error)
{
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_BAD_PATHNAME ||
           error == ERROR_INVALID_NAME;
}

// AppendNextPathComponentW: the name after path[end] (a separator) appended to 'copy' with the
// written separator; 'end' moves to the separator after it (or the end); the separator's index in
// 'copy' returned
inline size_t AppendNext(PathFlavor flavor, const std::wstring& path, size_t& end, std::wstring& copy)
{
    size_t next = end + 1;
    while (next < path.size() && !IsPathSeparator(flavor, path[next]))
        next++;
    const size_t at = copy.size();
    copy += PathSeparator(flavor);
    copy.append(path, end + 1, next - end - 1);
    end = next;
    return at;
}
}

// The separators as ChangeDir leaves them: Windows SlashesToBackslashesAndRemoveDups ('/' made '\',
// a separator after a separator dropped, except the second of a UNC path's two); POSIX the same
// for '/' (the Linux build's own rule: "//" names the same folder as "/")
inline void ChangeDirFixSeparators(PathFlavor flavor, std::wstring& path)
{
    const wchar_t sep = PathSeparator(flavor);
    size_t write = 0;
    for (wchar_t ch : path)
    {
        if (IsPathSeparator(flavor, ch))
            ch = sep;
        if (ch == sep && write > (flavor == PathFlavor::Windows ? 1u : 0u) && path[write - 1] == sep)
            continue;
        path[write++] = ch;
    }
    path.resize(write);
}

// CFilesWindow::ChangeDir for a disk path ('path' cleaned already; 'currentPath' the panel's folder, the
// base of a relative path)
inline ChangeDirTarget ChangeDirResolve(PathFlavor flavor, std::wstring path, const std::wstring& currentPath,
                                        const ChangeDirDisk& disk)
{
    using namespace change_dir_detail;
    ChangeDirTarget target;
    ChangeDirFixSeparators(flavor, path);
    const std::function<std::wstring(wchar_t)> noDrive = [](wchar_t) { return std::wstring(); };
    const int err = PathFullName(flavor, path, currentPath.empty() ? nullptr : currentPath.c_str(), nullptr, nullptr,
                                 false, disk.defaultDirForDrive ? disk.defaultDirForDrive : noDrive);
    if (err == IDS_EMPTYNAMENOTALLOWED)
        return target; // an empty text: nothing to do
    if (err != 0)
    {
        target.outcome = ChangeDirOutcome::Error;
        target.path = path;
        target.textId = err;
        return target;
    }
    if (flavor == PathFlavor::Windows && path.size() > 1 && path[1] == L':')
        path[0] = static_cast<wchar_t>(std::towupper(path[0])); // "c:" is shown "C:"
    const size_t rootLength = PathRootLength(flavor, path);
    if (rootLength == 0 || rootLength > path.size())
    {
        target.outcome = ChangeDirOutcome::Error;
        target.path = path;
        target.textId = IDS_PATHISINVALID;
        return target;
    }
    if (disk.listable && !disk.listable(path.substr(0, rootLength)))
    {
        // CheckAndRestorePath of the root: a drive or a share that is not there
        target.outcome = ChangeDirOutcome::Error;
        target.path = path;
        target.textId = IDS_PATHNOTFOUND;
        return target;
    }
    target.outcome = ChangeDirOutcome::Folder;
    if (rootLength == path.size() || (rootLength + 1 == path.size() && IsPathSeparator(flavor, path.back())))
    {
        target.path = path;
        return target;
    }
    // each name in turn from the root ('end' at the separator before it)
    size_t end = rootLength - 1;
    std::wstring copy = path.substr(0, end);
    if (!IsPathSeparator(flavor, path[end])) // "C:" (a root without its separator): the walk starts after it
    {
        end = rootLength;
        copy = path.substr(0, rootLength);
    }
    while (end < path.size())
    {
        size_t writeStart = AppendNext(flavor, path, end, copy);
        // a name ending with a space or a dot that is there: FindFirstFile would trim it (Windows)
        bool spaceOrDot = false;
        std::uint32_t copyAttributes = 0;
        if (flavor == PathFlavor::Windows && !copy.empty() && (copy.back() <= L' ' || copy.back() == L'.') && disk.attributes)
        {
            copyAttributes = disk.attributes(copy);
            spaceOrDot = copyAttributes != INVALID_FILE_ATTRIBUTES;
        }
        ChangeDirLookup found;
        std::uint32_t error = 0;
        if (!spaceOrDot)
        {
            found = disk.find(copy);
            if (!found.found)
            {
                error = found.error;
                if (!NotFound(error))
                {
                    // a folder that cannot be read: a later name may be readable
                    const std::uint32_t firstError = error;
                    const size_t firstCopyEnd = copy.size();
                    while (end < path.size())
                    {
                        writeStart = AppendNext(flavor, path, end, copy);
                        found = disk.find(copy);
                        if (found.found)
                            break;
                        error = found.error;
                        if (NotFound(error))
                            break;
                    }
                    if (end == path.size() && !found.found && disk.listable && disk.listable(copy))
                    {
                        target.path = copy; // the folder can be listed though its path cannot be read
                        return target;
                    }
                    if (!found.found)
                    {
                        error = firstError;
                        copy.resize(firstCopyEnd);
                    }
                }
            }
        }
        if (found.found || spaceOrDot)
        {
            if (found.found)
            {
                copy.resize(writeStart + 1); // the name as the disk spells it
                copy += found.name;
                copyAttributes = found.attributes;
            }
            if ((copyAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && disk.isArchive && disk.isArchive(copy))
            {
                // an archive: the rest of the path is inside it
                target.outcome = ChangeDirOutcome::Archive;
                target.path = copy;
                target.archivePath = end < path.size() ? path.substr(end + 1) : std::wstring();
                return target;
            }
            if ((copyAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                // a file: the last name focuses it in its folder; more path after it is refused (an
                // archive's path is the archive file systems' business)
                if (end == path.size())
                {
                    target.outcome = ChangeDirOutcome::FileFocused;
                    target.path = copy.substr(0, writeStart);
                    if (target.path.size() < PathRootLength(flavor, copy)) // a file in the root
                        target.path = copy.substr(0, PathRootLength(flavor, copy));
                    target.focusName = copy.substr(writeStart + 1);
                    return target;
                }
                target.outcome = ChangeDirOutcome::Error;
                target.path = copy;
                target.textId = IDS_NOTARCHIVEPATH;
                return target;
            }
        }
        else
        {
            target.outcome = ChangeDirOutcome::Error;
            target.path = copy;
            if (NotFound(error) && error != ERROR_INVALID_NAME)
                target.textId = IDS_PATHNOTFOUND;
            else
                target.error = error;
            return target;
        }
    }
    target.path = copy;
    return target;
}

// The Change Directory history: the text to the front, a repeat moved there (AddValueToStdHistoryValues
// with caseSensitive FALSE: the comparison without case), at most 20
inline void ChangeDirRemember(std::vector<std::wstring>& history, const std::wstring& text,
                              const std::function<bool(const std::wstring&, const std::wstring&)>& equalNoCase)
{
    HistoryAddToFront(history, ChangeDirHistorySize, text, equalNoCase);
}
