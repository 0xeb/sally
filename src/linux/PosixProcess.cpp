// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef _WIN32

#include "PosixSystemServices.h"
#include "PosixPath.h"

#include "../common/ExternalEnvironment.h"
#include "../common/SalCommandLine.h"
#include "../common/SalSync.h"

#include <atomic>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>

namespace
{
void AddChdir(posix_spawn_file_actions_t& actions, const std::string& directory)
{
#if defined(__APPLE__)
#if defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
    if (__builtin_available(macOS 26.0, *))
    {
        posix_spawn_file_actions_addchdir(&actions, directory.c_str());
        return;
    }
#endif
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    posix_spawn_file_actions_addchdir_np(&actions, directory.c_str());
#pragma clang diagnostic pop
#else
    posix_spawn_file_actions_addchdir_np(&actions, directory.c_str());
#endif
}
}
#include <string>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

#ifndef STILL_ACTIVE
#define STILL_ACTIVE 259u
#endif
#define SAL_SECURITY_MANDATORY_MEDIUM_RID 0x2000u
#define SAL_SECURITY_MANDATORY_HIGH_RID 0x3000u

extern char** environ;

namespace
{
struct CPosixProcessObject : CSalWaitable
{
    pid_t Pid = 0;
    bool Child = true;
    bool ExitKnown = false;
    DWORD ExitCode = STILL_ACTIVE;
    bool Terminated = false;
    UINT TerminateCode = 0;
    std::atomic<int> References{1};

