// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include "SalWinTypes.h"

struct EnvResult
{
    bool success;
    DWORD errorCode;

    static EnvResult Ok() { return {true, ERROR_SUCCESS}; }
    static EnvResult Error(DWORD err) { return {false, err}; }

    bool notFound() const { return errorCode == ERROR_ENVVAR_NOT_FOUND; }
};

class IEnvironment
{
public:
    virtual ~IEnvironment() = default;

    virtual EnvResult GetVariable(const wchar_t* name, std::wstring& value) = 0;
    virtual EnvResult SetVariable(const wchar_t* name, const wchar_t* value) = 0;

    virtual EnvResult GetTempPath(std::wstring& path) = 0;
    virtual EnvResult GetSystemDirectory(std::wstring& path) = 0;
    virtual EnvResult GetWindowsDirectory(std::wstring& path) = 0;

    virtual EnvResult GetCurrentDirectory(std::wstring& path) = 0;
    virtual EnvResult SetCurrentDirectory(const wchar_t* path) = 0;

    virtual EnvResult ExpandEnvironmentStrings(const wchar_t* source, std::wstring& expanded) = 0;

    virtual EnvResult GetComputerName(std::wstring& name) = 0;
    virtual EnvResult GetUserName(std::wstring& name) = 0;

    virtual EnvResult GetEnvironmentBlock(std::vector<std::wstring>& entries)
    { entries.clear(); return EnvResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
};

extern IEnvironment* gEnvironment;

IEnvironment* GetWin32Environment();
