// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include "SalWinTypes.h"

struct ExecutableLocationResult
{
    bool success;
    DWORD errorCode;

    static ExecutableLocationResult Ok() { return {true, ERROR_SUCCESS}; }
    static ExecutableLocationResult Error(DWORD errorCode) { return {false, errorCode}; }
};

enum class ExecutableLocationKind
{
    Direct,
    AppExecutionAlias,
    Unresolved,
};

struct ExecutableLocation
{
    ExecutableLocationKind kind = ExecutableLocationKind::Direct;
    std::wstring executablePath;
    std::wstring targetPath;
    std::wstring packageFamilyName;
};

class IExecutableLocator
{
public:
    virtual ~IExecutableLocator() = default;
    virtual ExecutableLocationResult FindOnPath(const wchar_t* executable,
                                                ExecutableLocation& location) = 0;
};

extern IExecutableLocator* gExecutableLocator;
IExecutableLocator* GetWin32ExecutableLocator();
