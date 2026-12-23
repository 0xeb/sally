// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The operations' speed meters, toolkit-neutral (native's CTransferSpeedMeter - the progress
// dialog's "speed:" - and CProgressSpeedMeter - its "time left:" - over one implementation): the
// bytes reported per time step in a circular queue of steps, and the last packets' sizes and times
// for a slow transfer; the speed over the last steps, or from the packets when they come slowly; zero
// once the packets stop. The times are GetTickCount's, passed in.

#include "SalWinTypes.h"

#include <algorithm>
#include <cstdint>

// CTransferSpeedMeter's numbers (TRSPMETER_*): 25 steps of 200 ms, 40 packets over at least 2 s;
// a slow speed kept 2 s, zero when it fell to half; a fast one zero after 800 ms without a packet
struct SalTransferSpeedTraits
{
    static constexpr DWORD Step = 200;
    static constexpr int Steps = 25;
    static constexpr int Packets = 40;
    static constexpr DWORD PacketsMinInterval = 2000;
    static constexpr DWORD SlowProtection = 2000;
    static constexpr std::uint64_t SlowDropFactor = 2;
    static constexpr DWORD FastZeroAfter = 800;
    static constexpr bool Resets = true; // ResetSpeed: asks for JustConnected after a zero
};

// CProgressSpeedMeter's numbers (PRSPMETER_*): 60 steps of 500 ms, 100 packets over at least 10 s;
// a slow speed kept 5 s, zero when it fell to a quarter; a fast one zero after 5 s
struct SalProgressSpeedTraits
{
    static constexpr DWORD Step = 500;
    static constexpr int Steps = 60;
    static constexpr int Packets = 100;
    static constexpr DWORD PacketsMinInterval = 10000;
    static constexpr DWORD SlowProtection = 5000;
    static constexpr std::uint64_t SlowDropFactor = 4;
    static constexpr DWORD FastZeroAfter = 5000;
    static constexpr bool Resets = false;
};

