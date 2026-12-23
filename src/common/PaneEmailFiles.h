// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Email on a panel's items, toolkit-neutral: the attachments native's CFilesWindow::EmailFiles collects
// (each selected file, every file below a selected folder at any depth - hidden and system ones too,
// folders never, links to folders entered) with their total size, a folder that cannot be listed told
// to the caller (OK goes on without it, Cancel ends the command), and the message's subject (the
// prefix, a space, the attachments' bare names separated by ", "). Asking and handing the message to
// the mail program are the caller's.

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

// The walk, a step at a time so that a folder's error can be asked between the steps (EmailFilesAddDirectoryW
// recursing in the listing's order)
class PaneEmailCollect
{
public:
    enum class Step
    {
        Done,        // every item walked: Files() and TotalSize()
        FolderError, // ErrorPath() could not be listed (ErrorCode()): Continue() skips it, or the caller ends
    };

    PaneEmailCollect(PathFlavor flavor, IFileSystem& fs, const std::wstring& folder, std::vector<PaneEmailItem> items)
        : flavor_(flavor), fs_(fs)
    {
        // the selected items in the panel's order: pushed reversed onto the stack
        for (auto it = items.rbegin(); it != items.rend(); ++it)
            stack_.push_back({PathJoin(flavor, folder, it->name), it->folder});
    }

    // Walks on until the end or a folder's error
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
                if (fs_.GetFileInfo(e.path.c_str(), info).success) // a link: its target's size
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
                    continue; // an empty folder: no error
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
                    continue; // a link to a folder is not entered: one to a folder above it would go round for ever
                children.push_back({PathJoin(flavor_, e.path, name), folder});
            } while (fs_.FindNextFile(find, &data));
            fs_.CloseFind(find);
            // NTFS lists a folder by name; the order the platform lists it in is no order here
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

// CSimpleMAPI::SendMail's subject: the prefix ("Emailing:"), a space, the bare names joined by ", "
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
