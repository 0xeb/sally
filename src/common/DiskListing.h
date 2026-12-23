// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IFileSystem.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct DiskListingEntry
{
    std::wstring name;
    std::wstring dosName;
    std::uint32_t attributes = 0;
    std::uint64_t size = 0;
    std::uint64_t creationTime = 0;
    std::uint64_t lastAccessTime = 0;
    std::uint64_t lastWriteTime = 0;
    std::uint32_t reparseTag = 0;
    std::uint32_t mark = 0;
};

enum class DiskListingStatus
{
    Complete,
    Cancelled,
    PartialError,
    Failed,
};

struct DiskListing
{
    std::uint64_t revision = 0;
    DiskListingStatus status = DiskListingStatus::Failed;
    std::uint32_t osError = 0;
    std::vector<DiskListingEntry> entries;
};

inline std::uint64_t DiskListingTicks(const FILETIME& t)
{
    return (static_cast<std::uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

inline DiskListingEntry DiskListingEntryOf(const WIN32_FIND_DATAW& d)
{
    DiskListingEntry e;
    e.name = d.cFileName;
    e.dosName = d.cAlternateFileName;
    e.attributes = d.dwFileAttributes;
    e.size = (static_cast<std::uint64_t>(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
    e.creationTime = DiskListingTicks(d.ftCreationTime);
    e.lastAccessTime = DiskListingTicks(d.ftLastAccessTime);
    e.lastWriteTime = DiskListingTicks(d.ftLastWriteTime);
    e.reparseTag = d.dwReserved0;
    return e;
}

inline void DiskListingFindData(const DiskListingEntry& e, WIN32_FIND_DATAW& d)
{
    d = WIN32_FIND_DATAW{};
    const size_t nameMax = sizeof(d.cFileName) / sizeof(d.cFileName[0]) - 1;
    const size_t dosMax = sizeof(d.cAlternateFileName) / sizeof(d.cAlternateFileName[0]) - 1;
    e.name.copy(d.cFileName, e.name.size() < nameMax ? e.name.size() : nameMax);
    e.dosName.copy(d.cAlternateFileName, e.dosName.size() < dosMax ? e.dosName.size() : dosMax);
    d.dwFileAttributes = e.attributes;
    d.nFileSizeHigh = static_cast<DWORD>(e.size >> 32);
    d.nFileSizeLow = static_cast<DWORD>(e.size & 0xFFFFFFFFu);
    d.ftCreationTime = {static_cast<DWORD>(e.creationTime & 0xFFFFFFFFu), static_cast<DWORD>(e.creationTime >> 32)};
    d.ftLastAccessTime = {static_cast<DWORD>(e.lastAccessTime & 0xFFFFFFFFu), static_cast<DWORD>(e.lastAccessTime >> 32)};
    d.ftLastWriteTime = {static_cast<DWORD>(e.lastWriteTime & 0xFFFFFFFFu), static_cast<DWORD>(e.lastWriteTime >> 32)};
    d.dwReserved0 = e.reparseTag;
}

inline DiskListing ListDiskDirectory(const std::wstring& searchPattern, IFileSystem& fs, std::uint64_t revision,
                                     const std::function<bool()>& shouldStop)
{
    DiskListing listing;
    listing.revision = revision;
    WIN32_FIND_DATAW data;
    HANDLE search = fs.FindFirstFile(searchPattern.c_str(), &data);
    if (search == INVALID_HANDLE_VALUE)
    {
        listing.status = DiskListingStatus::Failed;
        listing.osError = SalGetLastError();
        return listing;
    }
    listing.status = DiskListingStatus::Complete;
    for (;;)
    {
        if (shouldStop && shouldStop())
        {
            listing.status = DiskListingStatus::Cancelled;
            break;
        }
        listing.entries.push_back(DiskListingEntryOf(data));
        if (!fs.FindNextFile(search, &data))
        {
            const DWORD err = SalGetLastError();
            if (err != ERROR_NO_MORE_FILES)
            {
                listing.status = DiskListingStatus::PartialError;
                listing.osError = err;
            }
            break;
        }
    }
    fs.CloseFind(search);
    return listing;
}
