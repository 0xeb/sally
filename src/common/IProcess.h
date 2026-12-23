// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include "SalWinTypes.h"

struct ProcessResult
{
    bool success;
    std::uint32_t errorCode;

    static ProcessResult Ok() { return {true, ERROR_SUCCESS}; }
    static ProcessResult Error(std::uint32_t err) { return {false, err}; }
};

struct ProcessStartInfo
{
    std::wstring applicationName;
    std::wstring commandLine;
    std::wstring workingDirectory;
    std::wstring windowTitle;
    std::vector<wchar_t> environmentBlock;
    bool useEnvironment = false;
    bool inheritHandles = false;
    bool createNewConsole = false;
    bool hideWindow = false;
    std::uint32_t creationFlags = 0;
    bool useShowWindow = false;
    WORD showWindow = SW_SHOWNORMAL;
    bool usePosition = false;
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    bool useSize = false;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    HANDLE hStdInput = nullptr;
    HANDLE hStdOutput = nullptr;
    HANDLE hStdError = nullptr;
};

enum class WaitResult
{
    Signaled,
    Timeout,
    Failed
};

typedef void* HPROCESS;
#define INVALID_HPROCESS nullptr

class IProcess
{
public:
    virtual ~IProcess() = default;

    virtual HPROCESS CreateProcess(const ProcessStartInfo& startInfo) = 0;

    virtual WaitResult WaitForProcess(HPROCESS process, DWORD timeoutMs = INFINITE) = 0;

    virtual ProcessResult GetExitCode(HPROCESS process, DWORD& exitCode) = 0;

    virtual ProcessResult TerminateProcess(HPROCESS process, UINT exitCode) = 0;

    virtual bool IsProcessRunning(HPROCESS process) = 0;

    virtual void CloseProcess(HPROCESS process) = 0;

    virtual HANDLE DetachProcessHandle(HPROCESS process) = 0;

    virtual DWORD GetProcessId(HPROCESS process) = 0;

    virtual HPROCESS OpenProcess(DWORD processId, DWORD desiredAccess) = 0;

    virtual DWORD GetCurrentProcessId() { return 0; }
    virtual void TerminateCurrentProcess(UINT exitCode) { (void)exitCode; }

    virtual ProcessResult CreatePipe(HANDLE& readEnd, HANDLE& writeEnd, bool inheritable)
    { readEnd = writeEnd = nullptr; (void)inheritable; return ProcessResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual ProcessResult DuplicateHandle(HANDLE source, HANDLE& duplicate, bool inheritable)
    { (void)source; duplicate = nullptr; (void)inheritable; return ProcessResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual ProcessResult GetHandleExitCode(HANDLE process, DWORD& exitCode)
    { (void)process; exitCode = 0; return ProcessResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual ProcessResult GetCurrentUserId(std::vector<uint8_t>& sid, std::wstring& text)
    { sid.clear(); text.clear(); return ProcessResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual ProcessResult GetCurrentIntegrityLevel(DWORD& level)
    { level = 0; return ProcessResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual bool IsCurrentUserAdmin() { return false; }
    virtual ProcessResult EnablePrivilege(const wchar_t* name)
    { (void)name; return ProcessResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
};

extern IProcess* gProcess;

IProcess* GetWin32Process();
