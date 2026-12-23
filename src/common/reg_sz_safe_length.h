// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cwchar>
#include <cstddef>

inline bool ComputeRegSzSafeLength(const wchar_t* data, size_t& outLen, size_t cap = 65536)
{
    size_t len = wcsnlen(data, cap);
    if (len >= cap)
    {
        outLen = 0;
        return false;
    }
    outLen = len;
    return true;
}
