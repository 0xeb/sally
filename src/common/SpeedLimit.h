// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <cstdint>

const DWORD SalHighSpeedLimit = 1024 * 1024;
const DWORD SalHighSpeedLimitBrakeDiv = 10;

inline int SalLimitBufferSize(BOOL useSpeedLimit, DWORD speedLimit, BOOL useProgressBufferLimit, DWORD progressBufferLimit,
                              int bufferSize)
{
    return useSpeedLimit && speedLimit < (DWORD)bufferSize
               ? (useProgressBufferLimit && progressBufferLimit < speedLimit ? (int)progressBufferLimit : (int)speedLimit)
               : (useProgressBufferLimit && progressBufferLimit < (DWORD)bufferSize ? (int)progressBufferLimit : bufferSize);
}

struct SalSpeedLimitBrake
{
    DWORD SleepAfterWrite = (DWORD)-1;
    int LastBufferLimit = 1;
    DWORD LastSetupTime = 0;
    std::uint64_t BytesTrFromLastSetup = 0;

    void Restart(DWORD now)
    {
        SleepAfterWrite = (DWORD)-1;
        LastSetupTime = now;
        BytesTrFromLastSetup = 0;
    }

    DWORD Block(DWORD speedLimit, BOOL useProgressBufferLimit, DWORD progressBufferLimit, DWORD bytesCount, int bufferSize,
                int* limitBufferSize, DWORD ti, DWORD& bytesForMeters)
    {
        auto calc = [&]() { *limitBufferSize = SalLimitBufferSize(TRUE, speedLimit, useProgressBufferLimit, progressBufferLimit, bufferSize); };
        DWORD sleepNow = 0;
        if (SleepAfterWrite == (DWORD)-1)
        {
            calc();
            LastBufferLimit = *limitBufferSize;
            if (speedLimit >= SalHighSpeedLimit)
            {
                SleepAfterWrite = 0;
                BytesTrFromLastSetup = bytesCount;
            }
            else
            {
                SleepAfterWrite = (1000 * *limitBufferSize) / speedLimit;
                if (bytesCount > speedLimit)
                    sleepNow = 1000;
                else
                    sleepNow = (SleepAfterWrite * bytesCount) / *limitBufferSize;
                BytesTrFromLastSetup = 0;
                LastSetupTime = ti + sleepNow;
            }
        }
        else
        {
            if ((int)(ti - LastSetupTime) >= 1000 || BytesTrFromLastSetup + bytesCount >= speedLimit ||
                (speedLimit >= SalHighSpeedLimit && BytesTrFromLastSetup + bytesCount >= speedLimit / SalHighSpeedLimitBrakeDiv))
            {
                std::int64_t sleepFromLastSetup64 = (SleepAfterWrite * BytesTrFromLastSetup) / LastBufferLimit;
                DWORD sleepFromLastSetup = sleepFromLastSetup64 < 1000 ? (DWORD)sleepFromLastSetup64 : 1000;
                BytesTrFromLastSetup += bytesCount;
                std::int64_t idealTotalTime64 = (1000 * BytesTrFromLastSetup + speedLimit - 1) / speedLimit;
                int idealTotalTime = idealTotalTime64 < 10000 ? (int)idealTotalTime64 : 10000;
                if (idealTotalTime > (int)(ti - LastSetupTime))
                {
                    sleepNow = idealTotalTime - (ti - LastSetupTime);
                    if (sleepNow > 1000)
                        sleepNow = 1000;
                }
                calc();
                LastBufferLimit = *limitBufferSize;
                if (speedLimit >= SalHighSpeedLimit)
                    SleepAfterWrite = 0;
                else
                {
                    int idealTotalSleep = (int)(sleepFromLastSetup + (idealTotalTime - (ti - LastSetupTime)));
                    if (idealTotalSleep > 0)
                        SleepAfterWrite = (DWORD)(((std::uint64_t)idealTotalSleep * LastBufferLimit) / BytesTrFromLastSetup);
                    else
                        SleepAfterWrite = 0;
                }
                LastSetupTime = ti + sleepNow;
                BytesTrFromLastSetup = 0;
            }
            else
            {
                BytesTrFromLastSetup += bytesCount;
                *limitBufferSize = LastBufferLimit < bufferSize ? LastBufferLimit : bufferSize;
                if (SleepAfterWrite > 0)
                {
                    sleepNow = (SleepAfterWrite * bytesCount) / LastBufferLimit;
                    if (sleepNow > 1000)
                        sleepNow = 1000;
                }
            }
        }
        bytesForMeters = bytesCount > speedLimit ? speedLimit : bytesCount;
        return sleepNow;
    }
};

inline bool SalSpeedLimitFromText(int sel, const wchar_t* speedLimitText, DWORD* returnSpeedLimit)
{
    if (sel >= 0 && sel <= 3)
    {
        std::int64_t speedLimit = 0;
        const wchar_t* s = speedLimitText;
        while (*s != 0 && *s <= ' ')
            s++;
        while (*s >= '0' && *s <= '9')
        {
            speedLimit = 10 * speedLimit + (*s - '0');
            if (speedLimit - 1 > 0xFFFFFFFF)
                break;
            s++;
        }
        while (*s != 0 && *s <= ' ')
            s++;
        if (*s == 0)
        {
            switch (sel)
            {
            case 1: speedLimit *= 1024; break;
            case 2: speedLimit *= 1024 * 1024; break;
            case 3: speedLimit *= 1024 * 1024 * 1024; break;
            }
            if (speedLimit - 1 == 0xFFFFFFFF)
                speedLimit--;
            if (speedLimit > 0 && speedLimit <= 0xFFFFFFFF)
            {
                if (returnSpeedLimit != NULL)
                    *returnSpeedLimit = (DWORD)speedLimit;
                return true;
            }
        }
    }
    return false;
}

inline void SalSpeedLimitToText(DWORD speedLimit, DWORD& number, int& units)
{
    number = speedLimit;
    units = 0;
    if (number == 0xFFFFFFFF)
    {
        number = 4;
        units = 3;
        return;
    }
    while (number % 1024 == 0)
    {
        number /= 1024;
        units++;
        if (number == 0 || units > 3)
        {
            number = 4;
            units = 3;
            break;
        }
    }
}
