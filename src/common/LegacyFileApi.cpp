// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LegacyFileApi.h"

#include "IFileSystem.h"

DWORD SalSetFilePointerCompat(HANDLE file, LONG distanceLow, PLONG distanceHigh, DWORD moveMethod)
{
    const int64_t distance = distanceHigh != NULL
                                 ? (int64_t)(((uint64_t)(DWORD)*distanceHigh << 32) | (DWORD)distanceLow)
                                 : (int64_t)distanceLow;
    uint64_t position = 0;
    const FileResult moved = gFileSystem->SeekHandle(file, distance, moveMethod, &position);
    if (!moved.success)
    {
        SetLastError(moved.errorCode);
        return INVALID_SET_FILE_POINTER;
    }
    if (distanceHigh != NULL)
        *distanceHigh = (LONG)(position >> 32);
    else if ((position >> 32) != 0)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return INVALID_SET_FILE_POINTER;
    }
    SetLastError(NO_ERROR);
    return (DWORD)position;
}

DWORD SalGetFileSizeCompat(HANDLE file, LPDWORD sizeHigh)
{
    uint64_t size = 0;
    const FileResult queried = gFileSystem->GetHandleFileSize(file, &size);
    if (!queried.success)
    {
        SetLastError(queried.errorCode);
        return INVALID_FILE_SIZE;
    }
    if (sizeHigh != NULL)
        *sizeHigh = (DWORD)(size >> 32);
    SetLastError(NO_ERROR);
    return (DWORD)size;
}
