// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifdef _WIN32
#include <windows.h>
#if defined(_WIN32_WINNT) && _WIN32_WINNT < 0x0600
extern "C" __declspec(dllimport) ULONGLONG WINAPI GetTickCount64(VOID);
#endif

inline DWORD SalGetTickCount() { return ::GetTickCount(); }
inline unsigned long long SalGetTickCount64() { return ::GetTickCount64(); }
#else
#include <chrono>
#include <cstdint>

inline unsigned long long SalGetTickCount64()
{
    return static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                               std::chrono::steady_clock::now().time_since_epoch())
                                               .count());
}
inline uint32_t SalGetTickCount() { return static_cast<uint32_t>(SalGetTickCount64()); }
#endif
