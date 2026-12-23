// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <windows.h>

class ISecureRandom
{
public:
    virtual ~ISecureRandom() = default;
    virtual DWORD Fill(void* buffer, size_t size) = 0;
};

ISecureRandom* GetWin32SecureRandom();
