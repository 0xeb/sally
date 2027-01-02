// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../SalWinTypes.h"

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>

inline std::wstring ProgressFormat(const std::wstring& format, std::initializer_list<std::wstring> args)
{
    std::wstring out;
    auto arg = args.begin();
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'%' && i + 1 < format.size())
        {
            const wchar_t c = format[i + 1];
            if (c == L'%')
            {
                out += L'%';
                i++;
                continue;
            }
            if ((c == L's' || c == L'd') && arg != args.end())
            {
                out += *arg++;
                i++;
                continue;
            }
        }
        out += format[i];
    }
    return out;
}

inline int ProgressPermille(std::uint64_t current, std::uint64_t total)
{
    if (current >= total)
        return total == 0 ? 0 : 1000;
    return static_cast<int>((current * 1000) / total);
}

inline std::wstring ProgressBarText(int permille)
{
    return std::to_wstring(permille / 10) + L" %";
}

inline std::wstring ProgressTitle(int summaryPermille, const std::wstring& caption)
{
    return L"(" + std::to_wstring((summaryPermille < 1000 ? summaryPermille : 1000) / 10) + L" %) " + caption;
}

inline std::wstring ProgressPausedTitle(const std::wstring& pausedText, const std::wstring& caption)
{
    return L"(" + pausedText + L") " + caption;
}

inline std::uint64_t ProgressTimeLeftRound(std::uint64_t secs)
{
    std::uint64_t dif = (secs + 5) / 10;
    int expon = 0;
    while (dif >= 50)
    {
        dif /= 60;
        expon++;
    }
    if (dif <= 1)
        dif = 1;
    else if (dif <= 3)
        dif = 2;
    else if (dif <= 7)
        dif = 5;
    else if (dif < 15)
        dif = 10;
    else if (dif < 30)
        dif = 20;
    else
        dif = 40;
    while (expon--)
        dif *= 60;
    return ((secs + dif / 2) / dif) * dif;
}

struct ProgressTimeLeftPacing
{
    std::uint64_t last = 0;
    DWORD next = 0;
};

inline std::uint64_t ProgressTimeLeftShown(ProgressTimeLeftPacing& pacing, std::uint64_t secs, DWORD now, DWORD statusPeriod)
{
    if ((int)(now - pacing.next) >= 0 || secs > (pacing.last * 3) / 2 || secs < pacing.last / 2)
    {
        pacing.last = secs;
        if (secs <= 10)
            pacing.next = 500;
        else if (secs <= 30)
            pacing.next = 1000;
        else if (secs <= 60)
            pacing.next = 2000;
        else if (secs <= 300)
            pacing.next = 5000;
        else
            pacing.next = 10000;
        pacing.next += now - statusPeriod / 2;
        return secs;
    }
    return pacing.last;
}

inline std::wstring ProgressTimeLeftText(std::uint64_t secs, const std::wstring& hours, const std::wstring& minutes,
                                         const std::wstring& seconds)
{
    const int s = static_cast<int>(secs % 60);
    const int m = static_cast<int>((secs / 60) % 60);
    const int h = static_cast<int>(secs / 3600);
    std::wstring result;
    if (h > 0)
        result = ProgressFormat(hours, {std::to_wstring(h)});
    if (m > 0)
    {
        if (!result.empty())
            result += L' ';
        result += ProgressFormat(minutes, {std::to_wstring(m)});
    }
    if (s > 0 || result.empty())
    {
        if (!result.empty())
            result += L' ';
        result += ProgressFormat(seconds, {std::to_wstring(s)});
    }
    return result;
}

struct ProgressStatusInput
{
    std::uint64_t transferredFileSize = 0;
    std::uint64_t totalFileSize = 0;
    bool fastMoveUsed = false;
    bool copy = true;
    bool running = true;
    std::uint64_t transferSpeed = 0;
    bool useSpeedLimit = false;
    std::uint64_t speedLimit = 0;
    std::uint64_t progressSpeed = 0;
    std::uint64_t progressSize = 0;
    std::uint64_t totalSize = 0;
};

struct ProgressStatusFormats
{
    std::wstring copied;
    std::wstring moved;
    std::wstring speed;
    std::wstring speedLimit;
    std::wstring timeLeft;
    std::wstring hours, minutes, seconds;
    std::function<std::wstring(std::uint64_t)> size;
};

inline std::wstring ProgressStatusText(const ProgressStatusInput& in, const ProgressStatusFormats& f, ProgressTimeLeftPacing& pacing,
                                       DWORD now, DWORD statusPeriod)
{
    std::wstring status;
    if (!in.fastMoveUsed)
    {
        const std::wstring done = f.size(in.transferredFileSize);
        if (in.transferredFileSize <= in.totalFileSize)
            status = ProgressFormat(in.copy ? f.copied : f.moved, {done, f.size(in.totalFileSize)});
        else
            status = done;
    }
    if (in.running && in.transferSpeed > 0)
    {
        if (!status.empty())
            status += L", ";
        const std::wstring speed = f.size(in.transferSpeed);
        if (in.useSpeedLimit)
            status += ProgressFormat(f.speedLimit, {speed, f.size(in.speedLimit)});
        else
            status += ProgressFormat(f.speed, {speed});
    }
    if (in.running && in.progressSpeed > 0 && in.totalSize > in.progressSize)
    {
        if (!status.empty())
            status += L", ";
        std::uint64_t secs = (in.totalSize - in.progressSize) / in.progressSpeed;
        secs++;
        secs = ProgressTimeLeftShown(pacing, ProgressTimeLeftRound(secs), now, statusPeriod);
        status += ProgressFormat(f.timeLeft, {ProgressTimeLeftText(secs, f.hours, f.minutes, f.seconds)});
    }
    else
    {
        pacing.last = 0;
        pacing.next = now;
    }
    return status;
}

inline bool ProgressEndBeeps(bool minBeepWhenDone, bool windowInFront, bool cancelledByExit)
{
    return minBeepWhenDone && !windowInFront && !cancelledByExit;
}
