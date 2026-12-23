// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>

enum class SpawnOutcome : DWORD
{
    Pending,
    ChildExited,
    InvalidArguments,
    CreateFailed,
    WaitFailed,
    ExitQueryFailed
};
struct SpawnResultRecord
{
    DWORD Magic;
    DWORD Version;
    DWORD Size;
    LONG Completed;
    SpawnOutcome Outcome;
    DWORD Error;
    DWORD ChildExit;
};
static_assert(sizeof(SpawnResultRecord) == 28, "salspawn result ABI drift");
inline bool IsSpawnResultRecord(const SpawnResultRecord& value)
{
    return value.Magic == 0x31525053 && value.Version == 1 && value.Size == sizeof(value);
}
