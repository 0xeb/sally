// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The operation progress window's texts, toolkit-neutral (CProgressDialog, IDD_PROGRESSDLG): the
// bars' permille (CaclProg) and their "%d %%", the title "(%d %%) Copy" or "(paused) Copy", and the
// status line every half second - "X of Y copied, speed: S/s, time left: T" - with its time left
// rounded to nice numbers and shown again only when it is due or moved by half (PrintTimeLeft's
// "1 hr 5 min 3 sec"). The language's formats and the size printer (PrintDiskSize mode 4) are the
// caller's.

#include "../SalWinTypes.h"

#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>

// FormatStrW of a resource format whose arguments are "%s" and "%d" in order (each given as text);
// "%%" one '%'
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

// CaclProg: 'current' of 'total' in thousandths (1000 once reached; 0 of nothing)
inline int ProgressPermille(std::uint64_t current, std::uint64_t total)
{
    if (current >= total)
        return total == 0 ? 0 : 1000;
    // CQuadWord's (current * 1000) / total: a 64-bit product
    return static_cast<int>((current * 1000) / total);
}

// CProgressBar's text: the whole percent, never rounded up (100 % only at the end)
inline std::wstring ProgressBarText(int permille)
{
    return std::to_wstring(permille / 10) + L" %";
}

// SetDlgTitle, the window in its own thread: "(42 %) Copy" while running, "(paused) Copy" paused
// ('pausedText' IDS_PROGDLGPAUSED, or IDS_PROGDLGQUEUEPAUSED and the queue's subject waiting)
inline std::wstring ProgressTitle(int summaryPermille, const std::wstring& caption)
{
    return L"(" + std::to_wstring((summaryPermille < 1000 ? summaryPermille : 1000) / 10) + L" %) " + caption;
}

inline std::wstring ProgressPausedTitle(const std::wstring& pausedText, const std::wstring& caption)
{
    return L"(" + pausedText + L") " + caption;
}

// The time left's estimate rounded to about a tenth, in steps of 1, 2, 5, 10, 20 or 40 (minutes and
// hours from 50 of a unit on)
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

// The time left shown: a new value when the last one is due again (the longer, the later) or when it
// moved by more than half; else the last
struct ProgressTimeLeftPacing
{
    std::uint64_t last = 0; // TimeLeftLastValue
    DWORD next = 0;         // NextTimeLeftUpdateTime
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

// PrintTimeLeft: "1 hr 5 min 3 sec" from IDS_PROGDLGHOURS, IDS_PROGDLGMINUTES, IDS_PROGDLGSECS (the
// seconds also when nothing else is shown)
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

// What the status line is made of (COperations::GetStatus and the dialog's state)
struct ProgressStatusInput
{
    std::uint64_t transferredFileSize = 0; // the bytes done
    std::uint64_t totalFileSize = 0;       // of these
    bool fastMoveUsed = false;             // a move by renames only: no bytes to tell
    bool copy = true;                      // "copied" (else "moved")
    bool running = true;                   // !StatusPaused && ShowPause: neither paused nor in an error's question
    std::uint64_t transferSpeed = 0;
    bool useSpeedLimit = false;
    std::uint64_t speedLimit = 0;
    std::uint64_t progressSpeed = 0; // the weighted progress's speed (the time left's)
    std::uint64_t progressSize = 0;  // the weighted progress done
    std::uint64_t totalSize = 0;     // of these
};

struct ProgressStatusFormats
{
    std::wstring copied;    // IDS_PROGDLGSTATUSCOPY "%s of %s copied"
    std::wstring moved;     // IDS_PROGDLGSTATUSMOVE
    std::wstring speed;     // IDS_PROGDLGTRRATE "speed: %s/s"
    std::wstring speedLimit; // IDS_PROGDLGTRRATELIM
    std::wstring timeLeft;  // IDS_PROGDLGTIMELEFT "time left: %s"
    std::wstring hours, minutes, seconds; // IDS_PROGDLGHOURS, IDS_PROGDLGMINUTES, IDS_PROGDLGSECS
    std::function<std::wstring(std::uint64_t)> size; // PrintDiskSize(size, 4)
};

// IDT_UPDATESTATUS's text at 'now' (the pacing kept between calls; 'statusPeriod' the timer's, 500)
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
        secs++; // ends with "1 sec" rather than "0 sec"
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

// The worker's end (WM_USER_ENDDIALOG): MessageBeep(0) with "Use speaker beep to announce finishing of
// work in inactive window" (Configuration.MinBeepWhenDone) while the progress window is not in front,
// never when it was cancelled by Sally's exit (DoNotBeepOnClose)
inline bool ProgressEndBeeps(bool minBeepWhenDone, bool windowInFront, bool cancelledByExit)
{
    return minBeepWhenDone && !windowInFront && !cancelledByExit;
}
