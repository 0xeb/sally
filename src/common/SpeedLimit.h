// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// An operation's speed limit (COperations, worker.cpp), toolkit-neutral: the copy buffer cut to the
// limit (CalcLimitBufferSize; the progress buffer limit of the asynchronous copy too) and the brake
// after each block (AddBytesToSpeedMetersAndTFSandPS): the first block's pause taken as if the
// transfer were instantaneous, then about once a second (or once the limit's bytes went through; a
// tenth of them above HIGH_SPEED_LIMIT) the pause recomputed from the time the bytes should have
// taken; a pause never longer than a second, the speed meters given no more than the limit's bytes.
// The arithmetic is native's, its 32-bit products included.

#include "SalWinTypes.h"

#include <cstdint>

const DWORD SalHighSpeedLimit = 1024 * 1024; // HIGH_SPEED_LIMIT
const DWORD SalHighSpeedLimitBrakeDiv = 10;  // HIGH_SPEED_LIMIT_BRAKE_DIV

// CalcLimitBufferSize: the block size under the limits
inline int SalLimitBufferSize(BOOL useSpeedLimit, DWORD speedLimit, BOOL useProgressBufferLimit, DWORD progressBufferLimit,
                              int bufferSize)
{
    return useSpeedLimit && speedLimit < (DWORD)bufferSize
               ? (useProgressBufferLimit && progressBufferLimit < speedLimit ? (int)progressBufferLimit : (int)speedLimit)
               : (useProgressBufferLimit && progressBufferLimit < (DWORD)bufferSize ? (int)progressBufferLimit : bufferSize);
}

// the brake's state between the blocks (SleepAfterWrite, LastBufferLimit, LastSetupTime,
// BytesTrFromLastSetup)
struct SalSpeedLimitBrake
{
    DWORD SleepAfterWrite = (DWORD)-1; // the pause after a block of LastBufferLimit bytes; -1: from the next block
    int LastBufferLimit = 1;           // never zero
    DWORD LastSetupTime = 0;           // when the pause was last computed (and taken)
    std::uint64_t BytesTrFromLastSetup = 0;

    // InitSpeedMeters, GetTFSandResetTrSpeedIfNeeded: computed again from the next block
    void Restart(DWORD now)
    {
        SleepAfterWrite = (DWORD)-1;
        LastSetupTime = now;
        BytesTrFromLastSetup = 0;
    }

    // a block of 'bytesCount' done at 'ti' under the speed limit: the pause to take (ms), the next
    // block's size in 'limitBufferSize', the bytes the speed meters take in 'bytesForMeters'
    DWORD Block(DWORD speedLimit, BOOL useProgressBufferLimit, DWORD progressBufferLimit, DWORD bytesCount, int bufferSize,
                int* limitBufferSize, DWORD ti, DWORD& bytesForMeters)
    {
        auto calc = [&]() { *limitBufferSize = SalLimitBufferSize(TRUE, speedLimit, useProgressBufferLimit, progressBufferLimit, bufferSize); };
        DWORD sleepNow = 0;
        if (SleepAfterWrite == (DWORD)-1) // the first block: the limit's parameters set up
        {
            calc();
            LastBufferLimit = *limitBufferSize;
            if (speedLimit >= SalHighSpeedLimit)
            { // no risk of more data than the limit allows (HIGH_SPEED_LIMIT >= the largest buffer)
                SleepAfterWrite = 0;
                BytesTrFromLastSetup = bytesCount;
            }
            else
            {
                SleepAfterWrite = (1000 * *limitBufferSize) / speedLimit; // the transfer itself taken as instantaneous
                if (bytesCount > speedLimit) // a block larger than a second's limit: wait a second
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
            { // the parameters computed again, a brake if needed
                std::int64_t sleepFromLastSetup64 = (SleepAfterWrite * BytesTrFromLastSetup) / LastBufferLimit;
                DWORD sleepFromLastSetup = sleepFromLastSetup64 < 1000 ? (DWORD)sleepFromLastSetup64 : 1000;
                BytesTrFromLastSetup += bytesCount;
                std::int64_t idealTotalTime64 = (1000 * BytesTrFromLastSetup + speedLimit - 1) / speedLimit;
                int idealTotalTime = idealTotalTime64 < 10000 ? (int)idealTotalTime64 : 10000;
                if (idealTotalTime > (int)(ti - LastSetupTime))
                {
                    sleepNow = idealTotalTime - (ti - LastSetupTime); // faster than the limit, or only a little slower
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
                    if (idealTotalSleep > 0) // the limit below the copy's speed: a pause after each block
                        SleepAfterWrite = (DWORD)(((std::uint64_t)idealTotalSleep * LastBufferLimit) / BytesTrFromLastSetup);
                    else
                        SleepAfterWrite = 0;
                }
                LastSetupTime = ti + sleepNow;
                BytesTrFromLastSetup = 0;
            }
            else // the blocks between: the parameters kept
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
        bytesForMeters = bytesCount > speedLimit ? speedLimit : bytesCount; // the meters take at most the limit
        return sleepNow;
    }
};

// GetSpeedLimit (the speed limit dialogs): the number typed, spaces around it allowed, times the
// unit chosen (0 B/s, 1 KB/s, 2 MB/s, 3 GB/s); 4 GB/s taken as 0xFFFFFFFF; false when it is no number,
// zero or too large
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
                speedLimit--; // 4 GB as 0xFFFFFFFF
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

// CSetSpeedLimDialog::Transfer's shown limit: the number and the largest unit it divides into
// (0xFFFFFFFF: 4 GB/s)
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
        if (number == 0 || units > 3) // never, for peace of mind
        {
            number = 4;
            units = 3;
            break;
        }
    }
}
