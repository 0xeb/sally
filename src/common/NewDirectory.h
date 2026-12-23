// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Creating a directory from a typed name, toolkit-neutral: the steps behind native's Create
// Directory dialog (common/CreateDirectoryFlow.cpp, which is these functions' Windows flavor),
// shared with the Qt panes. The typed text is normalized and made full (common/PathFullName.h), its
// parent found, the missing folders up to the parent created, the leaf's name checked; creating the
// leaf, the questions and the messages are the caller's.
//
// A Windows path: '/' read as '\', doubled '\' collapsed (a "\\" or "\\?\" prefix kept), the leaf's
// leading spaces and trailing spaces and dots trimmed (Explorer's rule); a folder or leaf starting
// with white space or ending with it or a dot is refused. A POSIX path: doubled '/' collapsed, names
// as typed.

#include "IFileSystem.h"
#include "PathFullName.h"

#include <cwchar>
#include <functional>
#include <string>

struct NewDirectoryPlan
{
    std::wstring fullPath;
    std::wstring parentPath;
    std::wstring nextFocus; // the row to focus once created: the typed single name, else the leaf
};

struct NewDirectoryFailure
{
    enum Stage
    {
        kResolve,
        kParent,
        kLeaf
    } stage = kResolve;

    std::wstring path;
    DWORD errorCode = 0;
    int errorTextId = 0;
};

// NormalizeManualCreateInputW
inline void NewDirectoryNormalize(PathFlavor flavor, std::wstring& input)
{
    const wchar_t sep = PathSeparator(flavor);
    for (wchar_t& ch : input)
        if (ch == L'/')
            ch = sep;
    // RemoveDoubleBackslashesW: one separator of each run (a Windows "\\" or "\\?\" prefix kept)
    std::size_t write = 0, read = 0;
    if (flavor == PathFlavor::Windows && input.length() >= 2 && input[0] == L'\\' && input[1] == L'\\')
    {
        write = read = 2;
        if (input.length() >= 4 && input[2] == L'?' && input[3] == L'\\')
            write = read = 4;
    }
    while (read < input.length())
    {
        input[write++] = input[read++];
        if (input[write - 1] == sep)
            while (read < input.length() && input[read] == sep)
                read++;
    }
    input.resize(write);
    if (flavor == PathFlavor::Posix)
        return;
    // MakeValidFileNameComponentW on the leaf, in place as native's: leading spaces, then trailing
    // spaces and dots removed by moving the text and writing a NUL - the string keeps its length
    // (PathFullName ends it at the NUL)
    wchar_t* const text = input.data();
    wchar_t* leaf = std::wcsrchr(text, L'\\');
    leaf = leaf != nullptr ? leaf + 1 : text;
    wchar_t* n = leaf;
    while (*n != 0 && *n <= L' ')
        n++;
    if (n > leaf)
        std::wmemmove(leaf, n, std::wcslen(n) + 1);
    n = leaf + std::wcslen(leaf);
    while (n > leaf && (*(n - 1) <= L' ' || *(n - 1) == L'.'))
        n--;
    *n = 0;
}

// CutDirectoryW: 'path' cut to its parent ("C:\dir" -> "C:\", "C:\a\b" -> "C:\a", "/a" -> "/",
// "/a/b" -> "/a"); false at a root or for a single name
inline bool NewDirectoryCutParent(PathFlavor flavor, std::wstring& path)
{
    if (path.empty())
        return false;
    const wchar_t sep = PathSeparator(flavor);
    std::size_t len = path.length();
    if (path[len - 1] == sep)
        len--;
    if (len == 0 && flavor == PathFlavor::Posix)
        return false; // "/"
    const std::size_t last = path.rfind(sep, len - 1); // Windows "\": from the end (native's npos)
    if (last == std::wstring::npos)
        return false;
    if (flavor == PathFlavor::Posix)
    {
        path.resize(last == 0 ? 1 : last);
        return true;
    }
    const std::size_t prev = last > 0 ? path.rfind(L'\\', last - 1) : std::wstring::npos;
    if (prev == std::wstring::npos) // "C:\somedir" -> "C:\"
    {
        path.resize(last + 1);
        return true;
    }
    if (path.length() >= 2 && path[0] == L'\\' && path[1] == L'\\' && prev <= 2)
        return false; // a UNC root
    path.resize(last);
    return true;
}

// GetRootPath: "C:\", "\\server\share\", "/"
inline std::wstring NewDirectoryRoot(PathFlavor flavor, const std::wstring& held)
{
    const std::wstring path = held.c_str(); // up to a NUL, as native's C string
    if (path.empty())
        return std::wstring();
    if (flavor == PathFlavor::Posix)
        return L"/";
    if (path.length() >= 2 && path[0] == L'\\' && path[1] == L'\\')
    {
        std::size_t s = 2;
        while (s < path.length() && path[s] != L'\\')
            s++; // the server
        if (s < path.length())
            s++;
        while (s < path.length() && path[s] != L'\\')
            s++; // the share
        return path.substr(0, s) + L'\\';
    }
    std::wstring root;
    root += path[0];
    root += L':';
    root += L'\\';
    return root;
}

