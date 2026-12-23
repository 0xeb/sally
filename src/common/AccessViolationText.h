// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

namespace Sally::Diagnostics
{

inline const char* AccessViolationOperation(ULONG_PTR kind)
{
    switch (kind)
    {
    case 0:
        return "read";
    case 1:
        return "write";
    case 8:
        return "execute";
    default:
        return "access";
    }
}

}
