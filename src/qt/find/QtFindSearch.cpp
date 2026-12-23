// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFindSearch.h"

#include "common/IFileSystem.h"
#include "common/find/FindWalk.h"
#include "common/find/FindRefine.h"
#include "common/find/FindDuplicates.h"
#include "common/PaneSort.h"
#include "common/text/LegacySearchTextEncoding.h"
#include "common/text/MaskGroup.h"
#include "platform/QtPlatformServices.h"

#include <QCryptographicHash>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <chrono>
#include <string>

namespace sally::qt
{
namespace
{
using Clock = std::chrono::steady_clock;

// a duplicates' candidate (CDuplicateCandidates' item): the found file and its MD5 sum while the sums
// decide; read by common/find/FindDuplicates.h
struct DuplicateCandidate
{
    sally::find::FindFoundItem item;
    std::array<unsigned char, sally::find::FindDigestSize> digest{};
};
const std::wstring& FindItemName(const DuplicateCandidate& c) { return c.item.name; }
const std::wstring& FindItemPath(const DuplicateCandidate& c) { return c.item.path; }
std::uint64_t FindItemSize(const DuplicateCandidate& c) { return c.item.size; }
const void* FindItemDigest(const DuplicateCandidate& c) { return c.digest.data(); }
int FindItemDifferent(const DuplicateCandidate& c) { return c.item.different; }
void FindSetDifferent(DuplicateCandidate& c, int different) { c.item.different = different; }
void FindSetGroup(DuplicateCandidate& c, std::uint64_t group) { c.item.group = group; }

// RegSetStrICmpW: the panels' name comparison without case (their collation's defaults)
int CompareCandidateText(const std::wstring& a, const std::wstring& b)
{
    CWideCollationOptions options;
    options.LocaleCompare = QtPlatformLocaleCompare();
    return PaneCompareText(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()), true, nullptr, options);
}

// the walk's file system: the platform's
class QtFindEnumerator final : public sally::find::FindWalkEnumerator
{
public:
    explicit QtFindEnumerator(IFileSystem& files) : files_(files) {}
    HANDLE First(const wchar_t* pattern, WIN32_FIND_DATAW* data) override { return files_.FindFirstFile(pattern, data); }
    BOOL Next(HANDLE find, WIN32_FIND_DATAW* data) override { return files_.FindNextFile(find, data); }
    void Close(HANDLE find) override { files_.CloseFind(find); }

private:
    IFileSystem& files_;
};

// the root SkipRootW skips (Windows: "C:", "\\server\share"; POSIX: none)
size_t RootLength(const std::wstring& path, wchar_t separator)
{
    if (separator != L'\\')
        return 0;
    if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\')
    {
        size_t s = 2;
        while (s < path.size() && path[s] != L'\\')
            s++;
        if (s < path.size())
            s++;
        while (s < path.size() && path[s] != L'\\')
            s++;
        return s;
    }
    return path.size() >= 2 ? 2 : path.size();
}
}

namespace
{
std::mutex RegExpTextsLock;
std::vector<std::string> RegExpTexts; // in the engine's order (CRegExpErrors)
}

void QtFindSetRegExpErrorTexts(const std::vector<std::wstring>& texts)
{
    // Win32EncodeAcpExact, else the engine's fallback (as native's)
    std::vector<std::string> encoded;
    for (const std::wstring& text : texts)
    {
        std::string bytes;
        if (!sally::legacy_search::EncodePatternAcpExact(text, bytes))
            bytes = "Regular expression error.";
        encoded.push_back(std::move(bytes));
    }
    std::lock_guard<std::mutex> guard(RegExpTextsLock);
    if (encoded != RegExpTexts && RegExpTexts.empty()) // kept once made: the engine holds its pointers
        RegExpTexts = std::move(encoded);
}

