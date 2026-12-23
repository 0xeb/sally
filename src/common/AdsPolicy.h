// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <string.h>

#include "lang/lang.rh"

inline BOOL ShouldReportADSProbeError(const wchar_t* sourcePath, DWORD adsWinError, BOOL sourcePathIsNet)
{
    if (adsWinError == NO_ERROR)
        return FALSE;

    if (adsWinError == ERROR_INVALID_FUNCTION &&
        sourcePath != NULL && _wcsnicmp(sourcePath, L"\\\\tsclient\\", 11) == 0)
    {
        return FALSE;
    }

    if ((adsWinError == ERROR_INVALID_PARAMETER || adsWinError == ERROR_NO_MORE_ITEMS) &&
        sourcePathIsNet)
    {
        return FALSE;
    }

    return TRUE;
}

inline int NormalizeADSReadErrorResponse(int res, BOOL* ignoreAll)
{
    switch (res)
    {
    case IDRETRY:
    case IDCANCEL:
    case IDB_IGNORE:
        return res;

    case IDB_IGNOREALL:
        if (ignoreAll != NULL)
            *ignoreAll = TRUE;
        return IDB_IGNORE;

    default:
        return IDB_IGNORE;
    }
}
