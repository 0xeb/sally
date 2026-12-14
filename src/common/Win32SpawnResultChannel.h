// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SpawnResultProtocol.h"
#include <string>

// Anonymous, per-launch mapping. Its inheritable handle is given only to salspawn;
// the helper removes inheritance before launching the actual external tool.
class Win32SpawnResultChannel
{
public:
    Win32SpawnResultChannel() = default;
    ~Win32SpawnResultChannel();
    Win32SpawnResultChannel(const Win32SpawnResultChannel&) = delete;
    Win32SpawnResultChannel& operator=(const Win32SpawnResultChannel&) = delete;
    bool Create();
    std::wstring Argument() const;
    void FinishLaunch(); // Retain only the non-inheritable view while waiting/pumping.
    bool Read(SpawnResultRecord& result) const;

private:
    HANDLE Mapping = nullptr;
    SpawnResultRecord* View = nullptr;
};
