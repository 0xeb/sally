// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/CommandShellFlow.h"
#include "common/UserMenuExpansion.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct WindowsTerminalCatalog;

namespace sally::qt
{
class QtCommandShells
{
public:
    virtual ~QtCommandShells() = default;

    virtual void Refresh(bool force) = 0;
    virtual ShellTarget DefaultTarget() const = 0;
    virtual std::vector<ShellChoice> Choices(const std::function<std::wstring(int)>& text) const = 0;
    virtual bool Resolve(const ShellTarget& requested, ShellTarget& resolved) const = 0;
    virtual bool Launch(const ShellTarget& target, const std::wstring& folder, const std::wstring& title,
                        std::uintptr_t owner, bool administrator, DWORD& error) = 0;
    virtual const WindowsTerminalCatalog* WindowsTerminal() const { return nullptr; }
    virtual std::wstring PolicyProgram(const ShellTarget& target) = 0;
    virtual const wchar_t* PolicySeparators() const = 0;
    virtual bool PolicyNamesEqual(const std::wstring& a, const std::wstring& b) const = 0;
    virtual bool RunScript(const std::vector<sally::usermenu::Run>& runs, bool window, bool keepOpen,
                           const std::wstring& title, std::wstring& script, DWORD& error) = 0;
    virtual bool RunCommandLine(const std::wstring& line, const std::wstring& folder, bool keepOpen,
                                const std::wstring& title, DWORD& error) = 0;
    virtual int CommandLineLimit() = 0;
};

QtCommandShells& QtPlatformCommandShells();
}
