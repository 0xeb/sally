// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#ifdef _WIN32
inline BOOL SalFileTimeToSystemTime(const FILETIME* fileTime, SYSTEMTIME* systemTime) { return ::FileTimeToSystemTime(fileTime, systemTime); }
inline BOOL SalSystemTimeToFileTime(const SYSTEMTIME* systemTime, FILETIME* fileTime) { return ::SystemTimeToFileTime(systemTime, fileTime); }
inline BOOL SalFileTimeToLocalFileTime(const FILETIME* fileTime, FILETIME* localFileTime) { return ::FileTimeToLocalFileTime(fileTime, localFileTime); }
inline BOOL SalLocalFileTimeToFileTime(const FILETIME* localFileTime, FILETIME* fileTime) { return ::LocalFileTimeToFileTime(localFileTime, fileTime); }
inline void SalGetSystemTime(SYSTEMTIME* systemTime) { ::GetSystemTime(systemTime); }
inline void SalGetLocalTime(SYSTEMTIME* systemTime) { ::GetLocalTime(systemTime); }
inline void SalGetSystemTimeAsFileTime(FILETIME* fileTime) { ::GetSystemTimeAsFileTime(fileTime); }
inline LONG SalCompareFileTime(const FILETIME* a, const FILETIME* b) { return ::CompareFileTime(a, b); }
inline BOOL SalDosDateTimeToFileTime(WORD dosDate, WORD dosTime, FILETIME* fileTime) { return ::DosDateTimeToFileTime(dosDate, dosTime, fileTime); }
inline BOOL SalFileTimeToDosDateTime(const FILETIME* fileTime, WORD* dosDate, WORD* dosTime) { return ::FileTimeToDosDateTime(fileTime, dosDate, dosTime); }
#else
#include <chrono>
#include <cstdint>
#include <ctime>

namespace sal_time_detail
{
constexpr int64_t TicksPerSecond = 10000000;
constexpr int64_t DaysFrom1601To1970 = 134774;

inline uint64_t ToTicks(const FILETIME* f) { return (uint64_t(f->dwHighDateTime) << 32) | f->dwLowDateTime; }
inline void FromTicks(uint64_t v, FILETIME* f)
{
    f->dwLowDateTime = DWORD(v);
    f->dwHighDateTime = DWORD(v >> 32);
}
inline int64_t DaysFromCivil(int64_t y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + int64_t(doe) - 719468;
}
inline void CivilFromDays(int64_t z, int64_t& y, unsigned& m, unsigned& d)
{
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = unsigned(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y = int64_t(yoe) + era * 400 + (m <= 2);
}
inline int64_t CurrentBiasTicks()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    return int64_t(local.tm_gmtoff) * TicksPerSecond;
}
inline uint64_t NowTicks()
{
    const auto since1970 = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch());
    return uint64_t((since1970.count() * 10) + DaysFrom1601To1970 * 86400 * TicksPerSecond);
}
}

inline BOOL SalFileTimeToSystemTime(const FILETIME* fileTime, SYSTEMTIME* systemTime)
{
    using namespace sal_time_detail;
    const uint64_t ticks = ToTicks(fileTime);
    if (ticks >= 0x8000000000000000ull)
        return FALSE;
    const uint64_t totalSeconds = ticks / TicksPerSecond;
    const int64_t days1601 = int64_t(totalSeconds / 86400);
    const uint64_t secondOfDay = totalSeconds % 86400;
    int64_t y;
    unsigned m, d;
    CivilFromDays(days1601 - DaysFrom1601To1970, y, m, d);
    systemTime->wYear = WORD(y);
    systemTime->wMonth = WORD(m);
    systemTime->wDay = WORD(d);
    systemTime->wDayOfWeek = WORD((days1601 + 1) % 7);
    systemTime->wHour = WORD(secondOfDay / 3600);
    systemTime->wMinute = WORD(secondOfDay / 60 % 60);
    systemTime->wSecond = WORD(secondOfDay % 60);
    systemTime->wMilliseconds = WORD(ticks % TicksPerSecond / 10000);
    return TRUE;
}