// the content search's needs on this search's thread: the stop, the searching text, the file
// system's handles; the log comes with its window
class QtFindContentContext final : public sally::find::FindContentContext
{
public:
    explicit QtFindContentContext(QtFindSearch& search) : search_(search) {}
    bool Stopped() override { return search_.stop_; }
    void Searching(const wchar_t* path) override
    {
        std::lock_guard<std::mutex> guard(search_.lock_);
        search_.searching_ = path;
        search_.searchingDirty_ = true;
    }
    void RegExpError(const char*) override {}
    void FileError(const wchar_t*, sally::find::FindContentFileError, DWORD) override {}
    HANDLE OpenFile(const wchar_t* path) override
    {
        return search_.files_.CreateFile(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                         FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    }
    void CloseFile(HANDLE file) override { search_.files_.CloseFileHandle(file); }

private:
    QtFindSearch& search_;
};

// NativeFindWalkSink's checks and results for this search: the found items kept, the refreshes asked
// for, the searching text
class QtFindSearchSink final : public sally::find::FindWalkSink
{
public:
    QtFindSearchSink(QtFindSearch& search, const MaskGroup& masks, const std::vector<sally::find::FindIgnorePrepared>& ignore)
        : search_(search), masks_(masks), ignore_(ignore), folds_(QtPlatformMaskFolds()), content_(search), shownTick_(Clock::now())
    {
    }

    bool Ignored(const std::wstring& pathWithSeparator, int startPathLen) override
    {
        return sally::find::FindIgnoreContains(ignore_, pathWithSeparator, startPathLen,
                                               RootLength(pathWithSeparator, search_.request_.separator));
    }
    void Skipped(const std::wstring& pathWithSeparator) override
    {
        // WM_USER_ADDLOG: "Skipping directory", the folder (find.cpp:1111-1118)
        const sally::find::FindLogItem item = sally::find::FindLogSkip(search_.request_.logSkip, pathWithSeparator);
        std::lock_guard<std::mutex> guard(search_.lock_);
        search_.log_.Add(item.flags, item.text, item.path);
    }
    void Searching(const std::wstring& text) override
    {
        std::lock_guard<std::mutex> guard(search_.lock_);
        search_.searching_ = text;
        search_.searchingDirty_ = true;
    }
    void Entry() override
    {
        // after an item found and not shown, once half a second passed since the last refresh
        if (needRefresh_ && Clock::now() - shownTick_ >= std::chrono::milliseconds(500))
            Refresh();
    }
    bool Accepts(const WIN32_FIND_DATAW& file, bool isDir) override
    {
        const int mode = search_.request_.fileTypeMode;
        const bool fileTypeOK = mode == 0 || (mode == 1 && !isDir) || (mode == 2 && isDir);
        const CQuadWord size(file.nFileSizeLow, file.nFileSizeHigh);
        return fileTypeOK && search_.request_.criteria.Test(file.dwFileAttributes, &size, &file.ftLastWriteTime) != FALSE;
    }
    bool AcceptsName(const wchar_t* name) override { return masks_.Agree(name, nullptr, folds_); }
    bool AcceptsContent(const std::wstring& fullPath, const WIN32_FIND_DATAW& file, bool isLink) override
    {
        // links: no size of their own, the target's is read
        return sally::find::FindTestFileContent(search_.files_, file.nFileSizeLow, file.nFileSizeHigh, fullPath.c_str(), isLink,
                                                search_.content_, content_);
    }
    void Found(const std::wstring& directory, const WIN32_FIND_DATAW& file, bool isDir) override
    {
        sally::find::FindFoundItem item;
        item.path = directory;
        item.name = file.cFileName;
        item.size = (static_cast<std::uint64_t>(file.nFileSizeHigh) << 32) | file.nFileSizeLow;
        item.attributes = file.dwFileAttributes;
        item.lastWrite = (static_cast<std::uint64_t>(file.ftLastWriteTime.dwHighDateTime) << 32) | file.ftLastWriteTime.dwLowDateTime;
        item.isDir = isDir;
        if (search_.request_.duplicates != 0)
        {
            // AddFoundItem: a duplicates' candidate (folders are never duplicates)
            if (!isDir)
                candidates_.push_back({std::move(item), {}});
            return;
        }
        Add(std::move(item));
    }
    // AddFoundItem: the item kept, the list told
    void Add(sally::find::FindFoundItem item)
    {
        size_t count;
        {
            std::lock_guard<std::mutex> guard(search_.lock_);
            search_.items_.push_back(std::move(item));
            count = search_.items_.size();
        }
        // AddFoundItem: a refresh after every hundred items or half a second, else one owed
        if (count >= shownCount_ + 100 || Clock::now() - shownTick_ >= std::chrono::milliseconds(500))
            Refresh();
        else
            needRefresh_ = true;
    }
    void DirectoryError(const std::wstring& directory, DWORD error, bool atFirst) override
    {
        // IDS_DIRERRORFORMAT with the system's text; a listing that never started may be ignored (find.cpp:1149-1157)
        std::wstring message = search_.request_.logDirError;
        const std::wstring reason = search_.request_.errorText ? search_.request_.errorText(error) : std::wstring();
        if (const size_t at = message.find(L"%s"); at != std::wstring::npos)
            message.replace(at, 2, reason);
        const sally::find::FindLogItem item = sally::find::FindLogDirectoryError(message, directory, atFirst);
        std::lock_guard<std::mutex> guard(search_.lock_);
        search_.log_.Add(item.flags, item.text, item.path);
    }
    bool Stopped() override { return search_.stop_; }
    bool FollowLink(const std::wstring& link, const std::wstring& parent) override
    {
        // a link to the folder it is in, or to one above it, would be walked again and again: left out
        const QString target = QFileInfo(QString::fromStdWString(link)).canonicalFilePath();
        const QString holder = QFileInfo(QString::fromStdWString(parent)).canonicalFilePath();
        if (target.isEmpty() || holder.isEmpty())
            return true;
        return !(holder == target || holder.startsWith(target.endsWith(QLatin1Char('/')) ? target : target + QLatin1Char('/')));
    }

