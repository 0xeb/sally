// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/IconPixels.h"

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sally::qt
{
class QtPanelIconReader
{
public:
    struct Entry
    {
        std::wstring name;
        bool directory = false;
        int row = -1;
        std::wstring typeKey;
        bool old = false;
        bool thumbnail = false;
        SalIconPixels icon;
    };

    using Read = std::function<bool(const std::wstring& directory, const Entry& entry, int size, SalIconPixels& icon)>;
    using Loaded = std::function<void(unsigned generation, int entry)>;
    QtPanelIconReader(Read read, Loaded loaded);

    struct Thumbnail
    {
        int width = 0, height = 0;
        std::vector<std::uint32_t> pixels;
        bool onlyPreview = false;
        bool IsValid() const { return width > 0 && height > 0 && pixels.size() == static_cast<size_t>(width) * height; }
    };
    using ReadThumbnail =
        std::function<bool(const std::wstring& directory, const Entry& entry, int size, bool fast, Thumbnail& thumbnail)>;
    void SetThumbnailReader(ReadThumbnail read);
    bool ThumbnailOf(unsigned generation, int entry, Thumbnail& thumbnail) const;
    struct OverlayRow
    {
        int row = -1;
        std::wstring name;
        unsigned long attributes = 0;
        bool ownMark = false;
    };
    using AskOverlay = std::function<int(const std::wstring& path, unsigned long attributes, bool ownMark)>;
    void SetOverlays(std::function<AskOverlay()> make);
    int Overlay(unsigned generation, int row) const;
    ~QtPanelIconReader();
    QtPanelIconReader(const QtPanelIconReader&) = delete;
    QtPanelIconReader& operator=(const QtPanelIconReader&) = delete;

    void Start(unsigned generation, const std::wstring& directory, int size, std::vector<Entry> entries,
               const std::vector<int>& visible, const std::vector<int>& surround, int thumbnailSize = 0,
               std::vector<OverlayRow> overlays = {});
    void Stop();

    void SetVisible(const std::vector<int>& visible, const std::vector<int>& surround);
    void InvalidateVisible();

    bool Icon(unsigned generation, int entry, SalIconPixels& icon, bool* stale = nullptr) const;
    std::vector<int> ReadOrder() const;
    bool Reading() const;

private:
    struct Visible
    {
        bool valid = false;
        int version = 0;
        std::vector<unsigned char> visible, surround;
    };
    class Rows;

    void Run();
    void MarkVisible(const std::vector<int>& visible, const std::vector<int>& surround);

    Read read_;
    Loaded loaded_;
    mutable std::mutex lock_;
    std::condition_variable wake_;
    bool quit_ = false;
    bool work_ = false;
    bool reading_ = false;
    unsigned generation_ = 0;
    std::wstring directory_;
    int size_ = 16;
    int thumbnailSize_ = 0;
    ReadThumbnail readThumbnail_;
    std::vector<Thumbnail> thumbnails_;
    std::vector<unsigned char> quality_;
    std::vector<Entry> entries_;
    std::vector<unsigned char> state_;
    std::vector<int> order_;
    std::function<AskOverlay()> makeOverlays_;
    std::vector<OverlayRow> overlayRows_;
    std::map<int, int> overlays_;
    Visible visible_;
    std::thread thread_;
};
}