inline BOOL SalSystemTimeToFileTime(const SYSTEMTIME* s, FILETIME* fileTime)
{
    using namespace sal_time_detail;
    static const unsigned monthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (s->wYear < 1601 || s->wYear > 30827 || s->wMonth < 1 || s->wMonth > 12 || s->wDay < 1 ||
        s->wHour > 23 || s->wMinute > 59 || s->wSecond > 59 || s->wMilliseconds > 999)
        return FALSE;
    const bool leap = (s->wYear % 4 == 0 && s->wYear % 100 != 0) || s->wYear % 400 == 0;
    if (s->wDay > monthDays[s->wMonth - 1] + (s->wMonth == 2 && leap ? 1 : 0))
        return FALSE;
    const int64_t days1601 = DaysFromCivil(s->wYear, s->wMonth, s->wDay) + DaysFrom1601To1970;
    const uint64_t seconds = uint64_t(days1601) * 86400 + s->wHour * 3600u + s->wMinute * 60u + s->wSecond;
    FromTicks(seconds * TicksPerSecond + uint64_t(s->wMilliseconds) * 10000, fileTime);
    return TRUE;
}

inline BOOL SalFileTimeToLocalFileTime(const FILETIME* fileTime, FILETIME* localFileTime)
{
    sal_time_detail::FromTicks(uint64_t(int64_t(sal_time_detail::ToTicks(fileTime)) + sal_time_detail::CurrentBiasTicks()),
                               localFileTime);
    return TRUE;
}

inline BOOL SalLocalFileTimeToFileTime(const FILETIME* localFileTime, FILETIME* fileTime)
{
    sal_time_detail::FromTicks(uint64_t(int64_t(sal_time_detail::ToTicks(localFileTime)) - sal_time_detail::CurrentBiasTicks()),
                               fileTime);
    return TRUE;
}

inline void SalGetSystemTimeAsFileTime(FILETIME* fileTime) { sal_time_detail::FromTicks(sal_time_detail::NowTicks(), fileTime); }

inline void SalGetSystemTime(SYSTEMTIME* systemTime)
{
    FILETIME now;
    SalGetSystemTimeAsFileTime(&now);
    SalFileTimeToSystemTime(&now, systemTime);
}

inline void SalGetLocalTime(SYSTEMTIME* systemTime)
{
    FILETIME now, local;
    SalGetSystemTimeAsFileTime(&now);
    SalFileTimeToLocalFileTime(&now, &local);
    SalFileTimeToSystemTime(&local, systemTime);
}

inline LONG SalCompareFileTime(const FILETIME* a, const FILETIME* b)
{
    const uint64_t x = sal_time_detail::ToTicks(a), y = sal_time_detail::ToTicks(b);
    return x < y ? -1 : x > y ? 1 : 0;
}

inline BOOL SalDosDateTimeToFileTime(WORD dosDate, WORD dosTime, FILETIME* fileTime)
{
    SYSTEMTIME s{};
    s.wYear = WORD(1980 + (dosDate >> 9));
    s.wMonth = WORD((dosDate >> 5) & 15);
    s.wDay = WORD(dosDate & 31);
    s.wHour = WORD(dosTime >> 11);
    s.wMinute = WORD((dosTime >> 5) & 63);
    s.wSecond = WORD((dosTime & 31) * 2);
    return SalSystemTimeToFileTime(&s, fileTime);
}

inline BOOL SalFileTimeToDosDateTime(const FILETIME* fileTime, WORD* dosDate, WORD* dosTime)
{
    SYSTEMTIME s;
    if (!SalFileTimeToSystemTime(fileTime, &s) || s.wYear < 1980 || s.wYear > 2107)
        return FALSE;
    *dosDate = WORD(((s.wYear - 1980) << 9) | (s.wMonth << 5) | s.wDay);
    *dosTime = WORD((s.wHour << 11) | (s.wMinute << 5) | (s.wSecond / 2));
    return TRUE;
}
#endif
