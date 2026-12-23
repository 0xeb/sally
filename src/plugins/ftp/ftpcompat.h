// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

template <size_t N>
inline LPSTR _sal_lstrcpynA(char (&dst)[N], LPCSTR src)
{
    return _sal_lstrcpynA(dst, src, static_cast<int>(N));
}
