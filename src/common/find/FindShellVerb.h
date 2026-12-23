// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <shlobj.h>

#include <string>

namespace sally::find
{
enum class ShellVerbOutcome
{
    NotRun,
    NoCommonPrefix,
    ItemNotFound,
    InvokeFailed,
    Invoked,
};

inline ShellVerbOutcome ClassifyShellVerb(bool haveCommonPrefix, bool haveMenu,
                                          bool invokeSucceeded)
{
    if (!haveCommonPrefix)
        return ShellVerbOutcome::NoCommonPrefix;
    if (!haveMenu)
        return ShellVerbOutcome::ItemNotFound;
    return invokeSucceeded ? ShellVerbOutcome::Invoked : ShellVerbOutcome::InvokeFailed;
}

inline bool ShellVerbMayMarkClipboard(ShellVerbOutcome outcome)
{
    return outcome == ShellVerbOutcome::Invoked;
}

class ShellVerbInvocation
{
public:
    ShellVerbInvocation(const wchar_t* verb, const std::wstring& directory, HWND hwnd,
                        POINT invokePoint)
        : VerbW(verb != nullptr ? verb : L""), Directory(directory)
    {
        for (wchar_t c : VerbW)
            VerbA.push_back(c > 0 && c < 0x80 ? static_cast<char>(c) : '?');
        ZeroMemory(&Data, sizeof(Data));
        Data.cbSize = sizeof(Data);
        Data.fMask = CMIC_MASK_PTINVOKE | CMIC_MASK_UNICODE;
        Data.hwnd = hwnd;
        Data.lpVerb = VerbA.c_str();
        Data.lpVerbW = VerbW.c_str();
        Data.lpDirectoryW = Directory.empty() ? nullptr : Directory.c_str();
        Data.nShow = SW_SHOWNORMAL;
        Data.ptInvoke = invokePoint;
    }
    ShellVerbInvocation(const ShellVerbInvocation&) = delete;
    ShellVerbInvocation& operator=(const ShellVerbInvocation&) = delete;

    const CMINVOKECOMMANDINFOEX& Info() const { return Data; }
    CMINVOKECOMMANDINFO* Get() { return reinterpret_cast<CMINVOKECOMMANDINFO*>(&Data); }

private:
    std::wstring VerbW;
    std::string VerbA;
    std::wstring Directory;
    CMINVOKECOMMANDINFOEX Data;
};
}
