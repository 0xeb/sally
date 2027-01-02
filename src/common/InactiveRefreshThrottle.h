// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>

class InactiveRefreshThrottle
{
public:
    static constexpr std::uint32_t MinDelay = 2000;
    static constexpr std::uint32_t MaxDelay = 10000;

    struct Decision
    {
        bool refresh = true;
        std::uint32_t timer = 0;
    };

    Decision Change(std::uint32_t now) const
    {
        Decision d;
        if (lastStart_ == lastEnd_)
            return d;
        std::uint32_t delay = 20 * (lastEnd_ - lastStart_);
        if (delay < MinDelay)
            delay = MinDelay;
        if (delay > MaxDelay)
            delay = MaxDelay;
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
    bool TimerFired()
    {
        const bool mine = timerSet_;
        timerSet_ = false;
        return mine;
    }
    bool TimerSet() const { return timerSet_; }
    bool CancelTimer()
    {
        const bool was = timerSet_;
        timerSet_ = false;
        return was;
    }

    void Started(std::uint32_t now) { lastStart_ = now; }
    void Ended(std::uint32_t now, bool samePlace)
    {
        if (!samePlace)
            lastEnd_ = lastStart_;
        else
        {
            lastEnd_ = now;
            if (static_cast<std::int32_t>(lastEnd_ - lastStart_) <= 0)
                lastEnd_ = lastStart_ + 1;
        }
    }
    void Activated() { lastStart_ = lastEnd_; }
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
