// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A panel's refreshes from its folder's change notifications while the main window is inactive
// (CFilesWindow's WM_USER_REFRESH_DIR): after the first, each waits twenty times the last one's
// duration, between two and ten seconds, so a folder written to continuously does not keep a
// background window busy. Times are milliseconds of a wrapping tick counter (GetTickCount).
#include <cstdint>

class InactiveRefreshThrottle
{
public:
    static constexpr std::uint32_t MinDelay = 2000;  // MIN_DELAY_BETWEENINACTIVEREFRESHES
    static constexpr std::uint32_t MaxDelay = 10000; // MAX_DELAY_BETWEENINACTIVEREFRESHES

    struct Decision
    {
        bool refresh = true;      // read the folder now
        std::uint32_t timer = 0;  // else, when not 0: set the timer to this many ms (its refresh then)
    };

    // A change reported while the window is inactive, at 'now'. 'timerStarted': whether the caller
    // could set the timer it was asked for (SetTimer's result); call TimerStarted with it.
    Decision Change(std::uint32_t now) const
    {
        Decision d;
        if (lastStart_ == lastEnd_) // no refresh since the window was deactivated
            return d;
        std::uint32_t delay = 20 * (lastEnd_ - lastStart_);
        if (delay < MinDelay)
            delay = MinDelay;
        if (delay > MaxDelay)
            delay = MaxDelay;
        // +100: no timer for a wait shorter than that (a refresh is at least 100 ms away)
        if (timerSet_ || now - lastEnd_ + 100 < delay)
        {
            d.refresh = false;
            if (!timerSet_)
            {
                const std::uint32_t left = delay - (now - lastEnd_);
                d.timer = left > 200 ? left : 200;
            }
        }
        return d;
    }
    void TimerStarted(bool started) { timerSet_ = timerSet_ || started; }
    // IDT_INACTIVEREFRESH: the timer fired; its refresh follows (when it was set by this throttle)
    bool TimerFired()
    {
        const bool mine = timerSet_;
        timerSet_ = false;
        return mine;
    }
    bool TimerSet() const { return timerSet_; }
    // KillTimer(IDT_INACTIVEREFRESH) when one is set (the window activated, a new listing, a viewer
    // enumerating the names): whether one was
    bool CancelTimer()
    {
        const bool was = timerSet_;
        timerSet_ = false;
        return was;
    }

    // an inactive refresh: its start, then its end ('samePlace': the panel still shows the folder it
    // refreshed - else the next refresh does not wait, the folder probably being removed)
    void Started(std::uint32_t now) { lastStart_ = now; }
    void Ended(std::uint32_t now, bool samePlace)
    {
        if (!samePlace)
            lastEnd_ = lastStart_;
        else
        {
            lastEnd_ = now;
            if (static_cast<std::int32_t>(lastEnd_ - lastStart_) <= 0)
                lastEnd_ = lastStart_ + 1; // never equal: equal means "no refresh yet"
        }
    }
    // the window activated: forget the last inactive refresh (its start set to its end)
    void Activated() { lastStart_ = lastEnd_; }
    // a delayed refresh run at once (a viewer enumerating the names): its end set to its start
    void ForgetLast() { lastEnd_ = lastStart_; }
    void Reset()
    {
        lastStart_ = lastEnd_ = 0;
        timerSet_ = false;
    }

private:
    std::uint32_t lastStart_ = 0;
    std::uint32_t lastEnd_ = 0;
    bool timerSet_ = false;
};
