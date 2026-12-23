// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/find/FindLog.h"

#include "common/FilterCriteria.h"
#include "common/find/FindContent.h"
#include "common/find/FindFoundItem.h"
#include "common/find/FindIgnore.h"

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class IFileSystem;

namespace sally::qt
{
// regexp.cpp's messages (RegExpErrorText): the language's texts, each in the system code page
// (IDS_REGEXPERROR1 to 13, in the engine's order)
void QtFindSetRegExpErrorTexts(const std::vector<std::wstring>& texts);

// What CFindDialog::StartSearch hands its Find thread (CGrepData, SearchForData): the folders and
// their masks (BuildSerchForData), the subfolders, the file type, the criteria, the ignore list
struct QtFindSearchRequest
{
    std::vector<std::wstring> folders; // SplitLookInPathsW: each searched in turn
    std::wstring masks;                // NormalizeFindMasksForSearch(Named)
    bool includeSubDirs = true;
    int fileTypeMode = 0; // fftmAll, fftmFiles, fftmFolders
    SalFilterCriteria criteria;
    std::vector<sally::find::FindIgnoreEntry> ignore; // FindIgnore
    bool grep = false; // the content searched (PrepareContent's searchers)
    // the earlier results: Append's (kept, the new ones after them) or Intersect's and Subtract's
    // (checked again, 'refine' FindRefineIntersect or FindRefineSubtract: common/find/FindRefine.h)
    int refine = 0;
    std::vector<sally::find::FindFoundItem> earlier;
    // Find Duplicate Files: what makes files the same (common/find/FindDuplicates.h's flags; 0: a search),
    // the status while the duplicates are determined (IDS_FIND_DUPS_RESULTS)
    unsigned duplicates = 0;
    std::wstring duplicatesText;
    wchar_t separator = L'\\';
    // the log's texts (IDS_FINDLOG_SKIP, IDS_DIRERRORFORMAT with its %s) and a system error's text (GetErrorTextOwned)
    std::wstring logSkip, logDirError;
    std::function<std::wstring(std::uint32_t)> errorText;
};

// GrepThreadFBody over common/find/FindWalk.h on the platform's file system, on a thread of its own:
// the found items kept here (AddFoundItem), 'refresh' asked for after every hundred found items or
// half a second (WM_USER_ADDFILE), 'finished' once the walk ended or was stopped (IDC_FIND_STOP);
// both are called on the search's thread
class QtFindSearch
{
public:
    QtFindSearch(IFileSystem& files, QtFindSearchRequest request, std::function<void()> refresh, std::function<void()> finished);
    ~QtFindSearch(); // stops and joins
    // StartSearch's content part (common/find/FindContent.h): the searchers made before Start, a bad
    // expression or hex text told
    sally::find::FindContentPrepared PrepareContent(const sally::find::FindContentOptions& options);
    // the refreshes and the end told (set before Start)
    void SetNotifications(std::function<void()> refresh, std::function<void()> finished)
    {
        refresh_ = std::move(refresh);
        finished_ = std::move(finished);
    }
    void Start();
    void Stop(); // GrepData.StopSearch, then the thread joined
    bool Stopped() const { return stopped_; } // SearchStopped: the walk did not end by itself

    // the found items so far (FoundFilesListView's data)
    std::vector<sally::find::FindFoundItem> Items() const;
    size_t Count() const;
    // 'change' given the found items so far under the search's lock (a sort while searching)
    void WithItems(const std::function<void(std::vector<sally::find::FindFoundItem>&)>& change);
    // the "Searching:" text and whether it changed since it was read (CSearchingString)
    std::wstring SearchingText(bool* dirty = nullptr);
    // the log so far (WM_USER_ADDLOG's CFindLog): the skipped folders and the ones that could not be read
    sally::find::FindLog Log() const;

private:
    void Run();
    friend class QtFindSearchSink;
    friend class QtFindContentContext;
    IFileSystem& files_;
    QtFindSearchRequest request_;
    std::function<void()> refresh_, finished_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    bool stopped_ = false;
    mutable std::mutex lock_;
    std::vector<sally::find::FindFoundItem> items_;
    sally::find::FindContentData content_; // GrepData's searchers
    std::wstring searching_;
    bool searchingDirty_ = false;
    sally::find::FindLog log_;
};
}
