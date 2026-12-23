// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Drive Information's values (CDriveInfo::Transfer, IDD_DRIVEINFO), toolkit-neutral: what each field shows from the
// volume's information (its name, serial number, file system and flags), its free-space and cluster figures and its
// kind of drive. The strings and number formats are the caller's (the language's).

#include <cstdint>
#include <cstdio>
#include <iterator>
#include <functional>
#include <string>
#include <vector>

struct DriveInfoInput
{
    std::wstring caption;     // the template's caption ("Drive Information")
    std::wstring root;        // the volume's root as the caption names it ("C:", "/media/user/STICK")
    std::wstring mountPoint;  // GetResolvedPathMountPointAndGUIDW's mount point (POSIX: the mount point)
    std::wstring guidPath;    // its GUID path (POSIX: none)
    bool volumeKnown = false; // GetVolumeInformation succeeded
    std::wstring volumeName;
    bool serialKnown = false; // a volume serial number exists (POSIX: none)
    std::uint32_t serial = 0;
    std::uint32_t maximumComponentLength = 0;
    std::uint32_t fileSystemFlags = 0; // FILE_* volume flags
    std::wstring fileSystemName;
    bool geometryKnown = false; // GetDiskFreeSpace succeeded
    std::uint32_t bytesPerSector = 0, sectorsPerCluster = 0;
    bool spaceKnown = false; // GetDiskFreeSpaceEx (else the clusters' product)
    std::uint64_t totalBytes = 0, freeBytes = 0;
    int driveType = 3;         // GetDriveType: 2 removable, 3 fixed, 4 remote, 5 CD-ROM, 6 RAM disk, other unknown
    std::wstring typeSuffix;   // "(subst: ...)", "(name: ..., user: ...)" already formatted, or empty
};

struct DriveInfoTexts
{
    std::wstring caption;
    std::wstring volumeName, mountPoint, guidPath, serial, type;
    std::wstring used, usedShort, free, freeShort, capacity, capacityShort;
    std::wstring bytesPerSector, sectorsPerCluster, bytesPerCluster, clusters;
    std::wstring fileSystemName, longNames, flags;
    double usedRatio = 0; // the graph's used share, 0..1
    bool spaceShown = false;
};

struct DriveInfoFormats
{
    std::function<std::wstring(std::uint32_t id)> text;         // a language string
    std::function<std::wstring(std::uint64_t)> number;          // NumberToStr
    std::function<std::wstring(std::uint64_t, int mode)> size;  // PrintDiskSize: 2 "1,234 bytes", 0 "1.23 KB"
};

// IDS_INFODLGFLAG1 .. 13 by their volume flags, in native's order
inline constexpr std::uint32_t DriveInfoFlagBits[] = {0x2 /* FS_CASE_IS_PRESERVED */, 0x1 /* FS_CASE_SENSITIVE */,
                                                      0x4 /* FS_UNICODE_STORED_ON_DISK */, 0x8 /* FS_PERSISTENT_ACLS */,
                                                      0x10 /* FS_FILE_COMPRESSION */, 0x8000 /* FS_VOL_IS_COMPRESSED */,
                                                      0x40000 /* FILE_NAMED_STREAMS */, 0x80000 /* FILE_READ_ONLY_VOLUME */,
                                                      0x20000 /* FILE_SUPPORTS_ENCRYPTION */, 0x10000 /* FILE_SUPPORTS_OBJECT_IDS */,
                                                      0x80 /* FILE_SUPPORTS_REPARSE_POINTS */, 0x40 /* FILE_SUPPORTS_SPARSE_FILES */,
                                                      0x20 /* FILE_VOLUME_QUOTAS */};

// the ids the caller's text() is asked for (texts.rh2's, given here so the header needs no resource file)
struct DriveInfoIds
{
    std::uint32_t yes, no, type1, type2, type3, type4, type5, type6;
    std::uint32_t flags[13]; // IDS_INFODLGFLAG1 .. 13, by DriveInfoFlagBits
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
    const bool space = in.spaceKnown; // GetDiskFreeSpaceEx, else the caller gives the clusters' product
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
        const std::uint64_t used = total >= freeBytes ? total - freeBytes : 0; // rather zero than nonsense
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
