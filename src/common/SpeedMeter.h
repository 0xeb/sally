// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <algorithm>
#include <cstdint>

struct SalTransferSpeedTraits
{
    static constexpr DWORD Step = 200;
    static constexpr int Steps = 25;
    static constexpr int Packets = 40;
    static constexpr DWORD PacketsMinInterval = 2000;
    static constexpr DWORD SlowProtection = 2000;
    static constexpr std::uint64_t SlowDropFactor = 2;
    static constexpr DWORD FastZeroAfter = 800;
    static constexpr bool Resets = true;
};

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
    DWORD TransferedBytes[T::Steps + 1];
    int ActIndexInTrBytes;
    DWORD ActIndexInTrBytesTimeLim;
    int CountOfTrBytesItems;

    DWORD LastPacketsSize[T::Packets + 1];
    DWORD LastPacketsTime[T::Packets + 1];
    int ActIndexInLastPackets;
    int CountOfLastPackets;
    DWORD MaxPacketSize;

public:
    BOOL ResetSpeed = TRUE;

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
        if ((int)(time - ActIndexInTrBytesTimeLim) < 0)
        {
            TransferedBytes[ActIndexInTrBytes] += count;
        }
        else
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

    std::uint64_t Speed(DWORD time)
    {
        if (CountOfLastPackets >= 2)
        {
            int firstPacket = ((T::Packets + 1) + ActIndexInLastPackets - CountOfLastPackets) % (T::Packets + 1);
            int lastPacket = ((T::Packets + 1) + ActIndexInLastPackets - 1) % (T::Packets + 1);
            DWORD lastPacketTime = LastPacketsTime[lastPacket];
            DWORD totalTime = lastPacketTime - LastPacketsTime[firstPacket];
            if (totalTime >= ((DWORD)(CountOfLastPackets - 1) * T::PacketsMinInterval) / T::Packets)
            {
                if (time - lastPacketTime > T::SlowProtection)
                {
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
                {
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
                std::uint64_t totalSize = 0;
                do
                {
                    if (++firstPacket >= T::Packets + 1)
                        firstPacket = 0;
                    totalSize += LastPacketsSize[firstPacket];
                } while (firstPacket != lastPacket);
                return (1000 * totalSize) / totalTime;
            }
            else if (time - lastPacketTime > T::FastZeroAfter)
            {
                if (T::Resets)
                    ResetSpeed = TRUE;
                return 0;
            }
        }
        else
            return 0;
        if (CountOfTrBytesItems > 0)
        {
            int actIndexAdded = 0;
            int emptyTrBytes = 0;
            std::uint64_t total = 0;
            int addFromTrBytes = CountOfTrBytesItems - 1;
            DWORD restTime = 0;
            if ((int)(time - ActIndexInTrBytesTimeLim) >= 0)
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
