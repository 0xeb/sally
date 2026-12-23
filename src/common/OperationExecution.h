// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <functional>
#include <string>

inline bool OperationShowsStatus(bool copy, bool sameRootPath, bool sameRootButDiffVolume)
{
    return copy || !sameRootPath || sameRootButDiffVolume;
}

namespace operation_execution_detail
{
inline bool SameName(const std::wstring& name, const wchar_t* other)
{
    size_t i = 0;
    for (; other[i] != 0 && i < name.size(); ++i)
    {
        wchar_t c = name[i], o = other[i];
        if (c >= L'A' && c <= L'Z')
            c = wchar_t(c - L'A' + L'a');
        if (o >= L'A' && o <= L'Z')
            o = wchar_t(o - L'A' + L'a');
        if (c != o)
            return false;
    }
    return other[i] == 0 && i == name.size();
}
}

inline bool OperationFileSystemIsDisc(const std::wstring& name)
{
    return operation_execution_detail::SameName(name, L"iso9660") || operation_execution_detail::SameName(name, L"udf") ||
           operation_execution_detail::SameName(name, L"cd9660");
}

inline DWORD OperationClearReadonlyMask(bool clearReadOnly, UINT sourceDriveType,
                                        const std::function<bool(std::wstring& name)>& remoteFileSystem)
{
    if (!clearReadOnly)
        return 0xFFFFFFFF;
    if (sourceDriveType == DRIVE_REMOTE)
    {
        std::wstring name;
        if (remoteFileSystem && remoteFileSystem(name) && operation_execution_detail::SameName(name, L"CDFS"))
            return ~DWORD(FILE_ATTRIBUTE_READONLY);
        return 0xFFFFFFFF;
    }
    return sourceDriveType == DRIVE_CDROM ? ~DWORD(FILE_ATTRIBUTE_READONLY) : 0xFFFFFFFF;
}

inline DWORD OperationClearReadonlyMaskWithoutDriveTypes(bool clearReadOnly, const std::wstring& fileSystem)
{
    return clearReadOnly && OperationFileSystemIsDisc(fileSystem) ? ~DWORD(FILE_ATTRIBUTE_READONLY) : 0xFFFFFFFF;
}
