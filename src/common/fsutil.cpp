// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_WORKER_CORE_STANDALONE
#include "common/WorkerCoreStandalone.h"
#else
#include "precomp.h"
#endif

#include "fsutil.h"
#include "PaneDelete.h"
#include "IFileSystem.h"
#include "IPathService.h"
#include "IEnvironment.h"
#include "widepath.h"

SalFileInfo GetFileInfoW(const wchar_t* fullPath)
{
    SalFileInfo info = {};
    info.IsValid = FALSE;
    info.LastError = ERROR_SUCCESS;

    if (fullPath == NULL || fullPath[0] == L'\0')
    {
        info.LastError = ERROR_INVALID_PARAMETER;
        return info;
    }

    if (gPathService == NULL)
        gPathService = GetWin32PathService();
    if (gPathService == NULL)
    {
        info.LastError = ERROR_INVALID_FUNCTION;
        return info;
    }

    std::wstring pathToUse;
    PathResult pathRes = gPathService->PrepareForIo(fullPath, pathToUse);
    if (!pathRes.success)
    {
        info.LastError = pathRes.errorCode;
        return info;
    }

    IFileSystem* fileSystem = gFileSystem;
    if (fileSystem == NULL)
        fileSystem = GetWin32FileSystem();
    if (fileSystem == NULL)
    {
        info.LastError = ERROR_INVALID_FUNCTION;
        return info;
    }

    WIN32_FIND_DATAW findData;
    HANDLE hFind = fileSystem->FindFirstFile(pathToUse.c_str(), &findData);

    if (hFind != INVALID_HANDLE_VALUE)
    {
        info.IsValid = TRUE;
        info.Attributes = findData.dwFileAttributes;
        info.CreationTime = findData.ftCreationTime;
        info.LastAccessTime = findData.ftLastAccessTime;
        info.LastWriteTime = findData.ftLastWriteTime;
        info.FileSize = ((ULONGLONG)findData.nFileSizeHigh << 32) | findData.nFileSizeLow;
        info.FileName = findData.cFileName;
        if (findData.cAlternateFileName[0] != L'\0')
            info.AlternateName = findData.cAlternateFileName;
        SalLPFindClose(hFind);
    }
    else
    {
        info.LastError = GetLastError();
    }

    return info;
}

std::wstring BuildPathW(const wchar_t* directory, const wchar_t* fileName)
{
    if (directory == NULL)
        return fileName ? std::wstring(fileName) : std::wstring();
    if (fileName == NULL)
        return std::wstring(directory);

    std::wstring result(directory);

    if (!result.empty() && result.back() != L'\\')
        result += L'\\';

    result += fileName;
    return result;
}

BOOL PathExistsW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return FALSE;

    SalFileInfo info = GetFileInfoW(path);
    return info.IsValid;
}

BOOL IsDirectoryW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return FALSE;

    SalFileInfo info = GetFileInfoW(path);
    return info.IsValid && (info.Attributes & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring GetFileNameW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return std::wstring();

    const wchar_t* lastSlash = wcsrchr(path, L'\\');
    if (lastSlash == NULL)
        return std::wstring(path);

    return std::wstring(lastSlash + 1);
}

std::wstring GetDirectoryW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return std::wstring();

    const wchar_t* lastSlash = wcsrchr(path, L'\\');
    if (lastSlash == NULL)
        return std::wstring();

    return std::wstring(path, lastSlash - path);
}

std::wstring GetExtensionW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return std::wstring();

    const wchar_t* namePart = wcsrchr(path, L'\\');
    if (namePart == NULL)
        namePart = path;
    else
        namePart++;

    const wchar_t* lastDot = wcsrchr(namePart, L'.');
    if (lastDot == NULL)
        return std::wstring();

    return std::wstring(lastDot + 1);
}

std::wstring GetShortPathW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return std::wstring();

    std::wstring result;
    if (!gPathService->QueryShortPath(path, result).success)
        return std::wstring();
    return result;
}

