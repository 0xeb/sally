// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "qt/platform/QtCommandShells.h"

#include "common/CommandLineEdit.h"
#include "common/CommandShellService.h"
#include "common/Win32TextCodec.h"
#include "common/IExecutableLocator.h"
#include "common/WindowsTerminalService.h"
#include "qt/platform/QtPlatformServices.h"
#include "texts.rh2"

#include <thread>

namespace sally::qt
{
namespace
{
bool DefaultWindowPosition(HWND owner, POINT& position)
{
    if (owner == nullptr)
        return false;
    owner = GetAncestor(owner, GA_ROOT);
    HMONITOR monitor = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info) || (info.dwFlags & MONITORINFOF_PRIMARY) != 0)
        return false;
    HWND probe = CreateWindowExW(0, L"STATIC", nullptr, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                 CW_USEDEFAULT, CW_USEDEFAULT, owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (probe == nullptr)
        return false;
    RECT r{};
    GetWindowRect(probe, &r);
    int dx = 0, dy = 0;
    HMONITOR chosen = MonitorFromWindow(probe, MONITOR_DEFAULTTONEAREST);
    if (chosen != monitor)
    {
        MONITORINFO other{};
        other.cbSize = sizeof(other);
        GetMonitorInfoW(chosen, &other);
        dx = info.rcMonitor.left - other.rcMonitor.left;
        dy = info.rcMonitor.top - other.rcMonitor.top;
    }
    DestroyWindow(probe);
    position.x = r.left + dx;
    position.y = r.top + dy;
    return true;
}

class Win32CommandShells final : public QtCommandShells
{
public:
    void Refresh(bool force) override { catalog_ = terminal_.Refresh(force); }

    ShellTarget DefaultTarget() const override { return ShellTarget{}; }

    std::vector<ShellChoice> Choices(const std::function<std::wstring(int)>& text) const override
    {
        return WindowsShellChoices(catalog_, text(IDS_SHELL_COMSPEC), text(IDS_SHELL_WT_DEFAULT));
    }

    bool Resolve(const ShellTarget& requested, ShellTarget& resolved) const override
    {
        if (requested.kind == ShellTargetKind::ComSpec)
        {
            resolved = requested;
            return true;
        }
        return catalog_.installed && terminal_.ResolveTarget(requested, resolved);
    }

    bool Launch(const ShellTarget& target, const std::wstring& folder, const std::wstring& title, std::uintptr_t owner,
                bool administrator, DWORD& error) override
    {
        POINT position{};
        const bool usePosition = DefaultWindowPosition(reinterpret_cast<HWND>(owner), position);
        CommandShellResult result = CommandShellResult::Error(ERROR_INVALID_PARAMETER);
        if (target.kind == ShellTargetKind::ComSpec)
        {
            CommandShellRequest request;
            request.runAsAdministrator = administrator;
            request.owner = reinterpret_cast<HWND>(owner);
            request.workingDirectory = folder;
            request.windowTitle = title;
            request.useShowWindow = true;
            request.showWindow = SW_SHOWNORMAL;
            request.usePosition = usePosition;
            request.x = position.x;
            request.y = position.y;
            result = comSpec_.LaunchShell(request);
        }
        else
        {
            WindowsTerminalLaunchRequest request;
            request.runAsAdministrator = administrator;
            request.owner = reinterpret_cast<HWND>(owner);
            request.workingDirectory = folder;
            request.usePosition = usePosition;
            request.x = position.x;
            request.y = position.y;
            result = terminal_.Launch(target, request);
        }
        if (!result.success)
        {
            error = result.errorCode;
            return false;
        }
        result.CloseProcess();
        return true;
    }

    const WindowsTerminalCatalog* WindowsTerminal() const override { return catalog_.installed ? &catalog_ : nullptr; }

