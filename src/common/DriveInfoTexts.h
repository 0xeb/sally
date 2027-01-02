// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <cstdio>
#include <iterator>
#include <functional>
#include <string>
#include <vector>

struct DriveInfoInput
{
    std::wstring caption;
    std::wstring root;
    std::wstring mountPoint;
    std::wstring guidPath;
    bool volumeKnown = false;
    std::wstring volumeName;
    bool serialKnown = false;
    std::uint32_t serial = 0;
    std::uint32_t maximumComponentLength = 0;
    std::uint32_t fileSystemFlags = 0;
    std::wstring fileSystemName;
    bool geometryKnown = false;
    std::uint32_t bytesPerSector = 0, sectorsPerCluster = 0;
    bool spaceKnown = false;
    std::uint64_t totalBytes = 0, freeBytes = 0;
    int driveType = 3;
    std::wstring typeSuffix;
};

struct DriveInfoTexts
{
    std::wstring caption;
    std::wstring volumeName, mountPoint, guidPath, serial, type;
    std::wstring used, usedShort, free, freeShort, capacity, capacityShort;
    std::wstring bytesPerSector, sectorsPerCluster, bytesPerCluster, clusters;
    std::wstring fileSystemName, longNames, flags;
    double usedRatio = 0;
    bool spaceShown = false;
};

struct DriveInfoFormats
{
    std::function<std::wstring(std::uint32_t id)> text;
    std::function<std::wstring(std::uint64_t)> number;
    std::function<std::wstring(std::uint64_t, int mode)> size;
};

inline constexpr std::uint32_t DriveInfoFlagBits[] = {0x2  , 0x1  ,
                                                      0x4  , 0x8  ,
                                                      0x10  , 0x8000  ,
                                                      0x40000  , 0x80000  ,
                                                      0x20000  , 0x10000  ,
                                                      0x80  , 0x40  ,
                                                      0x20  };

struct DriveInfoIds
{
    std::uint32_t yes, no, type1, type2, type3, type4, type5, type6;
    std::uint32_t flags[13];
};

inline DriveInfoTexts DriveInfoMake(const DriveInfoInput& in, const DriveInfoFormats& f, const DriveInfoIds& ids)
{
    DriveInfoTexts t;
    std::wstring root = in.root;
    while (root.size() > 1 && (root.back() == L'\\' || root.back() == L'/'))
        root.pop_back();
    t.caption = L"(" + root + L") " + in.caption;
    if (in.volumeKnown)
    {
        t.volumeName = in.volumeName;
        t.mountPoint = in.mountPoint;
        t.guidPath = in.guidPath;
        if (in.serialKnown)
        {
            wchar_t serial[16];
            std::swprintf(serial, 16, L"%04X-%04X", (in.serial >> 16) & 0xFFFF, in.serial & 0xFFFF);
            t.serial = serial;
        }
        t.longNames = f.text(in.maximumComponentLength > 100 ? ids.yes : ids.no);
        for (size_t i = 0; i < std::size(DriveInfoFlagBits); i++)
            if (in.fileSystemFlags & DriveInfoFlagBits[i])
            {
                if (!t.flags.empty())
                    t.flags += L", ";
                t.flags += f.text(ids.flags[i]);
            }
        t.fileSystemName = in.fileSystemName;
    }
    const std::uint64_t total = in.totalBytes, freeBytes = in.freeBytes;
    const bool space = in.spaceKnown;
    const std::uint64_t cluster = static_cast<std::uint64_t>(in.bytesPerSector) * in.sectorsPerCluster;
    if (in.geometryKnown)
    {
        t.sectorsPerCluster = f.number(in.sectorsPerCluster);
        t.bytesPerSector = f.number(in.bytesPerSector);
        if (cluster != 0)
        {
            t.clusters = f.number(total / cluster);
            t.bytesPerCluster = f.number(cluster);
        }
    }
    if (space)
    {
        t.spaceShown = true;
        t.usedRatio = 1 - (freeBytes <= total && total > 0 ? static_cast<double>(freeBytes) / static_cast<double>(total) : 1);
        t.capacity = f.size(total, 2);
        t.capacityShort = f.size(total, 0);
        t.free = f.size(freeBytes, 2);
        t.freeShort = f.size(freeBytes, 0);
        const std::uint64_t used = total >= freeBytes ? total - freeBytes : 0;
        t.used = f.size(used, 2);
        t.usedShort = f.size(used, 0);
    }
    switch (in.driveType)
    {
    case 2: t.type = f.text(ids.type1); break;
    case 3: t.type = f.text(ids.type2); break;
    case 4: t.type = f.text(ids.type3); break;
    case 5: t.type = f.text(ids.type4); break;
    case 6: t.type = f.text(ids.type5); break;
    default:
    {
        std::wstring unknown = f.text(ids.type6);
        const size_t at = unknown.find(L"%d");
        if (at != std::wstring::npos)
            unknown.replace(at, 2, std::to_wstring(in.driveType));
        t.type = unknown;
        break;
    }
    }
    if (!in.typeSuffix.empty())
        t.type += L" " + in.typeSuffix;
    return t;
}
