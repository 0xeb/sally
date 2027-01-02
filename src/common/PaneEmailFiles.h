// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneCopy.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

struct PaneEmailItem
{
    std::wstring name;
    bool folder = false;
};

struct PaneEmailFile
{
    std::wstring path;
    std::uint64_t size = 0;
};

class PaneEmailCollect
{
public:
    enum class Step
    {
        Done,
        FolderError,
    };

    PaneEmailCollect(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder, std::vector<PaneEmailItem> items)
        : flavor_(flavor), fs_(fs)
    {
        for (auto it = items.rbegin(); it != items.rend(); ++it)
            stack_.push_back({PathJoin(flavor, folder, it->name), it->folder});
    }

    Step Run()
    {
        while (!stack_.empty())
        {
            const Entry e = stack_.back();
            stack_.pop_back();
            if (!e.folder)
            {
                FileInfo info;
                std::uint64_t size = 0;
                if (fs_.GetFileInfo(e.path.c_str(), info).success)
                    size = info.size;
                files_.push_back({e.path, size});
                total_ += size;
                continue;
            }
            WIN32_FIND_DATAW data;
            const std::wstring pattern = PathJoin(flavor_, e.path, L"*");
            HANDLE find = fs_.FindFirstFile(pattern.c_str(), &data);
            if (find == INVALID_HANDLE_VALUE)
            {
                const DWORD error = SalGetLastError();
                if (error == ERROR_FILE_NOT_FOUND || error == ERROR_NO_MORE_FILES)
                    continue;
                errorPath_ = e.path;
                errorCode_ = error;
                return Step::FolderError;
            }
            std::vector<Entry> children;
            do
            {
                const std::wstring name = data.cFileName;
                if (name.empty() || name == L"." || name == L"..")
                    continue;
                const bool folder = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                if (folder && (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
                    continue;
                children.push_back({PathJoin(flavor_, e.path, name), folder});
            } while (fs_.FindNextFile(find, &data));
            fs_.CloseFind(find);
            std::stable_sort(children.begin(), children.end(),
                             [](const Entry& a, const Entry& b) { return PaneNameLessNoCase(PathLeafOf(a.path), PathLeafOf(b.path)); });
            for (auto it = children.rbegin(); it != children.rend(); ++it)
                stack_.push_back(*it);
        }
        return Step::Done;
    }

    const std::vector<PaneEmailFile>& Files() const { return files_; }
    std::uint64_t TotalSize() const { return total_; }
    const std::wstring& ErrorPath() const { return errorPath_; }
    DWORD ErrorCode() const { return errorCode_; }

private:
    struct Entry
    {
        std::wstring path;
        bool folder = false;
    };
    static std::wstring PathLeafOf(const std::wstring& path)
    {
        const size_t at = path.find_last_of(L"\\/");
        return at == std::wstring::npos ? path : path.substr(at + 1);
    }
    PathFlavor flavor_;
    IFileSystem& fs_;
    std::vector<Entry> stack_;
    std::vector<PaneEmailFile> files_;
    std::uint64_t total_ = 0;
    std::wstring errorPath_;
    DWORD errorCode_ = 0;
};

inline std::wstring PaneEmailSubject(PathFlavor flavor, const std::wstring& prefix, const std::vector<PaneEmailFile>& files)
{
    std::wstring subject = prefix + L" ";
    for (size_t i = 0; i < files.size(); i++)
    {
        subject += PathLeaf(flavor, files[i].path);
        if (i + 1 < files.size())
            subject += L", ";
    }
    return subject;
}
