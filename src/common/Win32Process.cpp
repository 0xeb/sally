// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "IProcess.h"
#include "common/SalSync.h"
#include <sddl.h>
#include <cstdlib>
#include <string.h>
#include <new>
#include <vector>

struct ProcessState
{
    HANDLE hProcess;
    HANDLE hThread;
    DWORD processId;
};

class Win32Process : public IProcess
{
public:
    HPROCESS CreateProcess(const ProcessStartInfo& startInfo) override
    {
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;

        memset(&si, 0, sizeof(si));
        si.cb = sizeof(si);
        si.lpTitle = startInfo.windowTitle.empty()
                         ? nullptr
                         : const_cast<LPWSTR>(startInfo.windowTitle.c_str());

        if (startInfo.hideWindow)
        {
            si.dwFlags |= STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
        }
        else if (startInfo.useShowWindow)
        {
            si.dwFlags |= STARTF_USESHOWWINDOW;
            si.wShowWindow = startInfo.showWindow;
        }

        if (startInfo.usePosition)
        {
            si.dwFlags |= STARTF_USEPOSITION;
            si.dwX = startInfo.x;
            si.dwY = startInfo.y;
        }

        if (startInfo.useSize)
        {
            si.dwFlags |= STARTF_USESIZE;
            si.dwXSize = startInfo.width;
            si.dwYSize = startInfo.height;
        }

        if (startInfo.hStdInput || startInfo.hStdOutput || startInfo.hStdError)
        {
            si.dwFlags |= STARTF_USESTDHANDLES;
            si.hStdInput = startInfo.hStdInput;
            si.hStdOutput = startInfo.hStdOutput;
            si.hStdError = startInfo.hStdError;
        }

        DWORD flags = startInfo.creationFlags;
        if (startInfo.createNewConsole)
            flags |= CREATE_NEW_CONSOLE;

        LPVOID environment = nullptr;
        if (startInfo.useEnvironment)
        {
            if (startInfo.environmentBlock.size() < 2 ||
                startInfo.environmentBlock[startInfo.environmentBlock.size() - 1] != L'\0' ||
                startInfo.environmentBlock[startInfo.environmentBlock.size() - 2] != L'\0')
            {
                SetLastError(ERROR_INVALID_PARAMETER);
                return INVALID_HPROCESS;
            }
            environment = const_cast<wchar_t*>(startInfo.environmentBlock.data());
            flags |= CREATE_UNICODE_ENVIRONMENT;
        }

        std::vector<wchar_t> commandLine;
        try
        {
            if (!startInfo.commandLine.empty())
            {
                commandLine.assign(startInfo.commandLine.begin(),
                                   startInfo.commandLine.end());
                commandLine.push_back(L'\0');
            }
        }
        catch (const std::bad_alloc&)
        {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return INVALID_HPROCESS;
        }

        BOOL result = ::CreateProcessW(
            startInfo.applicationName.empty() ? nullptr : startInfo.applicationName.c_str(),
            commandLine.empty() ? nullptr : commandLine.data(),
            nullptr,
            nullptr,
            startInfo.inheritHandles ? TRUE : FALSE,
            flags,
            environment,
            startInfo.workingDirectory.empty() ? nullptr : startInfo.workingDirectory.c_str(),
            &si,
            &pi);

        if (!result)
            return INVALID_HPROCESS;

        ::CloseHandle(pi.hThread);

        ProcessState* state = (ProcessState*)malloc(sizeof(ProcessState));
        if (!state)
        {
            ::CloseHandle(pi.hProcess);
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return INVALID_HPROCESS;
        }

        state->hProcess = pi.hProcess;
        state->hThread = nullptr;
        state->processId = pi.dwProcessId;

        return static_cast<HPROCESS>(state);
    }

    WaitResult WaitForProcess(HPROCESS process, DWORD timeoutMs) override
    {
        if (!process)
            return WaitResult::Failed;

        ProcessState* state = static_cast<ProcessState*>(process);
        DWORD result = SalWaitForSingleObject(state->hProcess, timeoutMs);

        switch (result)
        {
            case WAIT_OBJECT_0:
                return WaitResult::Signaled;
            case WAIT_TIMEOUT:
                return WaitResult::Timeout;
            default:
                return WaitResult::Failed;
        }
    }