std::wstring ExpandEnvironmentW(const wchar_t* input)
{
    if (input == NULL || input[0] == L'\0')
        return std::wstring();

    std::wstring result;
    if (!gEnvironment->ExpandEnvironmentStrings(input, result).success)
        return std::wstring(input);
    return result;
}

void RemoveDoubleBackslashesW(std::wstring& path)
{
    if (path.empty())
        return;

    size_t writePos = 0;
    size_t readPos = 0;

    if (path.length() >= 2 && path[0] == L'\\' && path[1] == L'\\')
    {
        writePos = 2;
        readPos = 2;

        if (path.length() >= 4 && path[2] == L'?' && path[3] == L'\\')
        {
            writePos = 4;
            readPos = 4;
        }
    }

    while (readPos < path.length())
    {
        path[writePos++] = path[readPos++];

        if (path[writePos - 1] == L'\\')
        {
            while (readPos < path.length() && path[readPos] == L'\\')
                readPos++;
        }
    }

    path.resize(writePos);
}

std::wstring GetRootPath(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return std::wstring();

    if (path[0] == L'\\' && path[1] == L'\\')
    {
        const wchar_t* s = path + 2;
        while (*s != L'\0' && *s != L'\\')
            s++;
        if (*s != L'\0')
            s++;
        while (*s != L'\0' && *s != L'\\')
            s++;
        std::wstring root(path, s - path);
        root += L'\\';
        return root;
    }
    else
    {
        std::wstring root;
        root += path[0];
        root += L':';
        root += L'\\';
        return root;
    }
}

const wchar_t* SkipRootW(const wchar_t* path)
{
    if (path == NULL)
        return NULL;

    if (path[0] == L'\\' && path[1] == L'\\')
    {
        const wchar_t* s = path + 2;
        while (*s != L'\0' && *s != L'\\')
            s++;
        if (*s != L'\0')
            s++;
        while (*s != L'\0' && *s != L'\\')
            s++;
        return s;
    }
    return (path[0] != L'\0' && path[1] != L'\0') ? path + 2 : path + wcslen(path);
}

BOOL IsUNCRootPathW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return FALSE;

    if (path[0] != L'\\' || path[1] != L'\\')
        return FALSE;

    const wchar_t* s = path + 2;
    while (*s != L'\0' && *s != L'\\')
        s++;
    if (*s == L'\0')
        return TRUE;
    s++;
    while (*s != L'\0' && *s != L'\\')
        s++;
    if (*s == L'\0')
        return TRUE;
    if (*s == L'\\' && *(s + 1) == L'\0')
        return TRUE;
    return FALSE;
}

BOOL IsUNCPathW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return FALSE;
    return (path[0] == L'\\' && path[1] == L'\\');
}

BOOL IsReservedNulBasenameW(const wchar_t* pathOrName)
{
    if (pathOrName == NULL || pathOrName[0] == L'\0')
        return FALSE;

    const wchar_t* baseName = pathOrName;
    const wchar_t* lastSlash = wcsrchr(pathOrName, L'\\');
    const wchar_t* lastAltSlash = wcsrchr(pathOrName, L'/');
    if (lastSlash != NULL && lastSlash + 1 > baseName)
        baseName = lastSlash + 1;
    if (lastAltSlash != NULL && lastAltSlash + 1 > baseName)
        baseName = lastAltSlash + 1;

    return _wcsicmp(baseName, L"nul") == 0;
}

BOOL IsReservedNulBasenameA(const char* pathOrName)
{
    if (pathOrName == NULL || pathOrName[0] == '\0')
        return FALSE;

    const char* baseName = pathOrName;
    const char* lastSlash = strrchr(pathOrName, '\\');
    const char* lastAltSlash = strrchr(pathOrName, '/');
    if (lastSlash != NULL && lastSlash + 1 > baseName)
        baseName = lastSlash + 1;
    if (lastAltSlash != NULL && lastAltSlash + 1 > baseName)
        baseName = lastAltSlash + 1;

    return _stricmp(baseName, "nul") == 0;
}