// PrepareCreateDirectoryTargetW: the typed text normalized and made full from 'currentDir', its
// parent, the row to focus; false with 'failure' (kResolve) when it names no creatable path
inline bool NewDirectoryPrepare(PathFlavor flavor, const std::wstring& input, const wchar_t* currentDir,
                                NewDirectoryPlan& plan, NewDirectoryFailure* failure,
                                const std::function<std::wstring(wchar_t)>& defaultDirForDrive)
{
    std::wstring normalized = input;
    NewDirectoryNormalize(flavor, normalized);

    std::wstring nextFocus;
    const int errTextId = PathFullName(flavor, normalized, currentDir, &nextFocus, nullptr, false, defaultDirForDrive);
    if (errTextId != 0)
    {
        if (failure != nullptr)
        {
            failure->stage = NewDirectoryFailure::kResolve;
            failure->path = input;
            failure->errorTextId = errTextId;
            failure->errorCode = 0;
        }
        return false;
    }

    std::wstring parentPath = normalized;
    if (!NewDirectoryCutParent(flavor, parentPath))
    {
        if (failure != nullptr)
        {
            failure->stage = NewDirectoryFailure::kResolve;
            failure->path = normalized;
            failure->errorTextId = IDS_PATHISINVALID;
            failure->errorCode = ERROR_INVALID_NAME;
        }
        return false;
    }

    plan.fullPath = normalized;
    plan.parentPath = parentPath;
    if (!nextFocus.empty())
        plan.nextFocus = nextFocus;
    else
    {
        const std::wstring name = normalized.c_str(); // GetFileNameW
        const std::size_t slash = name.rfind(PathSeparator(flavor));
        plan.nextFocus = slash == std::wstring::npos ? name : name.substr(slash + 1);
    }
    return true;
}

// IsManualCreateLeafInvalidW: a Windows leaf starting with white space or ending with it or a dot
// (POSIX: any name)
inline bool NewDirectoryLeafInvalid(PathFlavor flavor, const std::wstring& path)
{
    if (flavor == PathFlavor::Posix)
        return false;
    const std::wstring name = path.c_str(); // up to a NUL, as native's C string
    const std::size_t slash = name.rfind(L'\\');
    const std::wstring leaf = slash == std::wstring::npos ? name : name.substr(slash + 1);
    return !leaf.empty() && (leaf.front() <= L' ' || leaf.back() <= L' ' || leaf.back() == L'.');
}

// EnsureDirectoryTreeExistsW: every missing folder of 'dirPath' created, from the deepest existing
// one down; 'firstCreatedDir' the first created (empty when none was); a 'manualCreate' (typed)
// Windows name starting with white space, or any Windows name ending with it or a dot, refused
inline bool NewDirectoryEnsureTree(PathFlavor flavor, IFileSystem& fileSystem, const std::wstring& dirPath,
                                   bool manualCreate, std::wstring* firstCreatedDir, NewDirectoryFailure* failure)
{
    const wchar_t sep = PathSeparator(flavor);
    auto fail = [failure](const std::wstring& path, DWORD code, int textId) {
        if (failure != nullptr)
        {
            failure->stage = NewDirectoryFailure::kParent;
            failure->path = path;
            failure->errorCode = code;
            failure->errorTextId = textId;
        }
        return false;
    };
    if (firstCreatedDir != nullptr)
        firstCreatedDir->clear();
    if (dirPath.empty())
        return fail(std::wstring(), ERROR_INVALID_NAME, IDS_PATHISINVALID);

    DWORD attrs = fileSystem.GetFileAttributes(dirPath.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES)
    {
        if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0)
            return true;
        return fail(dirPath, ERROR_ALREADY_EXISTS, 0);
    }

    const std::wstring rootPath = NewDirectoryRoot(flavor, dirPath);
    if (rootPath.empty() || dirPath.size() <= rootPath.size())
        return fail(dirPath, ERROR_INVALID_NAME, IDS_PATHISINVALID);

    std::wstring existingPath = dirPath;
    while (!existingPath.empty())
    {
        attrs = fileSystem.GetFileAttributes(existingPath.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES)
            break;
        if (!NewDirectoryCutParent(flavor, existingPath))
            break;
    }
    if (attrs == INVALID_FILE_ATTRIBUTES)
        return fail(dirPath, SalGetLastError(), IDS_CREATEDIRFAILED);
    if ((attrs & FILE_ATTRIBUTE_DIRECTORY) == 0)
        return fail(existingPath, ERROR_ALREADY_EXISTS, 0);

    std::wstring current = existingPath;
    if (!current.empty() && current.back() != sep) // SalPathAddBackslashW
        current += sep;
    std::size_t tail = existingPath.size();
    if (tail < dirPath.size() && dirPath[tail] == sep)
        tail++;

    bool firstCreatedCaptured = false;
    while (tail < dirPath.size())
    {
        bool invalidName = flavor == PathFlavor::Windows && manualCreate && dirPath[tail] <= L' ';
        std::size_t slash = dirPath.find(sep, tail);
        if (slash == std::wstring::npos)
            slash = dirPath.size();
        current.append(dirPath, tail, slash - tail);
        if (flavor == PathFlavor::Windows && !current.empty() && (current.back() <= L' ' || current.back() == L'.'))
            invalidName = true;
        if (invalidName)
            return fail(current, ERROR_INVALID_NAME, 0);

        const FileResult created = fileSystem.CreateDirectory(current.c_str());
        if (!created.success && created.errorCode != ERROR_ALREADY_EXISTS)
            return fail(current, created.errorCode, 0);
        if (created.success && firstCreatedDir != nullptr && !firstCreatedCaptured)
        {
            *firstCreatedDir = current;
            firstCreatedCaptured = true;
        }
        current += sep;
        tail = slash < dirPath.size() ? slash + 1 : slash;
    }
    return true;
}