    ProcessResult GetExitCode(HPROCESS process, DWORD& exitCode) override
    {
        if (!process)
            return ProcessResult::Error(ERROR_INVALID_HANDLE);

        ProcessState* state = static_cast<ProcessState*>(process);
        if (!::GetExitCodeProcess(state->hProcess, &exitCode))
            return ProcessResult::Error(GetLastError());

        return ProcessResult::Ok();
    }

    ProcessResult TerminateProcess(HPROCESS process, UINT exitCode) override
    {
        if (!process)
            return ProcessResult::Error(ERROR_INVALID_HANDLE);

        ProcessState* state = static_cast<ProcessState*>(process);
        if (!::TerminateProcess(state->hProcess, exitCode))
            return ProcessResult::Error(GetLastError());

        return ProcessResult::Ok();
    }

    bool IsProcessRunning(HPROCESS process) override
    {
        if (!process)
            return false;

        ProcessState* state = static_cast<ProcessState*>(process);
        DWORD result = SalWaitForSingleObject(state->hProcess, 0);
        return result == WAIT_TIMEOUT;
    }

    void CloseProcess(HPROCESS process) override
    {
        if (!process)
            return;

        ProcessState* state = static_cast<ProcessState*>(process);
        if (state->hProcess)
            ::CloseHandle(state->hProcess);
        free(state);
    }

    HANDLE DetachProcessHandle(HPROCESS process) override
    {
        if (!process)
        {
            SetLastError(ERROR_INVALID_HANDLE);
            return NULL;
        }

        ProcessState* state = static_cast<ProcessState*>(process);
        HANDLE hProcess = state->hProcess;
        state->hProcess = NULL;
        free(state);
        if (hProcess == NULL)
            SetLastError(ERROR_INVALID_HANDLE);
        return hProcess;
    }

    DWORD GetProcessId(HPROCESS process) override
    {
        if (!process)
            return 0;

        ProcessState* state = static_cast<ProcessState*>(process);
        return state->processId;
    }

    DWORD GetCurrentProcessId() override
    {
        return ::GetCurrentProcessId();
    }

    void TerminateCurrentProcess(UINT exitCode) override
    {
        ::TerminateProcess(::GetCurrentProcess(), exitCode);
    }

    ProcessResult CreatePipe(HANDLE& readEnd, HANDLE& writeEnd, bool inheritable) override
    {
        SECURITY_ATTRIBUTES sa;
        sa.nLength = sizeof(sa);
        sa.lpSecurityDescriptor = NULL;
        sa.bInheritHandle = inheritable ? TRUE : FALSE;
        if (!::CreatePipe(&readEnd, &writeEnd, &sa, 0))
        {
            readEnd = writeEnd = nullptr;
            return ProcessResult::Error(GetLastError());
        }
        return ProcessResult::Ok();
    }

    ProcessResult DuplicateHandle(HANDLE source, HANDLE& duplicate, bool inheritable) override
    {
        if (!::DuplicateHandle(::GetCurrentProcess(), source, ::GetCurrentProcess(), &duplicate, 0,
                               inheritable ? TRUE : FALSE, DUPLICATE_SAME_ACCESS))
        {
            duplicate = nullptr;
            return ProcessResult::Error(GetLastError());
        }
        return ProcessResult::Ok();
    }

    ProcessResult GetHandleExitCode(HANDLE process, DWORD& exitCode) override
    {
        if (!::GetExitCodeProcess(process, &exitCode))
            return ProcessResult::Error(GetLastError());
        return ProcessResult::Ok();
    }

    ProcessResult GetCurrentUserId(std::vector<uint8_t>& sid, std::wstring& text) override
    {
        sid.clear();
        text.clear();
        std::vector<BYTE> user;
        ProcessResult r = QueryToken(TokenUser, user);
        if (!r.success)
            return r;
        PSID userSid = reinterpret_cast<PTOKEN_USER>(user.data())->User.Sid;
        if (!IsValidSid(userSid))
            return ProcessResult::Error(ERROR_INVALID_SID);
        const BYTE* bytes = static_cast<const BYTE*>(userSid);
        sid.assign(bytes, bytes + GetLengthSid(userSid));
        LPWSTR printable = nullptr;
        if (!ConvertSidToStringSidW(userSid, &printable))
            return ProcessResult::Error(GetLastError());
        try
        {
            text = printable;
        }
        catch (...)
        {
            LocalFree(printable);
            throw;
        }
        LocalFree(printable);
        return ProcessResult::Ok();
    }

