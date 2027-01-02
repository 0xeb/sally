// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IFileEnumerator.h"
#include "IFileSystem.h"
#include "PathModel.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

enum class PaneCountAnswer
{
    Skip,
    SkipAll,
    Cancel,
};

struct PaneCountItem
{
    std::wstring name;
    bool isFolder = false;
    std::uint64_t size = 0;
    DWORD attributes = 0;
};

struct PaneCountOptions
{
    std::uint32_t bytesPerCluster = 0;
    std::function<FileResult(const std::wstring& path, std::uint64_t& compressed)> compressedSize;
    std::function<std::uint32_t(const std::wstring& path)> reparseTag;
};

inline std::uint64_t PaneClusterRounded(std::uint64_t size, std::uint64_t cluster)
{
    if (cluster == 0 || size == 0)
        return 0;
    return size - ((size - 1) % cluster) + (cluster - 1);
}

class PaneCountSizeWalk
{
public:
    enum class State
    {
        Running,
        Ask,
        Done,
        Cancelled,
    };

    PaneCountSizeWalk(PathFlavor flavor, IFileEnumerator& enumerator, const std::wstring& folder, const std::wstring& name,
                      bool isFolder, std::uint64_t fileSize = 0)
        : PaneCountSizeWalk(flavor, enumerator, folder, {PaneCountItem{name, isFolder, fileSize, 0}})
    {
    }

    PaneCountSizeWalk(PathFlavor flavor, IFileEnumerator& enumerator, const std::wstring& folder, std::vector<PaneCountItem> items,
                      PaneCountOptions options = {})
        : flavor_(flavor), enumerator_(enumerator), folder_(folder), items_(std::move(items)), options_(std::move(options))
    {
    }

    State Run(const std::function<bool()>& cancelled = {})
    {
        while (state_ == State::Running)
        {
            if (frames_.empty())
            {
                if (started_)
                    perItem_.push_back(total_ - itemStart_);
                if (next_ >= items_.size())
                {
                    state_ = State::Done;
                    break;
                }
                const PaneCountItem& item = items_[next_++];
                started_ = true;
                itemStart_ = total_;
                if (!item.isFolder)
                {
                    AddFile(folder_, item.name, item.size, item.attributes);
                    if (state_ != State::Running)
                        break;
                    continue;
                }
                const std::wstring path = PathJoin(flavor_, folder_, item.name);
                if (flavor_ == PathFlavor::Windows && IsLink(path, item.attributes, 0))
                    continue;
                Enter(path);
                continue;
            }
            Frame& frame = frames_.back();
            if (frame.next >= frame.entries.size())
            {
                frames_.pop_back();
                continue;
            }
            if (cancelled && cancelled())
            {
                state_ = State::Cancelled;
                break;
            }
            const FileEnumEntry entry = frame.entries[frame.next++];
            const std::wstring path = PathJoin(flavor_, frame.path, entry.name);
            if (entry.IsDirectory() && IsLink(path, entry.attributes, entry.reparseTag))
                continue;
            if (entry.IsDirectory())
                Enter(path);
            else
                AddFile(frame.path, entry.name, entry.size, entry.attributes);
        }
        return state_;
    }

    bool IsLink(const std::wstring& path, DWORD attributes, std::uint32_t tag) const
    {
        if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
            return false;
        if (tag == 0 && options_.reparseTag)
            tag = options_.reparseTag(path);
        return tag == 0 || (tag & 0x20000000u) != 0;
    }

    void Answer(PaneCountAnswer answer)
    {
        if (state_ != State::Ask || askingCompressed_)
            return;
        if (answer == PaneCountAnswer::Cancel)
        {
            frames_.clear();
            state_ = State::Cancelled;
            return;
        }
        if (answer == PaneCountAnswer::SkipAll)
            skipAll_ = true;
        frames_.push_back(std::move(pending_));
        pending_ = Frame();
        state_ = State::Running;
    }

    void AnswerCompressed(bool skipAll)
    {
        if (state_ != State::Ask || !askingCompressed_)
            return;
        askingCompressed_ = false;
        if (skipAll)
            skipAllCompressed_ = true;
        state_ = State::Running;
    }

    State Current() const { return state_; }
    bool AskingCompressed() const { return askingCompressed_; }
    const std::wstring& FailedFolder() const { return failedFolder_; }
    DWORD FailedError() const { return failedError_; }
    std::uint64_t Total() const { return total_; }
    std::uint64_t Files() const { return files_; }
    std::uint64_t Folders() const { return folders_; }
    std::uint64_t Occupied() const { return occupied_; }
    std::uint64_t Compressed() const { return compressed_; }
    const std::vector<std::uint64_t>& Sizes() const { return sizes_; }
    const std::vector<std::uint64_t>& PerItemTotals() const { return perItem_; }
    const std::vector<PaneCountItem>& Items() const { return items_; }

private:
    struct Frame
    {
        std::wstring path;
        std::vector<FileEnumEntry> entries;
        size_t next = 0;
    };

    static bool LessNoCase(const std::wstring& a, const std::wstring& b)
    {
        auto fold = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a' - L'A')) : c; };
        const size_t n = a.size() < b.size() ? a.size() : b.size();
        for (size_t i = 0; i < n; i++)
        {
            const wchar_t x = fold(a[i]), y = fold(b[i]);
            if (x != y)
                return x < y;
        }
        return a.size() < b.size();
    }

