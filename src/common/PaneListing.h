// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DiskListing.h"
#include "PaneFilter.h"
#include "PaneRow.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

struct PaneRowValue
{
    PaneRowKind kind = PaneRowKind::File;
    std::wstring name;
    std::size_t extOffset = 0;
    std::wstring dosName;
    std::uint64_t size = 0;
    bool sizeValid = false;
    std::uint64_t lastWrite = 0;
    std::uint32_t attributes = 0;
    bool hidden = false;
    bool link = false;
    bool offline = false;
    bool archive = false;
    bool association = false;
    bool shared = false;
    std::uint32_t mark = 0;
};

struct PaneDescribeOptions
{
    bool sortDirsByExt = false;
    enum class Folders { Show, OmitDisk, OmitProvider };
    Folders folders = Folders::Show;
};

struct PaneDescribeLookups
{
    std::function<std::wstring(const std::wstring&)> fold;
    std::function<bool(const std::wstring& name)> isArchive;
    std::function<bool(const std::wstring& foldedExtension)> isAssociated;
    std::function<bool(const std::wstring& name)> isShared;
};

struct PaneEntryDetail
{
    bool hasDot = false;
    bool archiveByName = false;
    std::wstring foldedExtension;
};

inline bool IsPlaceholderEntry(std::uint32_t attributes, std::uint32_t reparseTag)
{
    return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && reparseTag == 0x80000015u;
}

inline bool IsUpDirEntryName(const std::wstring& name)
{
    return name.size() == 2 && name[0] == L'.' && name[1] == L'.';
}

constexpr std::uint64_t kPaneUpDirMinTime = (std::uint64_t{27846551} << 32) | 2148603904u;

