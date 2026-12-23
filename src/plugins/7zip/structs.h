// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Common/MyString.h"
#include "Common/StringConvert.h"

// An item's path as the engine names it, in its platform's form (Windows' '\\', POSIX's '/'), and as the plugin SDK
// names it ('\\' everywhere)
inline UString FromEnginePath(UString path)
{
#ifndef _WIN32
    path.Replace(L'/', L'\\');
#endif
    return path;
}
inline UString ToEnginePath(UString path)
{
#ifndef _WIN32
    path.Replace(L'\\', L'/');
#endif
    return path;
}

struct CUpdateInfo
{
    bool NewData;
    bool NewProperties;

    bool ExistsInArchive;
    int ArchiveItemIndex;

    bool ExistsOnDisk;
    int FileItemIndex;
    bool IsAnti;
};

// used in updatecallback
struct CFileItem
{
    UINT32 Attributes;
    FILETIME CreationTime;
    FILETIME LastAccessTime;
    FILETIME LastWriteTime;
    UINT64 Size;
    UString Name;
    UString FullPath;
    bool IsDir;

    BOOL CanDelete; // TRUE if Overwrite was chosen when updating the archive, otherwise FALSE

    CFileItem(const wchar_t* sourcePath, const wchar_t* archiveRoot, const wchar_t* name, DWORD attr, UINT64 size, FILETIME lastWrite, bool isDir)
    {
        // if archiveRoot is empty, the name must not start with a backslash '\'
        if (wcslen(archiveRoot) > 0)
        {
            Name = archiveRoot;
            Name += L"\\";
            Name += name;
        }
        else
            Name = name;

        FullPath = sourcePath;
        FullPath += L"\\";
        FullPath += name;
        Attributes = attr;
        Size = size;
        LastWriteTime = CreationTime = LastAccessTime = lastWrite;
        IsDir = isDir;

        CanDelete = FALSE;
    }
};

// used in extractcallback
struct CArchiveItem
{
    UString NameInArchive; // in the archive (i.e. including the path)
    UString Name;
    DWORD Attr;
    FILETIME LastWrite;
    UINT64 Size;
    bool IsDir;
    UINT32 Idx;

    CArchiveItem(UINT32 idx, UString name, UINT64 size, DWORD attr, FILETIME lastWrite, bool isDir)
    {
        Idx = idx;
        //    NameInArchive = nameInArchive;
        Name = name;
        Size = size;
        Attr = attr;
        LastWrite = lastWrite;
        IsDir = isDir;
    }
};
