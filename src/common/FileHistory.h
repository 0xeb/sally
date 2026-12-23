// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The list of opened files (Alt+F11), toolkit-neutral: CFileHistory and CFileHistoryItem. A file
// viewed, edited or opened by its association is recorded with how it was reached and the
// viewer's or editor's id; the same file reached the same way with the same program (the same name, or
// another spelling of the same disk path: the caller's FilesystemPathNamesEqual) moves to the top instead; 30 are kept, the newest first. Each row of the menu (three
// columns) is the folder with its separator, a tab, the name, a tab and "(View)", "(Edit)" or
// "(Open)", each '&' doubled so it shows as itself; the menu's ids count from 1.

#include "PathModel.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

enum class FileHistoryKind
{
    View, // fhitView
    Edit, // fhitEdit
    Open, // fhitOpen
};

struct FileHistoryEntry
{
    FileHistoryKind kind = FileHistoryKind::Open;
    std::uint32_t handlerId = 0; // the viewer's or the editor's (HandlerID)
    std::wstring fileName;       // the full name
};

constexpr int FileHistorySize = 30;

class FileHistoryList
{
public:
    using SameName = std::function<bool(const std::wstring& listed, const std::wstring& added)>;

    // CFileHistory::AddFile: false for an empty name; 'same' tells two names of one file apart from others
    // (CFileHistoryItem::Equal: FilesystemPathNamesEqual), names are compared exactly without it
    bool Add(FileHistoryKind kind, std::uint32_t handlerId, const std::wstring& fileName, const SameName& same = {})
    {
        if (fileName.empty())
            return false;
        for (size_t i = 0; i < entries_.size(); i++)
            if (entries_[i].kind == kind && entries_[i].handlerId == handlerId &&
                (same ? same(entries_[i].fileName, fileName) : entries_[i].fileName == fileName))
            {
                const FileHistoryEntry entry = entries_[i];
                entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(i));
                entries_.insert(entries_.begin(), entry);
                return true;
            }
        entries_.insert(entries_.begin(), FileHistoryEntry{kind, handlerId, fileName});
        if (static_cast<int>(entries_.size()) > FileHistorySize)
            entries_.resize(FileHistorySize);
        return true;
    }

    bool HasItem() const { return !entries_.empty(); }
    void Clear() { entries_.clear(); }
    const std::vector<FileHistoryEntry>& Entries() const { return entries_; }

    // CFileHistory::Execute's index (from 1): the entry, or nullptr out of range
    const FileHistoryEntry* At(int index) const
    {
        return index >= 1 && index <= static_cast<int>(entries_.size()) ? &entries_[static_cast<size_t>(index - 1)] : nullptr;
    }

    // CFileHistory::FillPopupMenu: the rows' texts ('view', 'edit', 'open' the kinds' words:
    // IDS_FILEHISTORY_VIEW...). The rows stop at the first name without a separator (native's
    // "return FALSE"); the flavor's separator splits the name from its folder.
    std::vector<std::wstring> MenuTexts(PathFlavor flavor, const std::wstring& view, const std::wstring& edit,
                                        const std::wstring& open) const
    {
        std::vector<std::wstring> rows;
        for (const FileHistoryEntry& entry : entries_)
        {
            std::wstring name = entry.fileName;
            size_t separator = std::wstring::npos;
            for (size_t i = name.size(); i-- > 0;)
                if (IsPathSeparator(flavor, name[i]) && (flavor == PathFlavor::Posix || name[i] == L'\\'))
                {
                    separator = i;
                    break;
                }
            if (separator == std::wstring::npos)
                break;
            name.insert(separator + 1, 1, L'\t');
            for (size_t pos = 0; pos < name.size(); pos++)
                if (name[pos] == L'&')
                    name.insert(pos++, 1, L'&');
            const std::wstring& how = entry.kind == FileHistoryKind::View ? view : entry.kind == FileHistoryKind::Edit ? edit : open;
            name += L"\t(" + how + L")";
            rows.push_back(name);
        }
        return rows;
    }

private:
    std::vector<FileHistoryEntry> entries_; // the newest first
};
