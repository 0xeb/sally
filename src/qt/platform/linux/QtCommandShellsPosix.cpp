// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "qt/platform/QtCommandShells.h"

#include "common/CommandLineEdit.h"
#include "common/IExecutableLocator.h"
#include "common/IProcess.h"
#include "common/TerminalCatalog.h"
#include "linux/PosixPath.h"
#include "linux/PosixSettingsServices.h"
#include "linux/PosixSystemServices.h"
#include "texts.rh2"

#include <climits>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__linux__)
#include <linux/binfmts.h>
#endif

extern char** environ;

namespace sally::qt
{
namespace
{
#if defined(__APPLE__)
constexpr TerminalPlatform Platform = TerminalPlatform::Mac;
#else
constexpr TerminalPlatform Platform = TerminalPlatform::Linux;
#endif

TerminalLookup PosixLookup()
{
    TerminalLookup lookup;
    lookup.variable = [](const std::wstring& name) {
        std::wstring value;
        return GetPosixEnvironment()->GetVariable(name.c_str(), value).success ? value : std::wstring();
    };
    lookup.findOnPath = [](const std::wstring& program) {
        ExecutableLocation location;
        return GetPosixExecutableLocator()->FindOnPath(program.c_str(), location).success ? location.executablePath
                                                                                       : std::wstring();
    };
    lookup.readText = [](const std::wstring& path, std::wstring& text) {
        std::ifstream file(SalUtf8FromWide(path), std::ios::binary);
        if (!file)
            return false;
        std::ostringstream bytes;
        bytes << file.rdbuf();
        text = SalWideFromUtf8(bytes.str());
        return true;
    };
    lookup.realPath = [](const std::wstring& path) {
        char resolved[PATH_MAX];
        return ::realpath(SalUtf8FromWide(path).c_str(), resolved) != nullptr ? SalWideFromUtf8(resolved) : path;
    };
    lookup.exists = [](const std::wstring& path) {
        struct stat st;
        return ::stat(SalUtf8FromWide(path).c_str(), &st) == 0;
    };
    return lookup;
}

class PosixCommandShells final : public QtCommandShells
{
public:
    void Refresh(bool) override
    {
        catalog_ = DetectTerminals(Platform, PosixLookup());
    }

    ShellTarget DefaultTarget() const override
    {
        ShellTarget target;
        target.kind = ShellTargetKind::SystemTerminal;
        return target;
    }

    std::vector<ShellChoice> Choices(const std::function<std::wstring(int)>& text) const override
    {
        return TerminalShellChoices(catalog_, text(IDS_SHELL_SYSTEM_TERMINAL));
    }

    bool Resolve(const ShellTarget& requested, ShellTarget& resolved) const override
    {
        if (TerminalFor(catalog_, requested) == nullptr && requested.kind != ShellTargetKind::SystemTerminal)
            return false;
        resolved = requested;
        return true;
    }

    bool Launch(const ShellTarget& target, const std::wstring& folder, const std::wstring&, std::uintptr_t, bool,
                DWORD& error) override
    {
        const TerminalInfo* terminal = TerminalFor(catalog_, target);
        if (terminal == nullptr)
        {
            error = ERROR_FILE_NOT_FOUND;
            return false;
        }
        ProcessStartInfo start;
        start.commandLine = TerminalCommandLine(*terminal, folder);
        start.workingDirectory = folder;
        IProcess* process = GetPosixProcess();
        const HPROCESS handle = process->CreateProcess(start);
        if (handle == INVALID_HPROCESS)
        {
            error = SalGetLastError();
            return false;
        }
        process->CloseProcess(handle);
        return true;
    }

    bool RunScript(const std::vector<sally::usermenu::Run>& runs, bool window, bool keepOpen, const std::wstring& title,
                   std::wstring& script, DWORD& error) override
    {
        return Script(runs, window, keepOpen, title, "sally-usermenu-", script, error);
    }

    bool RunCommandLine(const std::wstring& line, const std::wstring& folder, bool keepOpen, const std::wstring& title,
                        DWORD& error) override
    {
        sally::usermenu::Run run;
        run.command = line;
        run.initDir = folder;
        std::wstring script;
        return Script({run}, true, keepOpen, title, "sally-command-", script, error);
    }

    std::wstring PolicyProgram(const ShellTarget& target) override
    {
        const TerminalInfo* terminal = TerminalFor(catalog_, target);
        return terminal != nullptr ? terminal->path : std::wstring();
    }
    const wchar_t* PolicySeparators() const override { return L"/"; }
    bool PolicyNamesEqual(const std::wstring& a, const std::wstring& b) const override { return a == b; }

    int CommandLineLimit() override
    {
        long argMax = ::sysconf(_SC_ARG_MAX);
        if (argMax <= 0)
            argMax = _POSIX_ARG_MAX;
        long long environmentBytes = static_cast<long long>(sizeof(char*));
        for (char** variable = environ; variable != nullptr && *variable != nullptr; ++variable)
            environmentBytes += static_cast<long long>(std::strlen(*variable) + 1 + sizeof(char*));
        long long argStringMax = 0;
#if defined(MAX_ARG_STRLEN)
#if defined(PAGE_SIZE)
        argStringMax = MAX_ARG_STRLEN;
#else
        {
            const long PAGE_SIZE = ::sysconf(_SC_PAGESIZE);
            argStringMax = MAX_ARG_STRLEN;
        }
#endif
#endif
        return CommandLinePosixLimit(argMax, environmentBytes, argStringMax);
    }

private:
    bool Script(const std::vector<sally::usermenu::Run>& runs, bool window, bool keepOpen, const std::wstring& title,
                const char* prefix, std::wstring& script, DWORD& error)
    {
        const char* tmp = std::getenv("TMPDIR");
        std::string name = std::string(tmp != nullptr && tmp[0] == '/' ? tmp : "/tmp") + "/" + prefix + "XXXXXX.sh";
        const int fd = ::mkstemps(&name[0], 3);
        script = SalWideFromUtf8(name);
        if (fd < 0)
        {
            error = SalWin32ErrorFromErrno(errno);
            return false;
        }
        const std::string text = SalUtf8FromWide(sally::usermenu::ShellScript(runs, keepOpen));
#ifdef __APPLE__
        if (window)
            ::fchmod(fd, S_IRWXU);
#endif
        const bool written = ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
        const int writeError = errno;
        ::close(fd);
        if (!written)
        {
            ::unlink(name.c_str());
            error = SalWin32ErrorFromErrno(writeError);
            return false;
        }
        const std::wstring folder = runs.empty() ? std::wstring() : runs.back().initDir;
        ProcessStartInfo start;
        start.workingDirectory = folder;
        if (window)
        {
            Refresh(false);
            const TerminalInfo* terminal = TerminalFor(catalog_, DefaultTarget());
            if (terminal == nullptr)
            {
                ::unlink(name.c_str());
                error = ERROR_FILE_NOT_FOUND;
                return false;
            }
            start.commandLine = TerminalRunCommandLine(*terminal, folder, {L"/bin/sh", script}, title);
        }
        else
            start.commandLine = L"/bin/sh " + SalQuoteCommandLineArgument(script);
        IProcess* process = GetPosixProcess();
        const HPROCESS handle = process->CreateProcess(start);
        if (handle == INVALID_HPROCESS)
        {
            error = SalGetLastError();
            ::unlink(name.c_str());
            return false;
        }
        process->CloseProcess(handle);
        return true;
    }

    TerminalCatalog catalog_;
};
}

QtCommandShells& QtPlatformCommandShells()
{
    static PosixCommandShells shells;
    return shells;
}
}