    bool RunScript(const std::vector<sally::usermenu::Run>& runs, bool window, bool keepOpen, const std::wstring& title,
                   std::wstring& script, DWORD& error) override
    {
        wchar_t folder[MAX_PATH + 1];
        const DWORD length = GetTempPathW(MAX_PATH + 1, folder);
        if (length == 0 || length > MAX_PATH)
        {
            error = GetLastError();
            return false;
        }
        wchar_t name[MAX_PATH + 1];
        if (GetTempFileNameW(folder, L"usm", 0, name) == 0)
        {
            error = GetLastError();
            return false;
        }
        DeleteFileW(name);
        script = std::wstring(name) + L".bat";
        std::string bytes;
        for (const sally::usermenu::Run& run : runs)
            for (const std::wstring& line : sally::usermenu::BatchLines(run))
            {
                std::string encoded;
                const Win32TextConversionResult converted = Win32EncodeText(CP_OEMCP, line, encoded);
                if (!converted)
                {
                    error = converted.Win32Error;
                    return false;
                }
                bytes += encoded + "\r\n";
            }
        HANDLE file = CreateFileW(script.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            error = GetLastError();
            return false;
        }
        DWORD written = 0;
        const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) && written == bytes.size();
        const DWORD writeError = GetLastError();
        CloseHandle(file);
        if (!ok)
        {
            DeleteFileW(script.c_str());
            error = writeError;
            return false;
        }
        CommandShellRequest request;
        request.command = script;
        request.workingDirectory = runs.empty() ? std::wstring() : runs.back().initDir;
        request.windowTitle = title;
        request.keepOpen = keepOpen;
        request.hideWindow = !window;
        request.useShowWindow = true;
        request.showWindow = window ? SW_SHOWNORMAL : SW_HIDE;
        CommandShellResult result = comSpec_.LaunchCommand(request);
        if (!result.success)
        {
            DeleteFileW(script.c_str());
            error = result.errorCode;
            return false;
        }
        HANDLE process = result.DetachNativeProcessHandle();
        if (process == NULL)
        {
            DeleteFileW(script.c_str());
            result.CloseProcess();
            return true;
        }
        std::thread([process, script] {
            WaitForSingleObject(process, INFINITE);
            CloseHandle(process);
            DeleteFileW(script.c_str());
        }).detach();
        return true;
    }

    bool RunCommandLine(const std::wstring& line, const std::wstring& folder, bool keepOpen, const std::wstring& title,
                        DWORD& error) override
    {
        CommandShellRequest request;
        request.keepOpen = keepOpen;
        request.workingDirectory = folder;
        request.windowTitle = title;
        request.useShowWindow = true;
        request.showWindow = SW_SHOWNORMAL;
        request.command = line;
        CommandShellResult result = comSpec_.LaunchCommand(request);
        if (!result.success)
        {
            error = result.errorCode;
            return false;
        }
        result.CloseProcess();
        return true;
    }

    std::wstring PolicyProgram(const ShellTarget& target) override
    {
        if (target.kind != ShellTargetKind::ComSpec)
            return L"wt.exe";
        CommandShellRequest request;
        CommandShellPolicyResult policy = comSpec_.GetPolicyInfo(request);
        return policy.success ? policy.info.executableNameForPolicy : std::wstring();
    }
    const wchar_t* PolicySeparators() const override { return L"\\"; }
    bool PolicyNamesEqual(const std::wstring& a, const std::wstring& b) const override
    {
        return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
    }

    int CommandLineLimit() override
    {
        CommandShellRequest request;
        CommandShellPolicyResult policy = comSpec_.GetPolicyInfo(request);
        return CommandLineWindowsLimit(policy.success ? policy.info.quotedComspec.length() : 0);
    }

private:
    CCommandShellService comSpec_{GetWin32Process(), GetWin32Environment()};
    mutable CWindowsTerminalService terminal_{GetWin32ExecutableLocator(), GetWin32Environment(), &QtPlatformFileSystem(),
                                              GetWin32Process()};
    WindowsTerminalCatalog catalog_;
};
}

QtCommandShells& QtPlatformCommandShells()
{
    static Win32CommandShells shells;
    return shells;
}
}
