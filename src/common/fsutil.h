// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <string>

struct SalFileInfo
{
    DWORD Attributes;
    FILETIME CreationTime;
    FILETIME LastAccessTime;
    FILETIME LastWriteTime;
    ULONGLONG FileSize;
    std::wstring FileName;
    std::wstring AlternateName;
    BOOL IsValid;
    DWORD LastError;
};

SalFileInfo GetFileInfoW(const wchar_t* fullPath);

std::wstring BuildPathW(const wchar_t* directory, const wchar_t* fileName);

BOOL PathExistsW(const wchar_t* path);

BOOL IsDirectoryW(const wchar_t* path);

std::wstring GetFileNameW(const wchar_t* path);

std::wstring GetDirectoryW(const wchar_t* path);

std::wstring GetExtensionW(const wchar_t* path);

std::wstring GetShortPathW(const wchar_t* path);

std::wstring ExpandEnvironmentW(const wchar_t* input);

void RemoveDoubleBackslashesW(std::wstring& path);

std::wstring GetRootPath(const wchar_t* path);

const wchar_t* SkipRootW(const wchar_t* path);

BOOL IsUNCRootPathW(const wchar_t* path);

BOOL IsUNCPathW(const wchar_t* path);

BOOL IsReservedNulBasenameW(const wchar_t* pathOrName);
BOOL IsReservedNulBasenameA(const char* pathOrName);

BOOL ShouldBypassRecycleBinForDeleteW(const wchar_t* pathOrName);
BOOL ShouldBypassRecycleBinForDeleteA(const char* pathOrName);

int ComputeDeleteRecycleMode(BOOL driveIsFixed,
                             int configuredUseRecycleBin,
                             BOOL invertRecycleBin,
                             BOOL bypassRecycleForEntry);

BOOL HasTrailingBackslashW(const wchar_t* path);

void RemoveTrailingBackslashW(std::wstring& path);

void AddTrailingBackslashW(std::wstring& path);

void RemoveExtensionW(std::wstring& path);

void SetExtensionW(std::wstring& path, const wchar_t* extension);

std::wstring GetFileNameWithoutExtensionW(const wchar_t* path);

std::wstring GetParentPathW(const wchar_t* path);

BOOL IsTheSamePath(const wchar_t* path1, const wchar_t* path2);

BOOL PathStartsWithW(const wchar_t* path, const wchar_t* prefix);
