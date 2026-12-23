// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneHistory.h"
#include "WorkedPath.h"
#include <string>

class WorkingDirectoryState
{
public:
    using Same = std::function<bool(const std::wstring&, const std::wstring&)>;
    explicit WorkingDirectoryState(Same same) : same_(std::move(same)) { recording_.Open(); }

    void Started(int panel)
    {
        if (!started_[panel])
        {
            started_[panel] = true;
            Worked(panel);
        }
    }
    void Worked(int panel) { marks_[panel].Mark(); }
    bool Leave(int panel, const std::wstring& previous, const std::wstring& next, bool refresh)
    {
        if (previous.empty())
            return false;
        const bool same = same_(previous, next);
        WorkedPathRecording::Pause pause(recording_, refresh || same);
        const bool record = marks_[panel].Leave(same) && recording_.IsOpen();
        if (record)
            paths_.AddUnique(std::make_unique<std::wstring>(previous), same_);
        return record;
    }
    std::vector<std::wstring> Newest(int limit = -1) const
    {
        std::vector<std::wstring> result;
        for (int i : paths_.HistoryList(limit))
            result.push_back(paths_.At(i));
        return result;
    }
    bool HasPaths() const { return paths_.HasPaths(); }
    void Clear() { paths_.Clear(); }
    void Load(const std::vector<std::wstring>& oldestFirst)
    {
        for (const std::wstring& path : oldestFirst)
            paths_.AddUnique(std::make_unique<std::wstring>(path), same_);
    }
    std::vector<std::wstring> Oldest() const
    {
        std::vector<std::wstring> newest = Newest();
        return std::vector<std::wstring>(newest.rbegin(), newest.rend());
    }

private:
    Same same_;
    PaneHistory<std::wstring> paths_{true};
    WorkedPathMark marks_[2];
    WorkedPathRecording recording_;
    bool started_[2] = {false, false};
};
