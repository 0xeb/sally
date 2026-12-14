// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>

// The inherited PE parser uses DWORD offsets. Refuse a larger mapping before
// narrowing its length; a truncated length must never describe a full view.
inline bool ReadPeViewerFileSize(HANDLE file, DWORD& output)
{
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size))
        return false;
    if (size.QuadPart < 0 || static_cast<ULONGLONG>(size.QuadPart) > MAXDWORD)
    {
        SetLastError(ERROR_FILE_TOO_LARGE);
        return false;
    }
    output = static_cast<DWORD>(size.QuadPart);
    return true;
}
