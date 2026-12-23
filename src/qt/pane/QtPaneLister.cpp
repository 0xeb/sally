// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "qt/pane/QtPaneLister.h"
#include "qt/app/QtPerfMarks.h"

#include "common/IFileSystem.h"
#include "common/PaneListing.h"
#include "common/PathModel.h"
#include "qt/platform/QtNetworkServices.h"
#include "qt/platform/QtShellIcons.h"

#include <cwctype>
#include <map>

#include <QDateTime>
#include <QDir>
#include <QMetaObject>
#include <QTimeZone>

#if !QT_CONFIG(thread)
#error "QtPaneLister reads on worker threads: Qt must be built with its thread feature"
#endif

namespace sally::qt
{
std::wstring QtPaneStartFolder(const std::wstring& asked)
{
    return PaneStartFolder(asked, QDir::toNativeSeparators(QDir::currentPath()).toStdWString(),
                           QDir::toNativeSeparators(QDir::homePath()).toStdWString());
}

std::uint64_t QtPaneFallbackUpDirTime()
{
    const QDateTime local(QDate(1602, 1, 1), QTime(0, 0), QTimeZone::systemTimeZone());
    const qint64 msSince1601 = local.toMSecsSinceEpoch() + 11644473600000LL;
    return msSince1601 < 0 ? 0 : static_cast<std::uint64_t>(msSince1601) * 10000u;
}

QtPaneGeneration ListPaneFolder(IFileSystem& fs, const std::wstring& path, std::uint64_t revision,
                                const QtPaneReadOptions& options, const std::function<bool()>& shouldStop)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    const std::wstring folder = PathTrimTrailingSeparators(flavor, path);
    const bool hasUpDir = PathHasUpDir(flavor, folder, false);
    PerfMark("list.begin");
    DiskListing listing = ListDiskDirectory(PathJoin(flavor, folder, L"*"), fs, revision, shouldStop);
    PerfMark("list.listed");
#ifdef _WIN32
    if (listing.status == DiskListingStatus::Failed &&
        (listing.osError == ERROR_FILE_NOT_FOUND || listing.osError == ERROR_NO_MORE_FILES))
    {
        listing.status = DiskListingStatus::Complete;
        listing.osError = 0;
    }
#endif

    std::optional<DiskListingEntry> own;
    if (hasUpDir && !options.filesOnly && listing.status != DiskListingStatus::Failed)
    {
        WIN32_FIND_DATAW data;
        HANDLE h = fs.FindFirstFile(folder.c_str(), &data);
        if (h != INVALID_HANDLE_VALUE)
        {
            own = DiskListingEntryOf(data);
            fs.CloseFind(h);
        }
    }
    return DescribePaneFolder(folder, listing, PathIsRoot(flavor, folder), hasUpDir, own, options);
}

QtPaneGeneration DescribePaneFolder(const std::wstring& folder, const DiskListing& listing, bool isRoot, bool hasUpDir,
                                    const std::optional<DiskListingEntry>& own, const QtPaneReadOptions& options, bool pluginFs)
{
    QtPaneGeneration g;
    g.path = folder;
    PaneDescribeLookups lookups;
#ifdef _WIN32
    const auto sharedNames = QtPlatformSharedNamesInFolder(folder);
    if (!sharedNames.empty())
    {
        lookups.isShared = [&sharedNames](const std::wstring& name) {
            std::wstring folded = name;
            for (wchar_t& c : folded)
                c = static_cast<wchar_t>(std::towlower(c));
            return sharedNames.find(folded) != sharedNames.end();
        };
    }
#endif
    PaneDescribeOptions describe;
    if (options.filesOnly)
        describe.folders = pluginFs ? PaneDescribeOptions::Folders::OmitProvider : PaneDescribeOptions::Folders::OmitDisk;
    g.rows = DescribeDiskListing(listing, isRoot, hasUpDir, own, QtPaneFallbackUpDirTime(), describe,
                                 lookups, options.filter);
    PerfMark("list.described");
    PaneSortRows(g.rows, options.sort);
    g.sortedBy = options.sort;
    PerfMark("list.sorted");
    g.cellFormats = options.cells;
    g.typeNames = options.cells != nullptr ? options.types : nullptr;
    PerfMark("list.cells");
    PerfMark("list.types");
    return g;
}

std::size_t QtPaneLazyCellCount(const QtPaneGeneration& generation)
{
    if (generation.cellFormats == nullptr)
        return 0;
    return PaneDetailedDiskCellCount + (generation.typeNames != nullptr ? 1 : 0);
}

