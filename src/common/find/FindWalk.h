// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Find's walk of a folder (SearchDirectoryW), toolkit-neutral: the folder's entries in the order the
// file system gives them, each checked (the file type, the criteria, the name's masks, the content)
// and handed on when it passes; the subfolders after the folder's own entries, in their order (the
// dirStack); a folder on the ignore list skipped; the errors told. The checks and what becomes of a
// found item are the sink's, so native's Find thread and the Qt frontend walk alike.

#include "../SalWinTypes.h"

#include <cstdint>
#include <cwchar>
#include <string>
#include <utility>
#include <vector>

namespace sally::find
{
// FindFirstFile / FindNextFile / FindClose over the platform's file system; failures leave
// SalGetLastError's code
class FindWalkEnumerator
{
public:
    virtual ~FindWalkEnumerator() = default;
    virtual HANDLE First(const wchar_t* pattern, WIN32_FIND_DATAW* data) = 0;
    virtual BOOL Next(HANDLE find, WIN32_FIND_DATAW* data) = 0;
    virtual void Close(HANDLE find) = 0;
};

class FindWalkSink
{
public:
    virtual ~FindWalkSink() = default;
    // CFindIgnore::Contains: a folder (with its separator) on the ignore list, 'startPathLen' the
    // searched folder's length
    virtual bool Ignored(const std::wstring& pathWithSeparator, int startPathLen) = 0;
    virtual void Skipped(const std::wstring& pathWithSeparator) = 0; // IDS_FINDLOG_SKIP
    virtual void Searching(const std::wstring& text) = 0;            // the "Searching:" text
    virtual void Entry() = 0; // before each entry: a refresh the found items owe (NeedRefresh, 500 ms)
    // the file type (fftm*), Criteria.Test, AgreeMasks on the name, then the content (a folder never
    // has one; 'isLink': its size must be read)
    virtual bool Accepts(const WIN32_FIND_DATAW& entry, bool isDir) = 0;
    virtual bool AcceptsName(const wchar_t* name) = 0;
    virtual bool AcceptsContent(const std::wstring& fullPath, const WIN32_FIND_DATAW& entry, bool isLink) = 0;
    virtual void Found(const std::wstring& directory, const WIN32_FIND_DATAW& entry, bool isDir) = 0;
    // a folder that could not be read (IDS_DIRERRORFORMAT): 'atFirst' its listing never started
    // (FLI_IGNORE), else it broke off
    virtual void DirectoryError(const std::wstring& directory, DWORD error, bool atFirst) = 0;
    virtual bool Stopped() = 0;
    // a subfolder that is a link (a reparse point), before it is walked: false leaves it out. Native
    // follows every link (Windows guards its own loops with permissions); a frontend may refuse a link
    // back into a folder that holds it, which would be walked without end
    virtual bool FollowLink(const std::wstring& linkWithSeparator, const std::wstring& parentWithSeparator)
    {
        (void)linkWithSeparator;
        (void)parentWithSeparator;
        return true;
    }
};

// GetDirectoryWithoutSearchBackslashW: the folder without its trailing separator, a root's kept
// (Windows: "C:\" and shorter; POSIX: "/")
inline std::wstring FindWalkDisplayDirectory(const std::wstring& path, size_t endIndex, wchar_t separator)
{
    std::wstring result(path, 0, endIndex);
    const size_t keep = separator == L'\\' ? 3 : 1;
    if (result.length() > keep && (result.back() == L'\\' || result.back() == L'/'))
        result.resize(result.length() - 1);
    return result;
}

// SearchDirectoryW: 'path' up to 'endIndex' is the folder with its separator; 'contentSearch'
// (Grep) searches a passing file's content; 'includeSubDirs' walks the subfolders after the folder's
// own entries. 'path' is restored before it returns.
inline void FindWalkDirectory(FindWalkEnumerator& files, std::wstring& path, size_t endIndex, int startPathLen,
                              bool includeSubDirs, bool contentSearch, wchar_t separator, FindWalkSink& sink)
{
    const std::wstring pathWithSeparator(path, 0, endIndex);
    if (sink.Ignored(pathWithSeparator, startPathLen))
    {
        sink.Skipped(pathWithSeparator);
        return;
    }
    WIN32_FIND_DATAW file;
    const std::wstring pattern = pathWithSeparator + L"*";
    HANDLE find = files.First(pattern.c_str(), &file);
    if (find == INVALID_HANDLE_VALUE)
    {
        const DWORD error = SalGetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_NO_MORE_FILES)
            sink.DirectoryError(FindWalkDisplayDirectory(path, endIndex, separator), error, true);
        path.resize(endIndex);
        return;
    }
    const std::wstring displayDirectory = FindWalkDisplayDirectory(path, endIndex, separator);
    sink.Searching(displayDirectory);
    std::vector<std::pair<std::wstring, bool>> subfolders; // dirStack: searched after this folder's own entries (a link?)
    bool testFindNextError = true;
    do
    {
        const bool isDir = (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const bool dots = isDir && (wcscmp(file.cFileName, L".") == 0 || wcscmp(file.cFileName, L"..") == 0);
        if (dots || file.cFileName[0] != 0)
        {
            sink.Entry();
            if (file.cFileName[0] != 0 && !dots)
            {
                sink.Searching(pathWithSeparator + file.cFileName);
                if (sink.Accepts(file, isDir) && sink.AcceptsName(file.cFileName))
                {
                    bool ok = true;
                    if (contentSearch)
                    {
                        if (isDir)
                            ok = false; // a folder cannot be grepped
                        else
                            ok = sink.AcceptsContent(pathWithSeparator + file.cFileName, file,
                                                     (file.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0);
                    }
                    if (ok)
                        sink.Found(displayDirectory, file, isDir);
                }
            }
            if (isDir && includeSubDirs && !dots)
                subfolders.emplace_back(file.cFileName, (file.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0);
        }
        if (sink.Stopped())
        {
            testFindNextError = false;
            break;
        }
    } while (files.Next(find, &file));
    const DWORD error = SalGetLastError();
    files.Close(find);
    if (testFindNextError && error != ERROR_NO_MORE_FILES)
        sink.DirectoryError(displayDirectory, error, false);
    for (const auto& [name, link] : subfolders)
    {
        if (sink.Stopped()) // may be set during the walk below
            break;
        path.resize(endIndex);
        path += name;
        path.push_back(separator);
        if (link && !sink.FollowLink(path, pathWithSeparator))
            continue;
        FindWalkDirectory(files, path, path.length(), startPathLen, includeSubDirs, contentSearch, separator, sink);
    }
    path.resize(endIndex);
}
}
