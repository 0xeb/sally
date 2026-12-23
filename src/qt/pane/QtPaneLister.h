// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/DiskListing.h"
#include "common/PaneColumnText.h"
#include "common/PaneSort.h"
#include "common/PaneTypeText.h"
#include "qt/pane/QtPaneModel.h"

#include <QObject>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

class IFileSystem;

namespace sally::qt
{

std::wstring QtPaneStartFolder(const std::wstring& asked);

std::uint64_t QtPaneFallbackUpDirTime();

struct QtPaneReadOptions
{
    bool filesOnly = false;
    PaneFilterOptions filter;
    PaneSortOptions sort;
    std::shared_ptr<const PaneCellFormats> cells;
    std::shared_ptr<const PaneTypeNames> types;
};

QtPaneGeneration ListPaneFolder(IFileSystem& fs, const std::wstring& path, std::uint64_t revision,
                                const QtPaneReadOptions& options, const std::function<bool()>& shouldStop);

QtPaneGeneration DescribePaneFolder(const std::wstring& folder, const DiskListing& listing, bool isRoot, bool hasUpDir,
                                    const std::optional<DiskListingEntry>& own, const QtPaneReadOptions& options, bool pluginFs = false);

std::wstring QtPaneLazyCell(const QtPaneGeneration& generation, std::size_t row, int cell);
std::size_t QtPaneLazyCellCount(const QtPaneGeneration& generation);

class QtPaneLister
{
public:
    using Deliver = std::function<void(std::shared_ptr<const QtPaneGeneration>)>;

    QtPaneLister(IFileSystem& fs, Deliver deliver);
    ~QtPaneLister();
    QtPaneLister(const QtPaneLister&) = delete;
    QtPaneLister& operator=(const QtPaneLister&) = delete;

    std::uint64_t Request(const std::wstring& path, Deliver receive = {}, bool leavingFolder = false,
                          std::optional<QtPaneReadOptions> options = {});
    enum class Provider { Archive, PluginFS };
    std::uint64_t RequestListed(Provider source, const std::wstring& path, DiskListing listing, std::optional<DiskListingEntry> own,
                                bool hasUpDir, std::shared_ptr<const QtPluginPanelView> pluginView = nullptr);
    void StopKeeping();
    void CancelPending();
    void SetSortOptions(const PaneSortOptions& sort) { options_.sort = sort; }
    void SetFilterOptions(const PaneFilterOptions& filter) { options_.filter = filter; }
    void SetFilesOnly(bool filesOnly) { options_.filesOnly = filesOnly; }
    void SetCellFormats(const PaneCellFormats& cells) { options_.cells = std::make_shared<const PaneCellFormats>(cells); }
    void SetTypeNames(const PaneTypeNames& types) { options_.types = std::make_shared<const PaneTypeNames>(types); }
    const QtPaneReadOptions& Options() const { return options_; }
    std::uint64_t Latest() const { return latest_; }

private:
    struct Job
    {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> stop;
        std::shared_ptr<std::atomic<bool>> done;
    };
    void JoinFinished();

    IFileSystem& fs_;
    Deliver deliver_;
    std::unique_ptr<QObject> context_;
    std::uint64_t latest_ = 0;
    QtPaneReadOptions options_;
    std::vector<Job> jobs_;
};
}
