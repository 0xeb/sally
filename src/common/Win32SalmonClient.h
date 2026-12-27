// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <string>

struct CSalmonSharedMemory;

namespace sally::salmon
{
// Standalone Windows crash-reporter client over native's CSalmonSharedMemory v5 protocol
// (src/salmoncl.h): starts utils\salmon.exe, installs a top-level unhandled exception filter
// that triggers salmon's out-of-process minidump and writes the paired .TXT report, and
// forwards SetSLG / CheckBugs notifications.
class Win32SalmonClient
{
public:
    static Win32SalmonClient& Instance();

    Win32SalmonClient(const Win32SalmonClient&) = delete;
    Win32SalmonClient& operator=(const Win32SalmonClient&) = delete;

    // Initializes shared memory, starts utils\salmon.exe, and optionally installs the unhandled exception filter.
    bool Init(const wchar_t* initialSlgName = L"", bool installExceptionFilter = true);
    void Shutdown();

    DWORD SalmonPid() const { return salmonPid_; }
    bool IsSalmonRunning() const;

    void SetLanguage(const std::wstring& slgName, const std::wstring& missingTitle, const std::wstring& missingText);
    void CheckBugs(const std::wstring& missingTitle, const std::wstring& missingText);
    void OfferReports(); // user-requested report center; leaves the application responsive
    std::wstring ReportDirectory() const;

    // Trigger salmon to write the minidump and wait for Done; returns "<BugPath>\<BaseName>.TXT" or empty.
    std::wstring FireAndWait(const EXCEPTION_POINTERS* exceptionInfo);

    // Format and write the ANSI .TXT report alongside the minidump (parsed by salmon/crash_issue.cpp).
    static bool WriteTextReport(const std::wstring& path, const EXCEPTION_POINTERS* exceptionInfo);

private:
    Win32SalmonClient() = default;
    ~Win32SalmonClient();

    void ReportMissingOnce(const std::wstring& title, const std::wstring& text);
    static LONG WINAPI TopLevelExceptionFilter(EXCEPTION_POINTERS* exceptionInfo);

    HANDLE fileMapping_ = nullptr;
    CSalmonSharedMemory* sharedMemory_ = nullptr;
    HANDLE salmonProcess_ = nullptr;
    DWORD salmonPid_ = 0;
    LPTOP_LEVEL_EXCEPTION_FILTER previousFilter_ = nullptr;
    bool filterInstalled_ = false;
    bool missingReported_ = false;
};
} // namespace sally::salmon
