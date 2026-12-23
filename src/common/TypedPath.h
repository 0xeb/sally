// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A typed path's parse, toolkit-neutral: the decisions of native's SalParsePathW (sally_path_validation.cpp) - a
// plugin file system's path, a Windows path made absolute against the current one and walked to its existing part,
// a path into an archive - without its UI. What only the caller knows comes in as services (the file system, the
// plugins, the archivers, a network path's reconnection); what to say comes back as a message id or a system error,
// and the caller shows it (native: IDS_PATHERRORFORMAT through gPrompter; the Qt host: its message box).

#include "IFileSystem.h"
#include "text/WideCollation.h"
#include "unicode/helpers.h"
#include "../path_target_walk.h"
#include "lang/lang.rh"
#include "../texts.rh2" // IDS_EMPTYNAMENOTALLOWED, IDS_INCOMLETEFILENAME, IDS_NOTARCHIVEPATH, IDS_NOTPLUGINFS

#include <cstdint>
#include <cwchar>
#include <functional>
#include <string>

// PATH_TYPE_* (plugins/shared/spl_gen.h:270-272; native's wrapper checks the values)
enum TypedPathType : int
{
    TypedPathNone = -1,
    TypedPathWindows = 1,
    TypedPathArchive = 2,
    TypedPathFs = 3,
};

// SPP_* (plugins/shared/spl_gen.h; native's wrapper checks the values)
enum TypedPathError : int
{
    TypedPathOk = 0,
    TypedPathEmptyNotAllowed = 1,  // SPP_EMPTYPATHNOTALLOWED
    TypedPathWindowsError = 2,     // SPP_WINDOWSPATHERROR
    TypedPathNotArchive = 3,       // SPP_NOTARCHIVEFILE
    TypedPathNotPluginFs = 4,      // SPP_NOTPLUGINFS
    TypedPathIncomplete = 5,       // SPP_INCOMLETEPATH
};

struct TypedPathServices
{
    // SalGetFullNameW (native; the Qt build: PathFullName): 'path' made absolute against 'curDir' (nullptr: none),
    // 'nextFocus' as it sets it; 0, else its message id (IDS_EMPTYNAMENOTALLOWED, IDS_INCOMLETEFILENAME, ...)
    std::function<int(std::wstring& path, const wchar_t* curDir, std::wstring* nextFocus, bool curPathIsDiskOrArchive)>
        fullName;
    std::function<std::wstring(const std::wstring& path)> rootPath; // GetRootPath (the Qt build: PathRootTarget)
    IFileSystem* files = nullptr;              // the prefixes' attributes (gFileSystem)
    std::function<unsigned long()> lastError;  // the error of the last failed attributes' read (GetLastError)
    // IsPluginFSPath: "fs:user part" - its name and where its user part starts
    std::function<bool(const std::wstring& path, std::wstring& fsName, size_t& userPart)> pluginFsPath;
    std::function<bool(const std::wstring& fsName)> isPluginFs;            // Plugins.IsPluginFS
    std::function<bool(const std::wstring& root, bool tryNet)> restore;     // SalCheckAndRestorePathW (says its own errors)
    std::function<bool(const std::wstring& root, const std::wstring& current)> sameRoot; // HasTheSameRootPath
    std::function<bool(const std::wstring& name)> isArchive;               // PackerFormatConfig.PackIsArchive
};

struct TypedPathResult
{
    bool ok = false;
    int type = TypedPathNone;
    bool isDir = false;
    size_t secondPart = std::wstring::npos; // where the part after the existing one (or the FS user part) starts
    int error = TypedPathOk;
    // what to say when !ok: 'textId' (a message id) or 'systemError' (the system's text); nothing when !say
    bool say = false;
    std::uint32_t textId = 0;
    unsigned long systemError = 0;
};

