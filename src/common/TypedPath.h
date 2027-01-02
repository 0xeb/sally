// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IFileSystem.h"
#include "text/WideCollation.h"
#include "unicode/helpers.h"
#include "../path_target_walk.h"
#include "lang/lang.rh"
#include "../texts.rh2"

#include <cstdint>
#include <cwchar>
#include <functional>
#include <string>

enum TypedPathType : int
{
    TypedPathNone = -1,
    TypedPathWindows = 1,
    TypedPathArchive = 2,
    TypedPathFs = 3,
};

enum TypedPathError : int
{
    TypedPathOk = 0,
    TypedPathEmptyNotAllowed = 1,
    TypedPathWindowsError = 2,
    TypedPathNotArchive = 3,
    TypedPathNotPluginFs = 4,
    TypedPathIncomplete = 5,
};

struct TypedPathServices
{
    std::function<int(std::wstring& path, const wchar_t* curDir, std::wstring* nextFocus, bool curPathIsDiskOrArchive)>
        fullName;
    std::function<std::wstring(const std::wstring& path)> rootPath;
    IFileSystem* files = nullptr;
    std::function<unsigned long()> lastError;
    std::function<bool(const std::wstring& path, std::wstring& fsName, size_t& userPart)> pluginFsPath;
    std::function<bool(const std::wstring& fsName)> isPluginFs;
    std::function<bool(const std::wstring& root, bool tryNet)> restore;
    std::function<bool(const std::wstring& root, const std::wstring& current)> sameRoot;
    std::function<bool(const std::wstring& name)> isArchive;
};

struct TypedPathResult
{
    bool ok = false;
    int type = TypedPathNone;
    bool isDir = false;
    size_t secondPart = std::wstring::npos;
    int error = TypedPathOk;
    bool say = false;
    std::uint32_t textId = 0;
    unsigned long systemError = 0;
};

namespace typed_path_detail
{
inline void AddBackslash(std::wstring& path)
{
    if (!path.empty() && path.back() != L'\\')
        path += L'\\';
}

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
}

inline TypedPathResult ParseTypedPath(std::wstring& path, std::wstring* nextFocus, bool curPathIsDiskOrArchive,
                                      const wchar_t* curPath, const wchar_t* curArchivePath,
                                      const TypedPathServices& services)
{
    TypedPathResult r;
    if (nextFocus != nullptr)
        nextFocus->clear();
    for (;;)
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
                    continue;
                }
            }
            else if (errTextID == IDS_INCOMLETEFILENAME)
            {
                r.error = TypedPathIncomplete;
                if (!curPathIsDiskOrArchive)
                    return r;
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
            r.error = TypedPathWindowsError;
            return r;
        }

        for (;;)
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
                    typed_path_detail::CutSpaces(path, lastSlash + 1);
                    walkEnd = lastSlash;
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
                    if (err == 2 || err == 123 || err == 3 || err == 161 || err == 267)
                        return PathPrefixState::Missing;
                    errorCode = err;
                    return PathPrefixState::Failed;
                },
                [&services](const std::wstring& prefix) { return services.isArchive && services.isArchive(prefix); });

            if (walk.kind == PathTargetKind::Archive)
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
                size_t end = walk.boundary;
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
                        continue;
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
