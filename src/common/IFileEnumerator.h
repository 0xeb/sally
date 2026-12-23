// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <cstdint>
#include "SalWinTypes.h"
#include "SalFileTime.h"

struct FileEnumEntry
{
    std::wstring name;
    uint64_t size;
    std::uint64_t creationTime;
    std::uint64_t lastAccessTime;
    std::uint64_t lastWriteTime;
    std::uint32_t attributes;
    std::uint32_t reparseTag = 0;

    bool IsDirectory() const { return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0; }
    bool IsHidden() const { return (attributes & FILE_ATTRIBUTE_HIDDEN) != 0; }
    bool IsSystem() const { return (attributes & FILE_ATTRIBUTE_SYSTEM) != 0; }
    bool IsReadOnly() const { return (attributes & FILE_ATTRIBUTE_READONLY) != 0; }
};

struct EnumResult
{
    bool success;
    bool noMoreFiles;
    std::uint32_t errorCode;

    static EnumResult Ok() { return {true, false, ERROR_SUCCESS}; }
    static EnumResult Done() { return {true, true, ERROR_NO_MORE_FILES}; }
    static EnumResult Error(std::uint32_t err) { return {false, false, err}; }
};

struct StreamEnumEntry
{
    std::wstring name;
    uint64_t size;
};

typedef void* HENUM;
#define INVALID_HENUM nullptr

class IFileEnumerator
{
public:
    virtual ~IFileEnumerator() = default;

    virtual HENUM StartEnum(const wchar_t* path, const wchar_t* pattern = nullptr) = 0;

    virtual EnumResult NextFile(HENUM handle, FileEnumEntry& entry) = 0;

    virtual void EndEnum(HENUM handle) = 0;

    virtual HENUM StartStreamEnum(const wchar_t* path)
    {
        (void)path;
        SalSetLastError(ERROR_CALL_NOT_IMPLEMENTED);
        return INVALID_HENUM;
    }

    virtual EnumResult NextStream(HENUM handle, StreamEnumEntry& entry)
    {
        (void)handle;
        (void)entry;
        return EnumResult::Done();
    }

    virtual void EndStreamEnum(HENUM handle) { (void)handle; }

};

extern IFileEnumerator* gFileEnumerator;

IFileEnumerator* GetWin32FileEnumerator();
