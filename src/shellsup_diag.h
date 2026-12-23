// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <string>

enum class ShellMenuOwner
{
    Unknown = 0,
    ItemMenu,
    NewMenu,
    SallyOwned,
    Cancelled,
    BackgroundMenu,
};

struct ShellMenuDiagRecord
{
    DWORD Tick = 0;
    std::wstring DirPathW;
    int SelCount = 0;
    bool Background = false;
    bool AnyNameNeedsWide = false;

    HRESULT QueryContextMenuHr = 0;
    int MenuItemCount = 0;
    HRESULT BackgroundCreateHr = E_PENDING;
    HRESULT BackgroundInterfaceHr = E_PENDING;
    HRESULT BackgroundQueryHr = E_PENDING;
    int BackgroundRawCount = -1;
    int BackgroundFinalCount = -1;

    DWORD TrackedCmd = 0;
    bool TopLevel = false;
    std::wstring Verb;
    HRESULT VerbHr = 0;

    ShellMenuOwner Owner = ShellMenuOwner::Unknown;
    HRESULT InvokeHr = 0;

    bool ParentWasTransient = false;
    bool ParentAliveAfter = false;
};

#define SHELLMENU_DIAG_CAPACITY 8

class CShellMenuDiagLog
{
public:
    ShellMenuDiagRecord* Begin(const wchar_t* dirPathW, int selCount, bool background);

    ShellMenuDiagRecord* Current() { return Open ? &Records[Head] : NULL; }

    void End() { Open = false; }

    int Count() const { return Filled; }
    const ShellMenuDiagRecord* At(int index) const;

    void Reset();

private:
    ShellMenuDiagRecord Records[SHELLMENU_DIAG_CAPACITY];
    int Head = -1;
    int Filled = 0;
    bool Open = false;
};

extern CShellMenuDiagLog ShellMenuDiag;

int FormatShellMenuDiagRecord(const ShellMenuDiagRecord& record, char* buf, int bufSize) noexcept;

std::string ReportAcpBytesW(const wchar_t* text);
std::string AsciiEscapedW(const wchar_t* text);
int AppendAsciiEscapedW(const wchar_t* text, char* buf, int bufSize) noexcept;