template <class T> class SalSpeedMeter
{
protected:
    DWORD TransferedBytes[T::Steps + 1]; // the bytes of the last steps (a circular queue) and the step in progress
    int ActIndexInTrBytes;               // the step in progress
    DWORD ActIndexInTrBytesTimeLim;      // when it ends
    int CountOfTrBytesItems;             // the steps in the queue (the one in progress included)

    DWORD LastPacketsSize[T::Packets + 1]; // the last packets' sizes (a circular queue)
    DWORD LastPacketsTime[T::Packets + 1]; // and their times
    int ActIndexInLastPackets;             // where the next packet goes (when full: the oldest)
    int CountOfLastPackets;                // the packets stored
    DWORD MaxPacketSize;                   // the largest packet expected

public:
    BOOL ResetSpeed = TRUE; // the speed fell to zero: JustConnected before measuring again (the transfer meter's)

    SalSpeedMeter() { Clear(); }

    void Clear()
    {
        ActIndexInTrBytes = 0;
        ActIndexInTrBytesTimeLim = 0;
        CountOfTrBytesItems = 0;
        ActIndexInLastPackets = 0;
        CountOfLastPackets = 0;
        if (T::Resets)
            ResetSpeed = TRUE;
        MaxPacketSize = 0;
    }

    // measuring begins at 'now'
    void JustConnected(DWORD now)
    {
        TransferedBytes[0] = 0;
        ActIndexInTrBytes = 0;
        ActIndexInTrBytesTimeLim = (LastPacketsTime[0] = now) + T::Step;
        CountOfTrBytesItems = 1;
        LastPacketsSize[0] = 0;
        ActIndexInLastPackets = 1;
        CountOfLastPackets = 1;
        if (T::Resets)
            ResetSpeed = TRUE;
        MaxPacketSize = 0;
    }

    // 'count' bytes done at 'time'; 'maxPacketSize' the most expected before the next call
    void BytesReceived(DWORD count, DWORD time, DWORD maxPacketSize)
    {
        MaxPacketSize = maxPacketSize;
        if (count > 0)
        {
            if (T::Resets && ResetSpeed)
                ResetSpeed = FALSE;
            LastPacketsSize[ActIndexInLastPackets] = count;
            LastPacketsTime[ActIndexInLastPackets] = time;
            if (++ActIndexInLastPackets >= T::Packets + 1)
                ActIndexInLastPackets = 0;
            if (CountOfLastPackets < T::Packets + 1)
                CountOfLastPackets++;
        }
        if ((int)(time - ActIndexInTrBytesTimeLim) < 0) // within the step in progress
        {
            TransferedBytes[ActIndexInTrBytes] += count;
        }
        else // a new step (and empty ones for the steps without packets)
        {
            int emptyTrBytes = (time - ActIndexInTrBytesTimeLim) / T::Step;
            int i = (std::min)(emptyTrBytes, T::Steps);
            if (i > 0 && CountOfTrBytesItems <= T::Steps)
                CountOfTrBytesItems = (std::min)(T::Steps + 1, CountOfTrBytesItems + i);
            while (i--)
            {
                if (++ActIndexInTrBytes > T::Steps)
                    ActIndexInTrBytes = 0;
                TransferedBytes[ActIndexInTrBytes] = 0;
            }
            ActIndexInTrBytesTimeLim += (emptyTrBytes + 1) * T::Step;
            if (++ActIndexInTrBytes > T::Steps)
                ActIndexInTrBytes = 0;
            if (CountOfTrBytesItems <= T::Steps)
                CountOfTrBytesItems++;
            TransferedBytes[ActIndexInTrBytes] = count;
        }
    }

    // the speed in bytes per second at 'time'
    std::uint64_t Speed(DWORD time)
    {
        if (CountOfLastPackets >= 2)
        { // a slow speed? (from the stored packets)
            int firstPacket = ((T::Packets + 1) + ActIndexInLastPackets - CountOfLastPackets) % (T::Packets + 1);
            int lastPacket = ((T::Packets + 1) + ActIndexInLastPackets - 1) % (T::Packets + 1);
            DWORD lastPacketTime = LastPacketsTime[lastPacket];
            DWORD totalTime = lastPacketTime - LastPacketsTime[firstPacket];
            if (totalTime >= ((DWORD)(CountOfLastPackets - 1) * T::PacketsMinInterval) / T::Packets)
            { // slow: at most T::Packets packets per T::PacketsMinInterval
                if (time - lastPacketTime > T::SlowProtection)
                { // fallen by more than the factor since the last packet: zero rather than the last speed
                    int preLastPacket = ((T::Packets + 1) + ActIndexInLastPackets - 2) % (T::Packets + 1);
                    if ((std::uint64_t)T::SlowDropFactor * MaxPacketSize * (lastPacketTime - LastPacketsTime[preLastPacket]) <
                        (std::uint64_t)LastPacketsSize[lastPacket] * (time - lastPacketTime))
                    {
                        if (T::Resets)
                            ResetSpeed = TRUE;
                        return 0;
                    }
                }
                if (totalTime > T::Step * T::Steps)
                { // only the packets of about the last T::Step * T::Steps
                    int i = firstPacket;
                    while (1)
                    {
                        if (++i >= T::Packets + 1)
                            i = 0;
                        if (i == lastPacket || lastPacketTime - LastPacketsTime[i] < T::Step * T::Steps)
                            break;
                        firstPacket = i;
                    }
                    totalTime = lastPacketTime - LastPacketsTime[firstPacket];
                }
                std::uint64_t totalSize = 0; // the packets after the first (only its time counts)
                do
                {
                    if (++firstPacket >= T::Packets + 1)
                        firstPacket = 0;
                    totalSize += LastPacketsSize[firstPacket];
                } while (firstPacket != lastPacket);
                return (1000 * totalSize) / totalTime;
            }
            else if (time - lastPacketTime > T::FastZeroAfter)
            { // fast, but no packet for a while: zero
                if (T::Resets)
                    ResetSpeed = TRUE;
                return 0;
            }
        }
        else
            return 0; // nothing to measure yet
        // fast: the steps
        if (CountOfTrBytesItems > 0)
        {
            int actIndexAdded = 0;
            int emptyTrBytes = 0;
            std::uint64_t total = 0;
            int addFromTrBytes = CountOfTrBytesItems - 1;
            DWORD restTime = 0;
            if ((int)(time - ActIndexInTrBytesTimeLim) >= 0) // the step in progress closed, empty ones after it
            {
                emptyTrBytes = (time - ActIndexInTrBytesTimeLim) / T::Step;
                restTime = (time - ActIndexInTrBytesTimeLim) % T::Step;
                emptyTrBytes = (std::min)(emptyTrBytes, T::Steps);
                if (emptyTrBytes < T::Steps)
                {
                    total = TransferedBytes[ActIndexInTrBytes];
                    actIndexAdded = 1;
                }
                addFromTrBytes = T::Steps - actIndexAdded - emptyTrBytes;
                addFromTrBytes = (std::min)(addFromTrBytes, CountOfTrBytesItems - 1);
            }
            else
            {
                restTime = time + T::Step - ActIndexInTrBytesTimeLim;
                total = TransferedBytes[ActIndexInTrBytes];
            }
            int actIndex = ActIndexInTrBytes;
            for (int i = 0; i < addFromTrBytes; i++)
            {
                if (--actIndex < 0)
                    actIndex = T::Steps;
                total += TransferedBytes[actIndex];
            }
            DWORD t = (addFromTrBytes + actIndexAdded + emptyTrBytes) * T::Step + restTime;
            return t > 0 ? (total * 1000) / t : 0;
        }
        return 0;
    }
};
