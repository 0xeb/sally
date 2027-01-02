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
void QtFindSetRegExpErrorTexts(const std::vector<std::wstring>& texts);

struct QtFindSearchRequest
{
    std::vector<std::wstring> folders;
    std::wstring masks;
    bool includeSubDirs = true;
    int fileTypeMode = 0;
    SalFilterCriteria criteria;
    std::vector<sally::find::FindIgnoreEntry> ignore;
    bool grep = false;
    int refine = 0;
    std::vector<sally::find::FindFoundItem> earlier;
    unsigned duplicates = 0;
    std::wstring duplicatesText;
    wchar_t separator = L'\\';
    std::wstring logSkip, logDirError;
    std::function<std::wstring(std::uint32_t)> errorText;
};

class QtFindSearch
{
public:
    QtFindSearch(IFileSystem& files, QtFindSearchRequest request, std::function<void()> refresh, std::function<void()> finished);
    ~QtFindSearch();
    sally::find::FindContentPrepared PrepareContent(const sally::find::FindContentOptions& options);
    void SetNotifications(std::function<void()> refresh, std::function<void()> finished)
    {
        refresh_ = std::move(refresh);
        finished_ = std::move(finished);
    }
    void Start();
    void Stop();
    bool Stopped() const { return stopped_; }

    std::vector<sally::find::FindFoundItem> Items() const;
    size_t Count() const;
    void WithItems(const std::function<void(std::vector<sally::find::FindFoundItem>&)>& change);
    std::wstring SearchingText(bool* dirty = nullptr);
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
    sally::find::FindContentData content_;
    std::wstring searching_;
    bool searchingDirty_ = false;
    sally::find::FindLog log_;
};
}