    ProcessResult GetCurrentIntegrityLevel(DWORD& level) override
    {
        level = 0;
        std::vector<BYTE> label;
        ProcessResult r = QueryToken(TokenIntegrityLevel, label);
        if (!r.success)
            return r;
        PSID labelSid = reinterpret_cast<PTOKEN_MANDATORY_LABEL>(label.data())->Label.Sid;
        level = *GetSidSubAuthority(labelSid, (DWORD)(UCHAR)(*GetSidSubAuthorityCount(labelSid) - 1));
        return ProcessResult::Ok();
    }

    bool IsCurrentUserAdmin() override
    {
        std::vector<BYTE> groups;
        if (!QueryToken(TokenGroups, groups).success)
            return false;
        SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
        PSID adminSid = nullptr;
        if (!AllocateAndInitializeSid(&ntAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS,
                                      0, 0, 0, 0, 0, 0, &adminSid))
            return false;
        const TOKEN_GROUPS* list = reinterpret_cast<const TOKEN_GROUPS*>(groups.data());
        bool member = false;
        for (DWORD i = 0; i < list->GroupCount && !member; i++)
            member = EqualSid(adminSid, list->Groups[i].Sid) != FALSE;
        FreeSid(adminSid);
        return member;
    }

    ProcessResult EnablePrivilege(const wchar_t* name) override
    {
        LUID value;
        if (name == nullptr || !LookupPrivilegeValueW(NULL, name, &value))
            return ProcessResult::Error(name == nullptr ? ERROR_INVALID_PARAMETER : GetLastError());
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
            return ProcessResult::Error(GetLastError());
        TOKEN_PRIVILEGES privileges;
        privileges.PrivilegeCount = 1;
        privileges.Privileges[0].Luid = value;
        privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        const BOOL adjusted = AdjustTokenPrivileges(token, FALSE, &privileges, sizeof(privileges), NULL, NULL);
        const DWORD err = GetLastError();
        ::CloseHandle(token);
        if (!adjusted || err != ERROR_SUCCESS)
            return ProcessResult::Error(err != ERROR_SUCCESS ? err : ERROR_ACCESS_DENIED);
        return ProcessResult::Ok();
    }

    HPROCESS OpenProcess(DWORD processId, DWORD desiredAccess) override
    {
        HANDLE hProcess = ::OpenProcess(desiredAccess, FALSE, processId);
        if (!hProcess)
            return INVALID_HPROCESS;

        ProcessState* state = (ProcessState*)malloc(sizeof(ProcessState));
        if (!state)
        {
            ::CloseHandle(hProcess);
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return INVALID_HPROCESS;
        }

        state->hProcess = hProcess;
        state->hThread = nullptr;
        state->processId = processId;

        return static_cast<HPROCESS>(state);
    }

private:
    static ProcessResult QueryToken(TOKEN_INFORMATION_CLASS type, std::vector<BYTE>& data)
    {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
            return ProcessResult::Error(GetLastError());
        DWORD size = 0;
        DWORD err = ERROR_SUCCESS;
        data.clear();
        for (;;)
        {
            if (GetTokenInformation(token, type, data.empty() ? NULL : data.data(), (DWORD)data.size(), &size))
                break;
            err = GetLastError();
            if (err != ERROR_INSUFFICIENT_BUFFER || size <= data.size())
                break;
            err = ERROR_SUCCESS;
            data.assign(size, 0);
        }
        ::CloseHandle(token);
        if (err != ERROR_SUCCESS || data.empty())
            return ProcessResult::Error(err != ERROR_SUCCESS ? err : ERROR_INVALID_DATA);
        return ProcessResult::Ok();
    }
};

static Win32Process g_win32Process;
IProcess* gProcess = &g_win32Process;

IProcess* GetWin32Process()
{
    return &g_win32Process;
}
