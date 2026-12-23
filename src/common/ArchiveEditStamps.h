// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sally::archives
{
struct EditStamp
{
    std::wstring archive;
    std::wstring zipRoot;
    std::wstring sourcePath;
    std::wstring fileName;
    std::uint64_t size = 0;
    std::uint64_t lastWrite = 0;
};

struct EditFileState
{
    std::uint64_t size = 0;
    std::uint64_t lastWrite = 0;
};

class EditStamps
{
public:
    void Add(const EditStamp& stamp)
    {
        for (const EditStamp& s : list_)
            if (s.archive == stamp.archive && s.sourcePath == stamp.sourcePath && s.fileName == stamp.fileName)
                return;
        list_.push_back(stamp);
    }

    bool Any(const std::wstring& archive) const
    {
        for (const EditStamp& s : list_)
            if (s.archive == archive)
                return true;
        return false;
    }

    std::vector<EditStamp> TakeChanged(const std::wstring& archive,
                                       const std::function<std::optional<EditFileState>(const std::wstring& path)>& state,
                                       const std::function<std::wstring(const std::wstring&, const std::wstring&)>& join)
    {
        std::vector<EditStamp> changed, kept;
        for (EditStamp& s : list_)
        {
            if (s.archive != archive)
            {
                kept.push_back(s);
                continue;
            }
            const std::optional<EditFileState> now = state(join(s.sourcePath, s.fileName));
            if (now && (now->size != s.size || now->lastWrite != s.lastWrite))
            {
                s.size = now->size;
                s.lastWrite = now->lastWrite;
                changed.push_back(s);
            }
        }
        list_ = std::move(kept);
        return changed;
    }

    const std::vector<EditStamp>& List() const { return list_; }

private:
    std::vector<EditStamp> list_;
};

inline std::wstring EditStampRow(const EditStamp& s, wchar_t separator)
{
    return s.zipRoot.empty() ? s.fileName : s.zipRoot + separator + s.fileName;
}

inline std::vector<std::vector<EditStamp>> EditStampGroups(std::vector<EditStamp> files,
                                                            const std::function<bool(const std::wstring&, const std::wstring&)>& samePath)
{
    std::vector<std::vector<EditStamp>> groups;
    while (!files.empty())
    {
        std::vector<EditStamp> group{files.front()};
        std::vector<EditStamp> rest;
        for (size_t i = 1; i < files.size(); i++)
            if (files[i].zipRoot == group.front().zipRoot && samePath(files[i].sourcePath, group.front().sourcePath))
                group.push_back(files[i]);
            else
                rest.push_back(files[i]);
        groups.push_back(std::move(group));
        files = std::move(rest);
    }
    return groups;
}
}
