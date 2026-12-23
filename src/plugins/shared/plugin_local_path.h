// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <new>
#include <stdexcept>
#include <string>
#include <vector>

#include "../../common/IPathService.h"

inline bool PreparePluginLocalPathForIo(const wchar_t* fileName, std::wstring& ioPath)
{
    if (fileName == NULL || fileName[0] == L'\0')
    {
        SetLastError(ERROR_INVALID_NAME);
        return false;
    }

    try
    {
        const std::wstring source(fileName);
        std::wstring prepared;
        if (source.compare(0, 4, L"\\\\?\\") == 0 ||
            source.compare(0, 4, L"\\\\.\\") == 0)
        {
            prepared = source;
        }
        else
        {
            std::wstring absolute;
            const PathResult resolved = gPathService->GetFullPathName(source.c_str(), absolute);
            if (!resolved.success)
            {
                SetLastError(resolved.errorCode);
                return false;
            }

#ifdef _WIN32
            for (wchar_t& ch : absolute)
                if (ch == L'/')
                    ch = L'\\';
            prepared = absolute.compare(0, 2, L"\\\\") == 0
                           ? L"\\\\?\\UNC\\" + absolute.substr(2)
                           : L"\\\\?\\" + absolute;
#else
            prepared = absolute;
#endif
        }
        ioPath.swap(prepared);
        return true;
    }
    catch (const std::bad_alloc&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return false;
    }
    catch (const std::length_error&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return false;
    }
}