    // RefineData: each earlier result checked again (common/find/FindRefine.h) and kept or left out;
    // without a content search the progress in percent
    void Refine(const std::vector<sally::find::FindFoundItem>& earlier)
    {
        const QtFindSearchRequest& request = search_.request_;
        int oldProgress = -1;
        for (size_t i = 0; i < earlier.size() && !search_.stop_; i++)
        {
            if (!request.grep)
            {
                const int progress = static_cast<int>(static_cast<double>(i) / static_cast<double>(earlier.size()) * 100.0);
                if (progress != oldProgress)
                {
                    Searching(std::to_wstring(progress) + L"%");
                    oldProgress = progress;
                }
            }
            const sally::find::FindFoundItem& item = earlier[i];
            const bool accepted = sally::find::FindRefineAccepts(
                request.fileTypeMode, item.isDir,
                [&] {
                    const CQuadWord size(static_cast<DWORD>(item.size), static_cast<DWORD>(item.size >> 32));
                    FILETIME time;
                    time.dwLowDateTime = static_cast<DWORD>(item.lastWrite);
                    time.dwHighDateTime = static_cast<DWORD>(item.lastWrite >> 32);
                    return search_.request_.criteria.Test(item.attributes, &size, &time) != FALSE;
                },
                [&] { return masks_.Agree(item.name.c_str(), nullptr, folds_); }, request.grep,
                [&] {
                    std::wstring full = item.path;
                    if (!full.empty() && full.back() != L'\\' && full.back() != L'/')
                        full.push_back(request.separator);
                    full += item.name;
                    const bool isLink = (item.attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
                    return sally::find::FindTestFileContent(search_.files_, static_cast<DWORD>(item.size),
                                                            static_cast<DWORD>(item.size >> 32), full.c_str(), isLink,
                                                            search_.content_, content_);
                });
            if (sally::find::FindRefineKeeps(request.refine, accepted))
                Add(item);
        }
    }

    // CDuplicateCandidates::Examine (common/find/FindDuplicates.h): sorted by name and/or size, the
    // singles dropped; with content each non-empty file's MD5 sum read (a file that cannot be read left
    // out; a stop keeps the duplicates found so far), sorted and dropped again by the sums; the groups
    // marked and numbered; then listed
    void ExamineDuplicates()
    {
        std::vector<DuplicateCandidate>& c = candidates_;
        if (c.empty())
            return;
        const unsigned flags = search_.request_.duplicates;
        const bool byName = (flags & sally::find::FindDuplicatesName) != 0;
        const bool bySize = (flags & sally::find::FindDuplicatesSize) != 0;
        const bool byContent = bySize && (flags & sally::find::FindDuplicatesContent) != 0;
        Searching(search_.request_.duplicatesText);
        auto erase = [&c](int index) { c.erase(c.begin() + index); };
        sally::find::FindDuplicateQuickSort(c, 0, static_cast<int>(c.size()) - 1, byName, bySize, false, CompareCandidateText);
        sally::find::FindDuplicateRemoveSingles(c, static_cast<int>(c.size()), erase, byName, bySize, false, CompareCandidateText);
        if (byContent)
        {
            for (int i = static_cast<int>(c.size()) - 1; i >= 0; i--)
                if (c[static_cast<size_t>(i)].item.size > 0 && !Digest(c[static_cast<size_t>(i)]))
                {
                    if (search_.stop_)
                    {
                        // the unprocessed ones cut off: at least the duplicates found so far shown
                        c.erase(c.begin(), c.begin() + i + 1);
                        break;
                    }
                    erase(i); // a file that cannot be read is no candidate
                }
            Searching(search_.request_.duplicatesText);
            if (!c.empty())
                sally::find::FindDuplicateQuickSort(c, 0, static_cast<int>(c.size()) - 1, byName, bySize, true, CompareCandidateText);
            sally::find::FindDuplicateRemoveSingles(c, static_cast<int>(c.size()), erase, byName, bySize, true, CompareCandidateText);
        }
        sally::find::FindDuplicateSetDifferent(c, static_cast<int>(c.size()), byName, bySize, byContent, CompareCandidateText);
        sally::find::FindDuplicateSetGroups(c, static_cast<int>(c.size()));
        for (DuplicateCandidate& candidate : c)
            Add(std::move(candidate.item));
        c.clear();
    }

private:
    // GetMD5Digest: the file read in 16 KB pieces into its MD5 sum; false on a read error or a stop
    bool Digest(DuplicateCandidate& candidate)
    {
        std::wstring full = candidate.item.path;
        if (!full.empty() && full.back() != L'\\' && full.back() != L'/')
            full.push_back(search_.request_.separator);
        full += candidate.item.name;
        Searching(full);
        HANDLE file = content_.OpenFile(full.c_str());
        if (file == INVALID_HANDLE_VALUE)
            return false; // the log comes with its window
        QCryptographicHash md5(QCryptographicHash::Md5);
        std::vector<char> buffer(16384); // DUPLICATES_BUFFER_SIZE
        while (true)
        {
            DWORD read = 0;
            if (!search_.files_.ReadFromHandle(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read).success || search_.stop_)
            {
                content_.CloseFile(file);
                return false;
            }
            if (read > 0)
                md5.addData(QByteArrayView(buffer.data(), static_cast<qsizetype>(read)));
            if (read != buffer.size())
                break;
        }
        content_.CloseFile(file);
        const QByteArray sum = md5.result();
        std::copy(sum.begin(), sum.begin() + std::min<qsizetype>(sum.size(), sally::find::FindDigestSize), candidate.digest.begin());
        return true;
    }

    std::vector<DuplicateCandidate> candidates_;

    void Refresh()
    {
        shownCount_ = search_.Count();
        shownTick_ = Clock::now();
        needRefresh_ = false;
        if (search_.refresh_)
            search_.refresh_();
    }
    QtFindSearch& search_;
    const MaskGroup& masks_;
    const std::vector<sally::find::FindIgnorePrepared>& ignore_;
    MaskFolds folds_;
    QtFindContentContext content_;
    size_t shownCount_ = 0;
    Clock::time_point shownTick_;
    bool needRefresh_ = false;
};

QtFindSearch::QtFindSearch(IFileSystem& files, QtFindSearchRequest request, std::function<void()> refresh,
                           std::function<void()> finished)
    : files_(files), request_(std::move(request)), refresh_(std::move(refresh)), finished_(std::move(finished))
{
}

QtFindSearch::~QtFindSearch()
{
    Stop();
}

sally::find::FindContentPrepared QtFindSearch::PrepareContent(const sally::find::FindContentOptions& options)
{
    content_.NotAlphaNorNum = sally::find::FindNotAlphaNorNumTable();
    const sally::find::FindContentPrepared prepared = sally::find::FindPrepareContent(options, content_);
    request_.grep = prepared.error == sally::find::FindContentPrepareError::None && prepared.grep;
    return prepared;
}

void QtFindSearch::Start()
{
    // Append: the earlier results first, the new ones after them
    if (request_.refine == sally::find::FindRefineNone)
        items_ = request_.earlier;
    thread_ = std::thread([this] { Run(); });
}

void QtFindSearch::Stop()
{
    stop_ = true;
    if (thread_.joinable())
        thread_.join();
}

std::vector<sally::find::FindFoundItem> QtFindSearch::Items() const
{
    std::lock_guard<std::mutex> guard(lock_);
    return items_;
}

void QtFindSearch::WithItems(const std::function<void(std::vector<sally::find::FindFoundItem>&)>& change)
{
    std::lock_guard<std::mutex> guard(lock_);
    change(items_);
}

size_t QtFindSearch::Count() const
{
    std::lock_guard<std::mutex> guard(lock_);
    return items_.size();
}

sally::find::FindLog QtFindSearch::Log() const
{
    std::lock_guard<std::mutex> guard(lock_);
    return log_;
}

std::wstring QtFindSearch::SearchingText(bool* dirty)
{
    std::lock_guard<std::mutex> guard(lock_);
    if (dirty != nullptr)
        *dirty = searchingDirty_;
    searchingDirty_ = false;
    return searching_;
}

void QtFindSearch::Run()
{
    // GrepThreadFBody: each folder with its masks, the ignore list prepared once
    request_.criteria.PrepareForTest();
    const std::vector<sally::find::FindIgnorePrepared> ignore = sally::find::FindIgnorePrepare(request_.ignore, request_.separator);
    MaskGroup masks;
    int errorPos = 0;
    if (!masks.Prepare(request_.masks, false, errorPos))
        stop_ = true;
    QtFindEnumerator enumerator(files_);
    QtFindSearchSink sink(*this, masks, ignore);
    if (request_.refine != sally::find::FindRefineNone)
    {
        // Intersect, Subtract: the earlier results checked again, no folder walked (the first folder's
        // masks: every folder's are the same)
        if (!stop_ && !request_.folders.empty())
            sink.Refine(request_.earlier);
        stopped_ = stop_;
        if (refresh_)
            refresh_();
        if (finished_)
            finished_();
        return;
    }
    for (const std::wstring& folder : request_.folders)
    {
        if (stop_)
            break;
        std::wstring path = folder;
        if (!path.empty() && path.back() != L'\\' && path.back() != L'/')
            path.push_back(request_.separator);
        const int length = static_cast<int>(path.length());
        sally::find::FindWalkDirectory(enumerator, path, path.length(), length, request_.includeSubDirs, request_.grep,
                                       request_.separator, sink);
    }
    if (request_.duplicates != 0 && !stop_)
        sink.ExamineDuplicates();
    stopped_ = stop_;
    if (refresh_)
        refresh_(); // the list view brought up to date
    if (finished_)
        finished_();
}
}

// regexp.cpp's messages: native's are its language's (viewer_thread_buffering.cpp), these the Find
// window's catalog's
const char* RegExpErrorText(CRegExpErrors err)
{
    std::lock_guard<std::mutex> guard(sally::qt::RegExpTextsLock);
    const size_t index = static_cast<size_t>(err);
    if (err < reeNoError || err > reeInternalDisaster || index >= sally::qt::RegExpTexts.size())
        return "";
    return sally::qt::RegExpTexts[index].c_str();
}