inline bool PaneSkipsEntry(const DiskListingEntry& e, bool isRootPath, bool filesOnly = false)
{
    const bool isDir = (e.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (filesOnly && (isDir || e.name == L"."))
        return true;
    if (e.name.empty() || (e.name.size() == 1 && e.name[0] == L'.' && isDir))
        return true;
    return IsUpDirEntryName(e.name) && (isRootPath || !isDir || e.lastWriteTime <= kPaneUpDirMinTime);
}

inline std::wstring PaneAsciiUpper(const std::wstring& s)
{
    std::wstring u(s);
    for (wchar_t& c : u)
        if (c >= L'a' && c <= L'z')
            c = static_cast<wchar_t>(c - L'a' + L'A');
    return u;
}

inline PaneRowValue DescribeDiskEntry(const DiskListingEntry& e, const PaneDescribeOptions& options,
                                      const PaneDescribeLookups& lookups, PaneEntryDetail* detail = nullptr)
{
    PaneRowValue row;
    const bool isDir = (e.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool isUpDir = IsUpDirEntryName(e.name);
    const bool placeholder = IsPlaceholderEntry(e.attributes, e.reparseTag);
    row.kind = isDir ? (isUpDir ? PaneRowKind::UpDir : PaneRowKind::Dir) : PaneRowKind::File;
    row.name = e.name;
    row.dosName = e.dosName;
    row.size = e.size;
    row.lastWrite = e.lastWriteTime;
    row.attributes = e.attributes;
    row.mark = e.mark;
    row.hidden = (e.attributes & FILE_ATTRIBUTE_HIDDEN) != 0 && !placeholder;
    row.offline = !isUpDir && (e.attributes & FILE_ATTRIBUTE_OFFLINE) != 0;
    const bool reparse = (e.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;

    const std::size_t dot = e.name.rfind(L'.');
    const bool hasDot = dot != std::wstring::npos;
    row.extOffset = (isDir && !options.sortDirsByExt) || !hasDot ? e.name.size() : dot + 1;

    PaneEntryDetail d;
    if (isDir)
    {
        row.link = reparse;
        row.shared = lookups.isShared && lookups.isShared(e.name);
    }
    else if (hasDot)
    {
        d.hasDot = true;
        const std::wstring rawExt = e.name.substr(dot + 1);
        const std::wstring ext = lookups.fold ? lookups.fold(rawExt) : PaneAsciiUpper(rawExt);
        d.foldedExtension = ext;
        row.link = reparse || ext == L"LNK" || ext == L"PIF" || ext == L"URL";
        if (lookups.isArchive && lookups.isArchive(e.name))
        {
            row.archive = row.association = true;
            d.archiveByName = true;
        }
        else
        {
            row.association = lookups.isAssociated && lookups.isAssociated(ext);
            if (ext == L"LNK" && lookups.isArchive && lookups.isArchive(e.name.substr(0, dot)))
                row.archive = row.association = true;
        }
    }
    else
        row.link = reparse;
    if (detail != nullptr)
        *detail = d;
    return row;
}

struct PaneRows
{
    std::uint64_t revision = 0;
    DiskListingStatus status = DiskListingStatus::Failed;
    std::uint32_t osError = 0;
    std::vector<PaneRowValue> rows;
    std::size_t dirCount = 0;
    PaneHiddenCounts hidden;
};

inline DiskListingEntry SynthesizedUpDirEntry(const std::optional<DiskListingEntry>& folder, std::uint64_t fallbackTime)
{
    DiskListingEntry e;
    if (folder)
        e = *folder;
    else
    {
        e.attributes = FILE_ATTRIBUTE_DIRECTORY;
        e.creationTime = e.lastAccessTime = e.lastWriteTime = fallbackTime;
    }
    e.name = L"..";
    e.dosName.clear();
    e.reparseTag = 0;
    e.attributes = (e.attributes | FILE_ATTRIBUTE_DIRECTORY) & ~static_cast<std::uint32_t>(FILE_ATTRIBUTE_REPARSE_POINT);
    return e;
}

inline PaneRows DescribeDiskListing(const DiskListing& listing, bool isRootPath, bool hasUpDir,
                                    const std::optional<DiskListingEntry>& folder, std::uint64_t fallbackUpDirTime,
                                    const PaneDescribeOptions& options, const PaneDescribeLookups& lookups,
                                    const PaneFilterOptions& filter = PaneFilterOptions())
{
    PaneRows out;
    out.revision = listing.revision;
    out.status = listing.status;
    out.osError = listing.osError;
    std::optional<PaneRowValue> upDir;
    std::vector<PaneRowValue> dirs, files;
    for (const DiskListingEntry& e : listing.entries)
    {
        if (PaneSkipsEntry(e, isRootPath, options.folders == PaneDescribeOptions::Folders::OmitDisk))
            continue;
        const std::uint32_t reason = PaneDiskFilterReason(e.name.c_str(), static_cast<int>(e.name.size()), e.attributes,
                                                          IsPlaceholderEntry(e.attributes, e.reparseTag), filter);
        if (reason != 0)
        {
            out.hidden.Count((e.attributes & 0x10) != 0, reason);
            continue;
        }
        if (options.folders == PaneDescribeOptions::Folders::OmitProvider && (e.attributes & FILE_ATTRIBUTE_DIRECTORY))
            continue;
        PaneRowValue row = DescribeDiskEntry(e, options, lookups);
        if (row.kind == PaneRowKind::UpDir)
            upDir = std::move(row);
        else if (row.kind == PaneRowKind::Dir)
            dirs.push_back(std::move(row));
        else
            files.push_back(std::move(row));
    }
    if (!upDir && hasUpDir && options.folders == PaneDescribeOptions::Folders::Show && listing.status != DiskListingStatus::Failed)
        upDir = DescribeDiskEntry(SynthesizedUpDirEntry(folder, fallbackUpDirTime), options, lookups);
    if (upDir)
        out.rows.push_back(std::move(*upDir));
    for (PaneRowValue& r : dirs)
        out.rows.push_back(std::move(r));
    out.dirCount = out.rows.size();
    for (PaneRowValue& r : files)
        out.rows.push_back(std::move(r));
    return out;
}

inline std::wstring PaneStartFolder(const std::wstring& asked, const std::wstring& workingDirectory,
                                    const std::wstring& home)
{
    if (!asked.empty())
        return asked;
    return !workingDirectory.empty() ? workingDirectory : home;
}
