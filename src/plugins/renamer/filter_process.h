// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <cstddef>
#include <string>

namespace sally::renamer
{
    inline constexpr size_t WindowsCommandLineLimit = 32767;
    enum class FilterState
    {
        Completed,
        Cancelled,
        Failed
    };
    struct FilterResult
    {
        FilterState State = FilterState::Failed;
        DWORD Error = ERROR_SUCCESS;
        DWORD ExitCode = 0;
    };
    class IFilterProgress
    {
    public:
        virtual ~IFilterProgress() = default;
        virtual bool KeepRunning() = 0;
    };

    FilterResult RunFilterProcess(const std::wstring& commandLine, const wchar_t* directory,
                                  HANDLE input, HANDLE output, HANDLE error, IFilterProgress& progress);
}
