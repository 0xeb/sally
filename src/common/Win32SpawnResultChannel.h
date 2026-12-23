// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "SpawnResultProtocol.h"
#include <string>

class Win32SpawnResultChannel
{
public:
    Win32SpawnResultChannel() = default;
    ~Win32SpawnResultChannel();
    Win32SpawnResultChannel(const Win32SpawnResultChannel&) = delete;
    Win32SpawnResultChannel& operator=(const Win32SpawnResultChannel&) = delete;
    bool Create();
    std::wstring Argument() const;
    void FinishLaunch();
    bool Read(SpawnResultRecord& result) const;

private:
    HANDLE Mapping = nullptr;
    SpawnResultRecord* View = nullptr;
};
