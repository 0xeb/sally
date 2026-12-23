// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

class EditUndo
{
public:
    void Clear()
    {
        removed_.clear();
        position_ = 0;
        inserted_ = 0;
    }
    bool CanUndo() const { return inserted_ > 0 || !removed_.empty(); }

    void Replace(const std::wstring& text, int start, int end, const std::wstring& with)
    {
        const std::wstring gone = text.substr(static_cast<size_t>(start), static_cast<size_t>(end - start));
        const int count = static_cast<int>(with.size());
        if (gone.empty() && count == 0)
            return;
        if (gone.empty())
        {
            if (inserted_ > 0 && start == position_ + inserted_)
                inserted_ += count;
            else
            {
                removed_.clear();
                position_ = start;
                inserted_ = count;
            }
            return;
        }
        if (count == 0 && inserted_ == 0 && !removed_.empty())
        {
            if (end == position_)
            {
                removed_ = gone + removed_;
                position_ = start;
                return;
            }
            if (start == position_)
            {
                removed_ += gone;
                return;
            }
        }
        removed_ = gone;
        position_ = start;
        inserted_ = count;
    }

    bool Undo(std::wstring& text, int& start, int& end)
    {
        if (!CanUndo() || position_ + inserted_ > static_cast<int>(text.size()))
            return false;
        const std::wstring took = text.substr(static_cast<size_t>(position_), static_cast<size_t>(inserted_));
        text.replace(static_cast<size_t>(position_), static_cast<size_t>(inserted_), removed_);
        start = position_;
        end = position_ + static_cast<int>(removed_.size());
        inserted_ = static_cast<int>(removed_.size());
        removed_ = took;
        return true;
    }

private:
    std::wstring removed_;
    int position_ = 0;
    int inserted_ = 0;
};
