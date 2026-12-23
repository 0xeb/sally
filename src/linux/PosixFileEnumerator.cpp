// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../common/IFileEnumerator.h"
#include "../common/IFileSystem.h"
#include "../common/IPathService.h"
#include "PosixFileServices.h"

namespace
{
struct EnumState
{
    HANDLE Find;
    WIN32_FIND_DATAW Data;
    bool FirstRead;
};

class PosixFileEnumerator : public IFileEnumerator
{
public:
    HENUM StartEnum(const wchar_t* path, const wchar_t* pattern) override
    {
        if (path == nullptr)
        {
            SalSetLastError(ERROR_INVALID_PARAMETER);
            return INVALID_HENUM;
        }
        std::wstring prepared;
        const PathResult prepareResult = GetPosixPathService()->PrepareEnumerationPattern(path, pattern, prepared);
        if (!prepareResult.success)
        {
            SalSetLastError(prepareResult.errorCode);
            return INVALID_HENUM;
        }
        EnumState* state = new EnumState();
        state->Find = GetPosixFileSystem()->FindFirstFile(prepared.c_str(), &state->Data);
        if (state->Find == INVALID_HANDLE_VALUE)
        {
            const DWORD error = SalGetLastError();
            delete state;
            SalSetLastError(error);
            return INVALID_HENUM;
        }
        state->FirstRead = true;
        return static_cast<HENUM>(state);
    }

    EnumResult NextFile(HENUM handle, FileEnumEntry& entry) override
    {
        if (handle == nullptr)
            return EnumResult::Error(ERROR_INVALID_HANDLE);
        EnumState* state = static_cast<EnumState*>(handle);
        if (!state->FirstRead && !GetPosixFileSystem()->FindNextFile(state->Find, &state->Data))
        {
            const DWORD error = SalGetLastError();
            return error == ERROR_NO_MORE_FILES ? EnumResult::Done() : EnumResult::Error(error);
        }
        state->FirstRead = false;
        entry.name = state->Data.cFileName;
        entry.size = (uint64_t(state->Data.nFileSizeHigh) << 32) | state->Data.nFileSizeLow;
        entry.creationTime = SalFileTimeValue(state->Data.ftCreationTime);
        entry.lastAccessTime = SalFileTimeValue(state->Data.ftLastAccessTime);
        entry.lastWriteTime = SalFileTimeValue(state->Data.ftLastWriteTime);
        entry.attributes = state->Data.dwFileAttributes;
        return EnumResult::Ok();
    }

    void EndEnum(HENUM handle) override
    {
        if (handle == nullptr)
            return;
        EnumState* state = static_cast<EnumState*>(handle);
        GetPosixFileSystem()->CloseFind(state->Find);
        delete state;
    }
};

PosixFileEnumerator g_posixFileEnumerator;
}

IFileEnumerator* GetPosixFileEnumerator() { return &g_posixFileEnumerator; }