std::wstring QtPaneLazyCell(const QtPaneGeneration& g, std::size_t row, int cell)
{
    if (g.cellFormats == nullptr || row >= g.rows.rows.size() || cell < 0 ||
        static_cast<std::size_t>(cell) >= QtPaneLazyCellCount(g))
        return std::wstring();
    if (g.lazyCells.size() != g.rows.rows.size())
        g.lazyCells.assign(g.rows.rows.size(), {});
    std::optional<std::wstring>& made = g.lazyCells[row][static_cast<std::size_t>(cell)];
    if (made)
        return *made;
    const PaneRowValue& value = g.rows.rows[row];
    if (cell < PaneDetailedDiskCellCount)
    {
        made = PaneDetailedDiskCell(cell, value.kind, value.size, value.lastWrite, value.attributes, *g.cellFormats,
                                    value.sizeValid);
        return *made;
    }
    std::wstring ext, association;
    if (value.kind == PaneRowKind::File && value.extOffset < value.name.size())
    {
        ext = value.name.substr(value.extOffset);
        auto found = g.lazyTypeNames.find(ext);
        if (found == g.lazyTypeNames.end())
            found = g.lazyTypeNames.emplace(ext, QtPaneFileTypeName(ext)).first;
        association = found->second;
    }
    made = PaneTypeCellText(value.kind, ext, association, *g.typeNames);
    return *made;
}

QtPaneLister::QtPaneLister(IFileSystem& fs, Deliver deliver)
    : fs_(fs), deliver_(std::move(deliver)), context_(std::make_unique<QObject>())
{
}

QtPaneLister::~QtPaneLister()
{
    for (Job& job : jobs_)
        job.stop->store(true);
    for (Job& job : jobs_)
        if (job.thread.joinable())
            job.thread.join();
}

void QtPaneLister::CancelPending()
{
    for (Job& job : jobs_)
        job.stop->store(true);
    for (Job& job : jobs_)
        if (job.thread.joinable())
            job.thread.join();
    jobs_.clear();
    ++latest_;
    context_ = std::make_unique<QObject>();
}

void QtPaneLister::JoinFinished()
{
    for (auto it = jobs_.begin(); it != jobs_.end();)
    {
        if (it->done->load())
        {
            it->thread.join();
            it = jobs_.erase(it);
        }
        else
            ++it;
    }
}

std::uint64_t QtPaneLister::Request(const std::wstring& path, Deliver receive, bool leavingFolder,
                                    std::optional<QtPaneReadOptions> overrideOptions)
{
    JoinFinished();
    for (Job& job : jobs_)
        job.stop->store(true);
    const std::uint64_t revision = ++latest_;
    Job job;
    job.stop = std::make_shared<std::atomic<bool>>(false);
    job.done = std::make_shared<std::atomic<bool>>(false);
    QObject* context = context_.get();
    IFileSystem* fs = &fs_;
    std::shared_ptr<std::atomic<bool>> stop = job.stop, done = job.done;
    QtPaneReadOptions options = overrideOptions ? std::move(*overrideOptions) : options_;
    if (leavingFolder)
        options.filter.hiddenName = {};
    job.thread = std::thread(
        [this, context, fs, path, revision, options, stop, done, receive = std::move(receive)]() mutable
        {
            auto generation = std::make_shared<const QtPaneGeneration>(
                ListPaneFolder(*fs, path, revision, options, [stop]() { return stop->load(); }));
            QMetaObject::invokeMethod(
                context,
                [this, generation, receive = std::move(receive)]()
                {
                    if (generation->rows.revision == latest_)
                        (receive ? receive : deliver_)(generation);
                },
                Qt::QueuedConnection);
            done->store(true);
        });
    jobs_.push_back(std::move(job));
    return revision;
}

std::uint64_t QtPaneLister::RequestListed(Provider source, const std::wstring& path, DiskListing listing, std::optional<DiskListingEntry> own,
                                          bool hasUpDir, std::shared_ptr<const QtPluginPanelView> pluginView)
{
    JoinFinished();
    for (Job& job : jobs_)
        job.stop->store(true);
    const std::uint64_t revision = ++latest_;
    listing.revision = revision;
    auto options = options_;
    if (source == Provider::Archive)
        options.filesOnly = false;
    auto described = std::make_shared<QtPaneGeneration>(DescribePaneFolder(path, listing, !hasUpDir, hasUpDir, own, options,
                                                                           source == Provider::PluginFS));
    described->pluginView = std::move(pluginView);
    std::shared_ptr<const QtPaneGeneration> generation = std::move(described);
    QMetaObject::invokeMethod(
        context_.get(),
        [this, generation]()
        {
            if (generation->rows.revision == latest_)
                deliver_(generation);
        },
        Qt::QueuedConnection);
    return revision;
}

void QtPaneLister::StopKeeping()
{
    if (!jobs_.empty())
        jobs_.back().stop->store(true);
}
}
