// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

namespace sally::find
{
enum FindLogFlags : unsigned
{
    FindLogInfo = 0x0,
    FindLogError = 0x1,
    FindLogIgnore = 0x2,
};

struct FindLogItem
{
    unsigned flags = FindLogInfo;
    std::wstring text;
    std::wstring path;
};

class FindLog
{
public:
    static constexpr int MaxKept = 300;

    void Clean()
    {
        items_.clear();
        skipped_ = errors_ = infos_ = 0;
    }

    void Add(unsigned flags, std::wstring text, std::wstring path)
    {
        if (flags & FindLogError)
            errors_++;
        else
            infos_++;
        if (static_cast<int>(items_.size()) >= MaxKept)
        {
            skipped_++;
            return;
        }
        items_.push_back(FindLogItem{flags, std::move(text), std::move(path)});
    }

    const std::vector<FindLogItem>& Items() const { return items_; }
    int Count() const { return static_cast<int>(items_.size()); }
    int SkippedCount() const { return skipped_; }
    int ErrorCount() const { return errors_; }
    int InfoCount() const { return infos_; }

private:
    std::vector<FindLogItem> items_;
    int skipped_ = 0, errors_ = 0, infos_ = 0;
};

inline FindLogItem FindLogSkip(const std::wstring& skipText, const std::wstring& pathWithSeparator)
{
    return FindLogItem{FindLogInfo, skipText, pathWithSeparator};
}

inline FindLogItem FindLogDirectoryError(const std::wstring& message, const std::wstring& directory, bool atFirst)
{
    return FindLogItem{atFirst ? (FindLogError | FindLogIgnore) : unsigned(FindLogError), message, directory};
}
}