    void AddFile(const std::wstring& parent, const std::wstring& name, std::uint64_t size, DWORD attributes)
    {
        std::uint64_t onDisk = size;
        if (options_.compressedSize && (attributes & (FILE_ATTRIBUTE_COMPRESSED | FILE_ATTRIBUTE_SPARSE_FILE)) != 0)
        {
            std::uint64_t compressed = 0;
            const FileResult r = options_.compressedSize(PathJoin(flavor_, parent, name), compressed);
            if (r.success)
                onDisk = compressed;
            else if (!skipAllCompressed_)
            {
                failedFolder_ = name;
                failedError_ = r.errorCode;
                askingCompressed_ = true;
                state_ = State::Ask;
            }
        }
        sizes_.push_back(size);
        total_ += size;
        occupied_ += options_.bytesPerCluster != 0 ? PaneClusterRounded(onDisk, options_.bytesPerCluster) : onDisk;
        compressed_ += onDisk;
        files_++;
    }

    void Enter(const std::wstring& path)
    {
        folders_++;
        Frame frame;
        frame.path = path;
        HENUM h = enumerator_.StartEnum(path.c_str(), nullptr);
        DWORD error = 0;
        if (h == INVALID_HENUM)
        {
            error = SalGetLastError();
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_NO_MORE_FILES)
                error = 0;
        }
        else
        {
            FileEnumEntry e;
            for (;;)
            {
                const EnumResult r = enumerator_.NextFile(h, e);
                if (r.noMoreFiles)
                    break;
                if (!r.success)
                {
                    error = r.errorCode;
                    break;
                }
                if (e.name.empty() || e.name == L"." || e.name == L"..")
                    continue;
                frame.entries.push_back(e);
            }
            enumerator_.EndEnum(h);
            std::stable_sort(frame.entries.begin(), frame.entries.end(),
                             [](const FileEnumEntry& l, const FileEnumEntry& r) { return LessNoCase(l.name, r.name); });
        }
        if (error != 0 && !skipAll_)
        {
            failedFolder_ = path;
            failedError_ = error;
            pending_ = std::move(frame);
            state_ = State::Ask;
            return;
        }
        frames_.push_back(std::move(frame));
    }

    PathFlavor flavor_;
    IFileEnumerator& enumerator_;
    std::wstring folder_;
    std::vector<PaneCountItem> items_;
    PaneCountOptions options_;
    size_t next_ = 0;
    bool started_ = false;
    std::uint64_t itemStart_ = 0;
    std::vector<std::uint64_t> perItem_, sizes_;
    std::uint64_t occupied_ = 0, compressed_ = 0;
    bool askingCompressed_ = false, skipAllCompressed_ = false;
    std::vector<Frame> frames_;
    Frame pending_;
    State state_ = State::Running;
    bool skipAll_ = false;
    std::wstring failedFolder_;
    DWORD failedError_ = 0;
    std::uint64_t total_ = 0, files_ = 0, folders_ = 0;
};

class PaneFileSystemEnumerator final : public IFileEnumerator
{
public:
    PaneFileSystemEnumerator(PathFlavor flavor, IFileSystem& fs) : flavor_(flavor), fs_(fs) {}

    HENUM StartEnum(const wchar_t* path, const wchar_t* pattern) override
    {
        auto session = std::make_unique<Session>();
        const std::wstring query = PathJoin(flavor_, path != nullptr ? path : L"", pattern != nullptr && pattern[0] != 0 ? pattern : L"*");
        session->find = fs_.FindFirstFile(query.c_str(), &session->data);
        if (session->find == INVALID_HANDLE_VALUE)
            return INVALID_HENUM;
        session->firstRead = true;
        return static_cast<HENUM>(session.release());
    }

    EnumResult NextFile(HENUM handle, FileEnumEntry& entry) override
    {
        Session* session = static_cast<Session*>(handle);
        if (session == nullptr)
            return EnumResult::Error(ERROR_INVALID_HANDLE);
        if (!session->firstRead && !fs_.FindNextFile(session->find, &session->data))
        {
            const DWORD error = SalGetLastError();
            return error == ERROR_NO_MORE_FILES ? EnumResult::Done() : EnumResult::Error(error);
        }
        session->firstRead = false;
        const WIN32_FIND_DATAW& d = session->data;
        entry.name = d.cFileName;
        entry.size = (static_cast<std::uint64_t>(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
        entry.creationTime = SalFileTimeValue(d.ftCreationTime);
        entry.lastAccessTime = SalFileTimeValue(d.ftLastAccessTime);
        entry.lastWriteTime = SalFileTimeValue(d.ftLastWriteTime);
        entry.attributes = d.dwFileAttributes;
        return EnumResult::Ok();
    }

    void EndEnum(HENUM handle) override
    {
        Session* session = static_cast<Session*>(handle);
        if (session == nullptr)
            return;
        fs_.CloseFind(session->find);
        delete session;
    }

private:
    struct Session
    {
        HANDLE find = INVALID_HANDLE_VALUE;
        WIN32_FIND_DATAW data{};
        bool firstRead = false;
    };
    PathFlavor flavor_;
    IFileSystem& fs_;
};
