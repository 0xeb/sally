// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <string>

enum class OverlayOutcome
{
    NotAttempted = 0,
    Loaded,

    SkippedGloballyDisabled,
    SkippedUserDisabled,

    RegKeyOpenFailed,
    RegValueMissing,
    RegValueNotSz,
    InvalidClsid,

    CoCreateFailed,
    GetOverlayInfoFailed,
    NoIconFileFlag,
    IconExtractFailed,
    ItemAllocFailed,
    CapReached,
    ArrayGrowFailed,
};

struct ShellOverlayDiagRecord
{
    std::wstring Name;
    std::wstring Clsid;
    std::wstring IconFile;

    OverlayOutcome Outcome = OverlayOutcome::NotAttempted;
    HRESULT Hr = 0;
    DWORD InfoFlags = 0;
    int IconIndex = 0;
    int Priority = 0;
    int LoadedIndex = -1;
    unsigned char IconsOk = 0;

    long ReaderFailures = 0;
    HRESULT ReaderLastHr = 0;
};

#define SHICONOV_DIAG_CAPACITY 48

struct ShellOverlayDiagHeader
{
    std::wstring ConfigRoot;
    DWORD ConfigVersion = 0;
    bool ValuePairPresent = false;
    bool EnableCustomIconOverlays = false;
    std::wstring DisabledList;
    UINT AnsiCodePage = 0;
    int Registered = 0;
    int Loaded = 0;

    int IconSizes[3] = {0, 0, 0};
    UINT SystemDpi = 0;
};

class CShellOverlayDiagLog
{
public:
    ShellOverlayDiagHeader Header;

    ShellOverlayDiagRecord* Add(const wchar_t* name, const wchar_t* clsid);

    ShellOverlayDiagRecord* Find(const wchar_t* name);

    int Count() const { return Filled; }
    const ShellOverlayDiagRecord* At(int index) const;

    void Reset();

private:
    ShellOverlayDiagRecord Records[SHICONOV_DIAG_CAPACITY];
    int Filled = 0;
};

extern CShellOverlayDiagLog ShellOverlayDiag;

const char* OverlayOutcomeText(OverlayOutcome outcome);

int FormatShellOverlayDiagRecord(const ShellOverlayDiagRecord& record, char* buf, int bufSize) noexcept;

void SetOverlayDiagConfigRoot(ShellOverlayDiagHeader& header, const wchar_t* rootReg);
