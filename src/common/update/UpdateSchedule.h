// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../SalWinTypes.h"

#include <string>

namespace Sally::Update
{

enum UpdateCheckMode : DWORD
{
    kCheckNever = 0,
    kCheckDaily = 1,
    kCheckWeekly = 2,
    kCheckMonthly = 3,
    kCheckQuarterly = 4,
    kCheckHalfYearly = 5,
    kCheckOnStartup = 6,
};

constexpr DWORD kDefaultUpdateCheckMode = kCheckWeekly;
constexpr ULONGLONG kFileTimeHour = 36000000000ull;
constexpr ULONGLONG kFileTimeDay = 24 * kFileTimeHour;

inline ULONGLONG CheckInterval(DWORD mode)
{
    switch (mode)
    {
    case kCheckDaily:
        return kFileTimeDay;
    case kCheckWeekly:
        return 7 * kFileTimeDay;
    case kCheckMonthly:
        return 30 * kFileTimeDay;
    case kCheckQuarterly:
        return 3 * 30 * kFileTimeDay;
    case kCheckHalfYearly:
        return 6 * 30 * kFileTimeDay;
    default:
        return 0;
    }
}

inline bool IsKnownUpdateCheckMode(DWORD mode)
{
    return mode <= kCheckOnStartup;
}

inline bool IsAutomaticCheckEnabled(DWORD mode)
{
    return mode == kCheckOnStartup || CheckInterval(mode) != 0;
}

inline DWORD AutomaticCheckDelayMs(DWORD mode)
{
    return mode == kCheckOnStartup ? 0 : 20 * 1000;
}

inline bool IsCheckDue(DWORD mode, ULONGLONG lastCheck, ULONGLONG notBefore, ULONGLONG now)
{
    if (mode == kCheckOnStartup)
        return true;
    const ULONGLONG interval = CheckInterval(mode);
    if (interval == 0)
        return false;
    if (notBefore != 0 && now < notBefore && notBefore - now <= kFileTimeDay)
        return false;
    return lastCheck == 0 || lastCheck > now || now - lastCheck >= interval;
}

struct CheckVerSettings
{
    bool Present = false;
    bool RemovedByUser = false;
    DWORD Version = 0;
    bool HasAutoCheckMode = false;
    DWORD AutoCheckMode = 0;
    std::wstring ReleaseFeedUrl;
    ULONGLONG NextOpen = 0;
};

struct MigratedUpdateSettings
{
    DWORD Mode = kDefaultUpdateCheckMode;
    ULONGLONG LastCheck = 0;
    std::wstring FeedUrl;
};

inline MigratedUpdateSettings MigrateCheckVerSettings(const CheckVerSettings& old)
{
    MigratedUpdateSettings migrated;
    if (old.RemovedByUser)
    {
        migrated.Mode = kCheckNever;
        return migrated;
    }
    if (!old.Present)
        return migrated;
    migrated.Mode = old.Version >= 5 && old.HasAutoCheckMode ? old.AutoCheckMode : kCheckMonthly;
    if (CheckInterval(migrated.Mode) == 0)
        migrated.Mode = kCheckNever;
    const ULONGLONG interval = CheckInterval(migrated.Mode);
    if (old.NextOpen > interval)
        migrated.LastCheck = old.NextOpen - interval;
    auto https = [](const std::wstring& url) {
        const wchar_t* prefix = L"https://";
        for (size_t i = 0; i < 8; i++)
        {
            wchar_t c = url[i];
            if (c >= L'A' && c <= L'Z')
                c = static_cast<wchar_t>(c - L'A' + L'a');
            if (c != prefix[i])
                return false;
        }
        return true;
    };
    if (old.ReleaseFeedUrl.size() > 8 && https(old.ReleaseFeedUrl))
        migrated.FeedUrl = old.ReleaseFeedUrl;
    return migrated;
}

}
