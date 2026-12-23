// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPanelIconReader.h"

#include "common/IconReadOrder.h"

#include <algorithm>
#include <chrono>

namespace sally::qt
{
class QtPanelIconReader::Rows final : public IconReadVisibleRows
{
public:
    explicit Rows(const Visible& visible) : visible_(visible) {}

    bool Valid(int* version) override
    {
        *version = visible_.version;
        return visible_.valid;
    }

    bool Contains(int index, bool  , bool surround, bool* valid, int* version) override
    {
        *valid = visible_.valid;
        *version = visible_.version;
        const std::vector<unsigned char>& rows = surround ? visible_.surround : visible_.visible;
        return visible_.valid && index >= 0 && index < static_cast<int>(rows.size()) && rows[static_cast<size_t>(index)] != 0;
    }

private:
    const Visible& visible_;
};

QtPanelIconReader::QtPanelIconReader(Read read, Loaded loaded)
    : read_(std::move(read)), loaded_(std::move(loaded)), thread_([this] { Run(); })
{
}

QtPanelIconReader::~QtPanelIconReader()
{
    {
        std::lock_guard<std::mutex> guard(lock_);
        quit_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void QtPanelIconReader::Start(unsigned generation, const std::wstring& directory, int size, std::vector<Entry> entries,
                              const std::vector<int>& visible, const std::vector<int>& surround, int thumbnailSize,
                              std::vector<OverlayRow> overlays)
{
    {
        std::lock_guard<std::mutex> guard(lock_);
        generation_ = generation;
        directory_ = directory;
        size_ = size;
        thumbnailSize_ = thumbnailSize;
        entries_ = std::move(entries);
        state_.assign(entries_.size(), 0);
        thumbnails_.assign(entries_.size(), Thumbnail());
        quality_.assign(entries_.size(), 0);
        order_.clear();
        visible_.visible.assign(entries_.size(), 0);
        visible_.surround.assign(entries_.size(), 0);
        MarkVisible(visible, surround);
        overlayRows_ = std::move(overlays);
        overlays_.clear();
        work_ = !entries_.empty() || !overlayRows_.empty();
        reading_ = work_;
    }
    wake_.notify_all();
}

void QtPanelIconReader::Stop()
{
    std::lock_guard<std::mutex> guard(lock_);
    generation_++;
    entries_.clear();
    state_.clear();
    thumbnails_.clear();
    quality_.clear();
    order_.clear();
    overlayRows_.clear();
    overlays_.clear();
    work_ = false;
    reading_ = false;
}

void QtPanelIconReader::SetOverlays(std::function<AskOverlay()> make)
{
    std::lock_guard<std::mutex> guard(lock_);
    makeOverlays_ = std::move(make);
}

int QtPanelIconReader::Overlay(unsigned generation, int row) const
{
    std::lock_guard<std::mutex> guard(lock_);
    const auto found = generation == generation_ ? overlays_.find(row) : overlays_.end();
    return found != overlays_.end() ? found->second : -1;
}

void QtPanelIconReader::SetThumbnailReader(ReadThumbnail read)
{
    std::lock_guard<std::mutex> guard(lock_);
    readThumbnail_ = std::move(read);
}

bool QtPanelIconReader::ThumbnailOf(unsigned generation, int entry, Thumbnail& thumbnail) const
{
    std::lock_guard<std::mutex> guard(lock_);
    if (generation != generation_ || entry < 0 || entry >= static_cast<int>(thumbnails_.size()) ||
        !thumbnails_[static_cast<size_t>(entry)].IsValid())
        return false;
    thumbnail = thumbnails_[static_cast<size_t>(entry)];
    return true;
}

void QtPanelIconReader::SetVisible(const std::vector<int>& visible, const std::vector<int>& surround)
{
    std::lock_guard<std::mutex> guard(lock_);
    MarkVisible(visible, surround);
}

void QtPanelIconReader::MarkVisible(const std::vector<int>& visible, const std::vector<int>& surround)
{
    std::fill(visible_.visible.begin(), visible_.visible.end(), 0);
    std::fill(visible_.surround.begin(), visible_.surround.end(), 0);
    for (int entry : visible)
        if (entry >= 0 && entry < static_cast<int>(visible_.visible.size()))
            visible_.visible[static_cast<size_t>(entry)] = 1;
    for (int entry : surround)
        if (entry >= 0 && entry < static_cast<int>(visible_.surround.size()))
            visible_.surround[static_cast<size_t>(entry)] = 1;
    visible_.valid = true;
    visible_.version++;
}

void QtPanelIconReader::InvalidateVisible()
{
    std::lock_guard<std::mutex> guard(lock_);
    visible_.valid = false;
}

bool QtPanelIconReader::Icon(unsigned generation, int entry, SalIconPixels& icon, bool* stale) const
{
    std::lock_guard<std::mutex> guard(lock_);
    if (generation != generation_ || entry < 0 || entry >= static_cast<int>(entries_.size()))
        return false;
    const Entry& e = entries_[static_cast<size_t>(entry)];
    const bool read = state_[static_cast<size_t>(entry)] == 1;
    if (!read && !(e.old && e.icon.IsValid()))
        return false;
    icon = e.icon;
    if (stale != nullptr)
        *stale = !read;
    return icon.IsValid();
}

std::vector<int> QtPanelIconReader::ReadOrder() const
{
    std::lock_guard<std::mutex> guard(lock_);
    return order_;
}

bool QtPanelIconReader::Reading() const
{
    std::lock_guard<std::mutex> guard(lock_);
    return reading_;
}

void QtPanelIconReader::Run()
{
    AskOverlay askOverlay;
    std::unique_lock<std::mutex> l(lock_);
    for (;;)
    {
        wake_.wait(l, [this] { return quit_ || work_; });
        if (quit_)
            return;
        work_ = false;
        const unsigned generation = generation_;
        auto interrupted = [&] { return quit_ || work_ || generation != generation_; };
        bool stopped = false;
        for (int round = 0; round < 2 && !stopped; round++)
        {
            if (round == 1)
            {
                bool failed = false;
                for (unsigned char& s : state_)
                    if (s == 2)
                    {
                        s = 0;
                        failed = true;
                    }
                if (!failed)
                    break;
                if (wake_.wait_for(l, std::chrono::milliseconds(500), interrupted))
                {
                    stopped = true;
                    break;
                }
            }
            const bool thumbnails = readThumbnail_ && thumbnailSize_ > 0 &&
                                    std::any_of(entries_.begin(), entries_.end(), [](const Entry& e) { return e.thumbnail; });
            IconReadOrder order(IconReadNewIcons, false, false, thumbnails);
            Rows rows(visible_);
            int i = 0;
            for (;;)
            {
                const int count = static_cast<int>(entries_.size());
                if (order.Next(count, count, rows, i) == IconReadStep::Done)
                    break;
                const Entry& e = entries_[static_cast<size_t>(i)];
                const bool again = e.thumbnail && quality_[static_cast<size_t>(i)] != 0;
                const int kind = e.thumbnail ? (again ? IconReadOldThumbnails : IconReadNewThumbnails)
                                             : (e.old ? IconReadOldIcons : IconReadNewIcons);
                if ((state_[static_cast<size_t>(i)] != 0 && !(again && state_[static_cast<size_t>(i)] == 1)) ||
                    kind != order.Wanted() || (e.thumbnail && !thumbnails))
                    continue;
                state_[static_cast<size_t>(i)] = 3;
                Entry asked;
                asked.name = e.name;
                asked.directory = e.directory;
                asked.row = e.row;
                asked.typeKey = e.typeKey;
                asked.thumbnail = e.thumbnail;
                const std::wstring directory = directory_;
                const int size = e.thumbnail ? thumbnailSize_ : size_;
                const ReadThumbnail readThumbnail = readThumbnail_;
                l.unlock();
                SalIconPixels icon;
                Thumbnail thumbnail;
                const bool ok = e.thumbnail ? readThumbnail(directory, asked, size, !again, thumbnail) && thumbnail.IsValid()
                                            : read_(directory, asked, size, icon) && icon.IsValid();
                l.lock();
                if (interrupted())
                {
                    stopped = true;
                    break;
                }
                Entry& done = entries_[static_cast<size_t>(i)];
                if (done.thumbnail)
                {
                    if (ok)
                    {
                        quality_[static_cast<size_t>(i)] = !again && thumbnail.onlyPreview ? 1 : 0;
                        thumbnails_[static_cast<size_t>(i)] = std::move(thumbnail);
                        state_[static_cast<size_t>(i)] = 1;
                    }
                    else if (again)
                        quality_[static_cast<size_t>(i)] = 0;
                    else
                        state_[static_cast<size_t>(i)] = 2;
                }
                else if (ok)
                {
                    done.icon = std::move(icon);
                    state_[static_cast<size_t>(i)] = 1;
                }
                else
                    state_[static_cast<size_t>(i)] = 2;
                order_.push_back(i);
                l.unlock();
                loaded_(generation, i);
                l.lock();
                if (interrupted())
                {
                    stopped = true;
                    break;
                }
            }
        }
        for (size_t i = 0; !stopped && i < overlayRows_.size(); i++)
        {
            const OverlayRow asked = overlayRows_[i];
            const std::wstring path = directory_.empty() || directory_.back() == L'\\' ? directory_ + asked.name : directory_ + L'\\' + asked.name;
            const auto make = makeOverlays_;
            l.unlock();
            if (!askOverlay && make)
                askOverlay = make();
            const int handler = askOverlay ? askOverlay(path, asked.attributes, asked.ownMark) : -1;
            l.lock();
            if (interrupted())
                stopped = true;
            else if (handler >= 0)
            {
                overlays_[asked.row] = handler;
                l.unlock();
                loaded_(generation, -2 - asked.row);
                l.lock();
                stopped = interrupted();
            }
        }
        if (!stopped)
        {
            reading_ = false;
            l.unlock();
            loaded_(generation, -1);
            l.lock();
        }
    }
}
}