    void Release() override
    {
        if (--References == 0)
            delete this;
    }
};

CPosixProcessObject* ProcessOf(void* handle)
{
    if (handle == nullptr || SalPosixFdOf(handle) >= 0)
        return nullptr;
    return dynamic_cast<CPosixProcessObject*>(static_cast<CSalWaitable*>(handle));
}

void Finish(CPosixProcessObject* process, bool exitKnown, DWORD exitCode)
{
    {
        std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
        process->ExitKnown = exitKnown || process->Terminated;
        process->ExitCode = process->Terminated ? DWORD(process->TerminateCode) : exitCode;
    }
    SalSignalWaitable(process);
    process->Release();
}

void ReapChild(CPosixProcessObject* process)
{
    int status = 0;
    pid_t r;
    do
        r = waitpid(process->Pid, &status, 0);
    while (r < 0 && errno == EINTR);
    DWORD code = 0;
    if (r < 0)
        code = STILL_ACTIVE;
    else if (WIFEXITED(status))
        code = DWORD(WEXITSTATUS(status));
    else if (WIFSIGNALED(status))
        code = DWORD(128 + WTERMSIG(status));
    Finish(process, r >= 0, code);
}

void WatchForeign(CPosixProcessObject* process, int pidfd)
{
    if (pidfd >= 0)
    {
        pollfd p = {pidfd, POLLIN, 0};
        while (poll(&p, 1, -1) < 0 && errno == EINTR)
        {
        }
        close(pidfd);
    }
    else
    {
        while (kill(process->Pid, 0) == 0 || errno == EPERM)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    Finish(process, false, STILL_ACTIVE);
}

std::string NativePath(const std::wstring& path)
{
    std::string native;
    if (!SalPosixPathFromWide(path.c_str(), native))
        native = SalUtf8FromWide(path);
    return native;
}

class PosixProcess : public IProcess
{
public:
    HPROCESS CreateProcess(const ProcessStartInfo& startInfo) override
    {
        std::vector<std::wstring> arguments;
        if (!SalSplitCommandLine(startInfo.commandLine.c_str(), arguments))
            return Fail(ERROR_INVALID_PARAMETER);
        std::wstring program = startInfo.applicationName;
        if (program.empty())
        {
            if (arguments.empty() || arguments[0].empty())
                return Fail(ERROR_INVALID_PARAMETER);
            program = arguments[0];
        }
        if (arguments.empty())
            arguments.push_back(program);

        std::vector<std::string> argStrings;
        for (const std::wstring& a : arguments)
            argStrings.push_back(SalUtf8FromWide(a));
        std::vector<char*> argv;
        for (std::string& a : argStrings)
            argv.push_back(&a[0]);
        argv.push_back(nullptr);

        std::vector<std::string> envStrings;
        std::vector<char*> envp;
        if (startInfo.useEnvironment)
        {
            const std::vector<wchar_t>& block = startInfo.environmentBlock;
            if (block.size() < 2 || block[block.size() - 1] != L'\0' || block[block.size() - 2] != L'\0')
                return Fail(ERROR_INVALID_PARAMETER);
            for (size_t i = 0; i < block.size() && block[i] != L'\0';)
            {
                const std::wstring entry(&block[i]);
                envStrings.push_back(SalUtf8FromWide(entry));
                i += entry.size() + 1;
            }
            for (std::string& e : envStrings)
                envp.push_back(&e[0]);
            envp.push_back(nullptr);
        }
        else
        {
            std::vector<std::string> current;
            for (char** variable = environ; variable != nullptr && *variable != nullptr; ++variable)
                current.emplace_back(*variable);
            envStrings = sally::environment::ExternalEnvironment(current);
            for (std::string& e : envStrings)
                envp.push_back(&e[0]);
            envp.push_back(nullptr);
        }

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        const HANDLE standard[3] = {startInfo.hStdInput, startInfo.hStdOutput, startInfo.hStdError};
        for (int i = 0; i < 3; i++)
        {
            if (standard[i] == nullptr)
                continue;
            const int fd = SalPosixFdOf(standard[i]);
            if (fd < 0)
            {
                posix_spawn_file_actions_destroy(&actions);
                return Fail(ERROR_INVALID_HANDLE);
            }
            posix_spawn_file_actions_adddup2(&actions, fd, i);
        }
        const std::string directory = startInfo.workingDirectory.empty() ? std::string()
                                                                         : NativePath(startInfo.workingDirectory);
        if (!directory.empty())
            AddChdir(actions, directory);

        posix_spawnattr_t attributes;
        posix_spawnattr_init(&attributes);
        sigset_t none, all;
        sigemptyset(&none);
        sigfillset(&all);
        posix_spawnattr_setsigmask(&attributes, &none);
        posix_spawnattr_setsigdefault(&attributes, &all);
        posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);

        const std::string path = NativePath(program);
        pid_t pid = 0;
        char** environment = envp.data();
        const int error = path.find('/') != std::string::npos
                              ? posix_spawn(&pid, path.c_str(), &actions, &attributes, argv.data(), environment)
                              : posix_spawnp(&pid, path.c_str(), &actions, &attributes, argv.data(), environment);
        posix_spawnattr_destroy(&attributes);
        posix_spawn_file_actions_destroy(&actions);
        if (error != 0)
            return Fail(SalWin32ErrorFromErrno(error));

        CPosixProcessObject* process = new CPosixProcessObject;
        process->Pid = pid;
        process->ManualReset = true;
        process->References = 2;
        std::thread(ReapChild, process).detach();
        return process;
    }

    WaitResult WaitForProcess(HPROCESS process, DWORD timeoutMs) override
    {
        if (ProcessOf(process) == nullptr)
            return WaitResult::Failed;
        switch (SalWaitForSingleObject(process, timeoutMs))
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
        return GetHandleExitCode(process, exitCode);
    }

    ProcessResult TerminateProcess(HPROCESS process, UINT exitCode) override
    {
        CPosixProcessObject* p = ProcessOf(process);
        if (p == nullptr)
            return ProcessResult::Error(ERROR_INVALID_HANDLE);
        {
            std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
            if (p->Signaled)
                return ProcessResult::Error(ERROR_ACCESS_DENIED);
            p->Terminated = true;
            p->TerminateCode = exitCode;
        }
        if (kill(p->Pid, SIGKILL) != 0)
            return ProcessResult::Error(SalWin32ErrorFromErrno(errno));
        return ProcessResult::Ok();
    }

    bool IsProcessRunning(HPROCESS process) override
    {
        CPosixProcessObject* p = ProcessOf(process);
        if (p == nullptr)
            return false;
        std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
        return !p->Signaled;
    }

    void CloseProcess(HPROCESS process) override
    {
        if (CPosixProcessObject* p = ProcessOf(process))
            p->Release();
    }

    HANDLE DetachProcessHandle(HPROCESS process) override
    {
        if (ProcessOf(process) == nullptr)
        {
            SalSetLastError(ERROR_INVALID_HANDLE);
            return nullptr;
        }
        return process;
    }

    DWORD GetProcessId(HPROCESS process) override
    {
        CPosixProcessObject* p = ProcessOf(process);
        return p != nullptr ? DWORD(p->Pid) : 0;
    }

    HPROCESS OpenProcess(DWORD processId, DWORD desiredAccess) override
    {
        (void)desiredAccess;
        if (processId == 0)
            return Fail(ERROR_INVALID_PARAMETER);
        if (kill(pid_t(processId), 0) != 0)
            return Fail(errno == EPERM ? ERROR_ACCESS_DENIED : ERROR_INVALID_PARAMETER);
#ifdef SYS_pidfd_open
        const int pidfd = int(syscall(SYS_pidfd_open, pid_t(processId), 0));
#else
        const int pidfd = -1;
#endif
        CPosixProcessObject* process = new CPosixProcessObject;
        process->Pid = pid_t(processId);
        process->Child = false;
        process->References = 2;
        std::thread(WatchForeign, process, pidfd).detach();
        return process;
    }

    DWORD GetCurrentProcessId() override { return DWORD(getpid()); }

    void TerminateCurrentProcess(UINT exitCode) override { _exit(int(exitCode)); }

    ProcessResult CreatePipe(HANDLE& readEnd, HANDLE& writeEnd, bool inheritable) override
    {
        readEnd = writeEnd = nullptr;
        int fds[2];
#if defined(__APPLE__)
        if (pipe(fds) != 0)
            return ProcessResult::Error(SalWin32ErrorFromErrno(errno));
        if (!inheritable)
            for (const int fd : fds)
                if (fcntl(fd, F_SETFD, FD_CLOEXEC) == -1)
                {
                    const int error = errno;
                    close(fds[0]);
                    close(fds[1]);
                    return ProcessResult::Error(SalWin32ErrorFromErrno(error));
                }
#else
        if (pipe2(fds, inheritable ? 0 : O_CLOEXEC) != 0)
            return ProcessResult::Error(SalWin32ErrorFromErrno(errno));
#endif
        readEnd = SalPosixWrapFd(fds[0]);
        writeEnd = SalPosixWrapFd(fds[1]);
        return ProcessResult::Ok();
    }

    ProcessResult DuplicateHandle(HANDLE source, HANDLE& duplicate, bool inheritable) override
    {
        duplicate = nullptr;
        const int fd = SalPosixFdOf(source);
        if (fd < 0)
            return ProcessResult::Error(ERROR_INVALID_HANDLE);
        const int copy = fcntl(fd, inheritable ? F_DUPFD : F_DUPFD_CLOEXEC, 0);
        if (copy < 0)
            return ProcessResult::Error(SalWin32ErrorFromErrno(errno));
        duplicate = SalPosixWrapFd(copy);
        return ProcessResult::Ok();
    }

    ProcessResult GetHandleExitCode(HANDLE process, DWORD& exitCode) override
    {
        exitCode = 0;
        CPosixProcessObject* p = ProcessOf(process);
        if (p == nullptr)
            return ProcessResult::Error(ERROR_INVALID_HANDLE);
        std::lock_guard<std::mutex> guard(sal_sync_detail::Lock());
        if (!p->Signaled)
        {
            exitCode = STILL_ACTIVE;
            return ProcessResult::Ok();
        }
        if (!p->ExitKnown)
            return ProcessResult::Error(ERROR_NOT_SUPPORTED);
        exitCode = p->ExitCode;
        return ProcessResult::Ok();
    }

    ProcessResult GetCurrentUserId(std::vector<uint8_t>& sid, std::wstring& text) override
    {
        const uint32_t uid = uint32_t(geteuid());
        sid = {1, 2, 0, 0, 0, 0, 0, 22};
        const uint32_t subAuthorities[2] = {1, uid};
        for (uint32_t value : subAuthorities)
            for (int i = 0; i < 4; i++)
                sid.push_back(uint8_t(value >> (8 * i)));
        text = L"S-1-22-1-" + std::to_wstring(uid);
        return ProcessResult::Ok();
    }

    ProcessResult GetCurrentIntegrityLevel(DWORD& level) override
    {
        level = geteuid() == 0 ? SAL_SECURITY_MANDATORY_HIGH_RID : SAL_SECURITY_MANDATORY_MEDIUM_RID;
        return ProcessResult::Ok();
    }

    bool IsCurrentUserAdmin() override { return geteuid() == 0; }

    ProcessResult EnablePrivilege(const wchar_t* name) override
    {
        return ProcessResult::Error(name == nullptr ? ERROR_INVALID_PARAMETER : ERROR_NOT_SUPPORTED);
    }

private:
    static HPROCESS Fail(DWORD error)
    {
        SalSetLastError(error);
        return INVALID_HPROCESS;
    }
};

PosixProcess g_posixProcess;
}

IProcess* GetPosixProcess() { return &g_posixProcess; }

#endif