namespace typed_path_detail
{
// SalPathAddBackslashW: a separator after a path that has none
inline void AddBackslash(std::wstring& path)
{
    if (!path.empty() && path.back() != L'\\')
        path += L'\\';
}

// CutSpacesFromBothSidesW (common/SalPathWide.cpp) on the text from 'from' on: its leading and trailing characters up
// to a space (spaces, tabs, control characters: <= L' ') removed
inline void CutSpaces(std::wstring& path, size_t from)
{
    size_t begin = from;
    while (begin < path.length() && path[begin] <= L' ')
        begin++;
    size_t end = path.length();
    while (end > begin && path[end - 1] <= L' ')
        end--;
    path = path.substr(0, from) + path.substr(begin, end - begin);
}
} // namespace typed_path_detail

// SalParsePathW (sally_path_validation.cpp:430-626), its decisions in order; 'path' is changed as native changes it
// (made absolute, a mask's spaces cut, a backslash put back on an error)
inline TypedPathResult ParseTypedPath(std::wstring& path, std::wstring* nextFocus, bool curPathIsDiskOrArchive,
                                      const wchar_t* curPath, const wchar_t* curArchivePath,
                                      const TypedPathServices& services)
{
    TypedPathResult r;
    if (nextFocus != nullptr)
        nextFocus->clear();
    for (;;) // PARSE_AGAIN: an empty path is the current one
    {
        std::wstring fsName;
        size_t userPart = 0;
        if (services.pluginFsPath && services.pluginFsPath(path, fsName, userPart))
        {
            if (!services.isPluginFs || !services.isPluginFs(fsName))
            {
                r.error = TypedPathNotPluginFs;
                r.say = true;
                r.textId = IDS_NOTPLUGINFS;
                return r;
            }
            r.ok = true;
            r.type = TypedPathFs;
            r.secondPart = userPart;
            return r;
        }

        const size_t len = path.length();
        bool backslashAtEnd = len > 0 && path[len - 1] == L'\\';
        const bool mustBePath = len == 2 && ((path[0] >= L'a' && path[0] <= L'z') || (path[0] >= L'A' && path[0] <= L'Z')) &&
                                path[1] == L':';
        if (nextFocus != nullptr && !mustBePath)
        {
            const size_t pos = path.find(L'\\');
            if (pos == std::wstring::npos || pos + 1 == path.length())
                *nextFocus = path.substr(0, pos == std::wstring::npos ? path.length() : pos);
        }

        const int errTextID = services.fullName
                                  ? services.fullName(path, curPathIsDiskOrArchive ? curPath : nullptr, nextFocus,
                                                      curPathIsDiskOrArchive)
                                  : 0;
        if (errTextID != 0)
        {
            if (errTextID == IDS_EMPTYNAMENOTALLOWED)
            {
                if (curPath == nullptr)
                    r.error = TypedPathEmptyNotAllowed;
                else
                {
                    path = curPath;
                    continue; // PARSE_AGAIN
                }
            }
            else if (errTextID == IDS_INCOMLETEFILENAME)
            {
                r.error = TypedPathIncomplete;
                if (!curPathIsDiskOrArchive)
                    return r; // nothing said
            }
            else
                r.error = TypedPathWindowsError;
            r.say = true;
            r.textId = static_cast<std::uint32_t>(errTextID);
            if (backslashAtEnd || mustBePath)
                typed_path_detail::AddBackslash(path);
            return r;
        }

        if (curArchivePath != nullptr &&
            WideICmpEx(path.c_str(), static_cast<int>(path.length()), curArchivePath, static_cast<int>(wcslen(curArchivePath))) == 0)
        {
            typed_path_detail::AddBackslash(path);
            backslashAtEnd = true;
        }

        const std::wstring root = services.rootPath ? services.rootPath(path) : std::wstring();
        const bool tryNet = !curPathIsDiskOrArchive || curPath == nullptr || !services.sameRoot ||
                            !services.sameRoot(root, curPath);
        if (services.restore && !services.restore(root, tryNet))
        {
            if (backslashAtEnd || mustBePath)
                typed_path_detail::AddBackslash(path);
            r.error = TypedPathWindowsError; // the reconnection said its own error
            return r;
        }

        for (;;) // FIND_AGAIN: a new folder's name made valid
        {
            size_t afterRoot = root.length();
            if (afterRoot > 0 && path[afterRoot - 1] == L'\\')
                ;
            else if (afterRoot < path.length() && path[afterRoot] == L'\\')
                afterRoot++;
            size_t walkEnd = path.length();
            wchar_t lastChar = 0;
            bool hasMask = false;
            if (walkEnd > afterRoot)
            {
                const size_t lastSlash = path.rfind(L'\\', walkEnd - 1);
                hasMask = path.find_first_of(L"*?", lastSlash + 1) != std::wstring::npos;
                if (hasMask)
                {
                    // spaces around a mask only cause trouble (e.g. "*.* " + "a" = "a. ")
                    typed_path_detail::CutSpaces(path, lastSlash + 1);
                    walkEnd = lastSlash; // the mask is never probed
                    lastChar = L'\\';
                }
            }

            const PathTargetWalk walk = WalkPathTarget(
                path, afterRoot, walkEnd, lastChar, backslashAtEnd, mustBePath,
                [&services](const std::wstring& prefix, unsigned long& errorCode) {
                    const DWORD attrs = services.files != nullptr ? services.files->GetFileAttributes(prefix.c_str())
                                                                  : INVALID_FILE_ATTRIBUTES;
                    if (attrs != INVALID_FILE_ATTRIBUTES)
                        return (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0 ? PathPrefixState::Directory : PathPrefixState::File;
                    const unsigned long err = services.lastError ? services.lastError() : 2;
                    // ERROR_FILE_NOT_FOUND, ERROR_INVALID_NAME, ERROR_PATH_NOT_FOUND, ERROR_BAD_PATHNAME, ERROR_DIRECTORY
                    if (err == 2 || err == 123 || err == 3 || err == 161 || err == 267)
                        return PathPrefixState::Missing;
                    errorCode = err;
                    return PathPrefixState::Failed;
                },
                [&services](const std::wstring& prefix) { return services.isArchive && services.isArchive(prefix); });

            if (walk.kind == PathTargetKind::Archive) // a path into an existing archive
            {
                r.ok = true;
                r.type = TypedPathArchive;
                r.isDir = false;
                r.secondPart = walk.boundary;
                return r;
            }

            bool said = false;
            if (walk.kind == PathTargetKind::NotArchive)
            {
                r.error = TypedPathNotArchive;
                r.textId = IDS_NOTARCHIVEPATH;
                said = true;
            }
            else if (walk.kind == PathTargetKind::Failed)
            {
                r.error = TypedPathWindowsError;
                r.systemError = walk.errorCode;
                said = true;
            }
            r.isDir = walk.isDir;

            if (!said)
            {
                size_t end = walk.boundary; // the existing prefix ends here; the rest is new or a mask
                if (end < path.length() && path[end] == L'\\')
                    end++;
                if (r.isDir && end < path.length() && !hasMask && path.find(L'\\', end) == std::wstring::npos)
                {
                    const bool changeNextFocus = nextFocus != nullptr && !nextFocus->empty() &&
                                                 WideICmpEx(nextFocus->c_str(), static_cast<int>(nextFocus->length()),
                                                            path.c_str() + end, static_cast<int>(path.length() - end)) == 0;
                    if (MakeValidFileNameComponentW(path.data() + end))
                    {
                        path.resize(wcslen(path.c_str()));
                        if (changeNextFocus)
                            *nextFocus = path.substr(end);
                        continue; // FIND_AGAIN
                    }
                }
                r.ok = true;
                r.type = TypedPathWindows;
                r.secondPart = end;
                return r;
            }

            r.say = true;
            if (backslashAtEnd || mustBePath)
                typed_path_detail::AddBackslash(path);
            return r;
        }
    }
}
