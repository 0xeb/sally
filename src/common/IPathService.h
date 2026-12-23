// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"
#include <cstdint>
#include <string>

struct PathResult
{
    bool success;
    std::uint32_t errorCode;

    static PathResult Ok() { return {true, ERROR_SUCCESS}; }
    static PathResult Error(std::uint32_t err) { return {false, err}; }
};

class IPathService
{
public:
    virtual ~IPathService() {}

    virtual PathResult PrepareForIo(const wchar_t* path, std::wstring& outPath) = 0;

    virtual PathResult PrepareEnumerationPattern(const wchar_t* path, const wchar_t* pattern,
                                                 std::wstring& outPath) = 0;

    virtual PathResult GetCurrentDirectory(std::wstring& outPath) = 0;

    virtual PathResult GetModuleFileName(HMODULE module, std::wstring& outPath) = 0;

    virtual PathResult GetTempPath(std::wstring& outPath) = 0;

    virtual PathResult GetFullPathName(const wchar_t* inputPath, std::wstring& outPath) = 0;

    virtual PathResult QueryShortPath(const wchar_t* path, std::wstring& outPath)
    { (void)path; (void)outPath; return PathResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual PathResult QueryPathFromFileUrl(const wchar_t* url, std::wstring& outPath)
    { (void)url; (void)outPath; return PathResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual PathResult ParseIconLocation(std::wstring& location, int* iconIndex)
    { (void)location; if (iconIndex) *iconIndex = 0; return PathResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
};

extern IPathService* gPathService;

IPathService* GetWin32PathService();