BOOL ShouldBypassRecycleBinForDeleteW(const wchar_t* pathOrName)
{
    return IsReservedNulBasenameW(pathOrName);
}

BOOL ShouldBypassRecycleBinForDeleteA(const char* pathOrName)
{
    return IsReservedNulBasenameA(pathOrName);
}

int ComputeDeleteRecycleMode(BOOL driveIsFixed,
                             int configuredUseRecycleBin,
                             BOOL invertRecycleBin,
                             BOOL bypassRecycleForEntry)
{
    return PaneDeleteRecycleMode(driveIsFixed != FALSE, configuredUseRecycleBin, invertRecycleBin != FALSE,
                                 bypassRecycleForEntry != FALSE);
}

BOOL HasTrailingBackslashW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return FALSE;
    size_t len = wcslen(path);
    return (path[len - 1] == L'\\');
}

void RemoveTrailingBackslashW(std::wstring& path)
{
    if (!path.empty() && path.back() == L'\\')
        path.pop_back();
}

void AddTrailingBackslashW(std::wstring& path)
{
    if (!path.empty() && path.back() != L'\\')
        path += L'\\';
}

void RemoveExtensionW(std::wstring& path)
{
    if (path.empty())
        return;

    size_t lastSlash = path.rfind(L'\\');
    size_t searchStart = (lastSlash == std::wstring::npos) ? 0 : lastSlash + 1;

    size_t lastDot = path.rfind(L'.');
    if (lastDot != std::wstring::npos && lastDot >= searchStart)
        path.resize(lastDot);
}

void SetExtensionW(std::wstring& path, const wchar_t* extension)
{
    if (path.empty())
        return;

    RemoveExtensionW(path);

    if (extension != NULL && extension[0] != L'\0')
        path += extension;
}

std::wstring GetFileNameWithoutExtensionW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return std::wstring();

    std::wstring filename = GetFileNameW(path);

    RemoveExtensionW(filename);

    return filename;
}

std::wstring GetParentPathW(const wchar_t* path)
{
    if (path == NULL || path[0] == L'\0')
        return std::wstring();

    std::wstring p(path);

    if (p.length() > 1 && p.back() == L'\\')
    {
        if (p.length() == 3 && p[1] == L':')
            return std::wstring();
        p.pop_back();
    }

    if (p.length() >= 2 && p[0] == L'\\' && p[1] == L'\\')
    {
        int slashCount = 0;
        for (size_t i = 0; i < p.length(); i++)
            if (p[i] == L'\\') slashCount++;

        if (slashCount <= 3)
            return std::wstring();
    }

    size_t lastSlash = p.rfind(L'\\');
    if (lastSlash == std::wstring::npos)
        return std::wstring();

    if (lastSlash == 2 && p[1] == L':')
        return p.substr(0, 3);

    return p.substr(0, lastSlash);
}

BOOL IsTheSamePath(const wchar_t* path1, const wchar_t* path2)
{
    if (path1 == NULL || path2 == NULL)
        return (path1 == path2);

    if (*path1 == L'\\')
        path1++;
    if (*path2 == L'\\')
        path2++;

    while (*path1 != L'\0' && towlower(*path1) == towlower(*path2))
    {
        path1++;
        path2++;
    }

    if (*path1 == L'\\')
        path1++;
    if (*path2 == L'\\')
        path2++;

    return *path1 == L'\0' && *path2 == L'\0';
}

BOOL PathStartsWithW(const wchar_t* path, const wchar_t* prefix)
{
    if (path == NULL || prefix == NULL)
        return FALSE;
    if (*prefix == L'\0')
        return TRUE;

    while (*prefix != L'\0')
    {
        if (towlower(*path) != towlower(*prefix))
            return FALSE;
        path++;
        prefix++;
    }

    if (*path == L'\0' || *path == L'\\')
        return TRUE;

    if (*(prefix - 1) == L'\\')
        return TRUE;

    return FALSE;
}
