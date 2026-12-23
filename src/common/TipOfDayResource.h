// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ModuleRelativePath.h"
#include "IPathService.h"

#include <windows.h>
#include <functional>
#include <limits>
#include <new>
#include <stdexcept>
#include <string>

namespace sally::tip_of_day
{
inline constexpr const wchar_t* kTipsRelativePathW = L"help\\tips.txt";

inline bool BuildModuleRelativePathFromModulePathW(const wchar_t* modulePath,
                                                   const wchar_t* relativePath,
                                                   std::wstring& result)
{
    return sally::path::BuildModuleRelativePath(modulePath, relativePath, result);
}

inline bool BuildModuleRelativePathW(HINSTANCE module, const wchar_t* relativePath, std::wstring& result)
{
    std::wstring modulePath;
    const PathResult named = gPathService->GetModuleFileName(module, modulePath);
    if (!named.success)
    {
        SetLastError(named.errorCode);
        return false;
    }
    return BuildModuleRelativePathFromModulePathW(modulePath.c_str(), relativePath, result);
}

using TipsFileOpener = std::function<HANDLE(const wchar_t*)>;

inline HANDLE OpenTipsFileForReadAtPathW(const wchar_t* fileName, const TipsFileOpener& openFile)
{
    return openFile(fileName);
}

inline HANDLE OpenTipsFileForReadW(HINSTANCE module, std::wstring& fileName,
                                   const TipsFileOpener& openFile)
{
    if (!BuildModuleRelativePathW(module, kTipsRelativePathW, fileName))
    {
        fileName = kTipsRelativePathW;
        SetLastError(ERROR_PATH_NOT_FOUND);
        return INVALID_HANDLE_VALUE;
    }
    return OpenTipsFileForReadAtPathW(fileName.c_str(), openFile);
}
}
