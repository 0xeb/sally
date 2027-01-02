// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

enum IconReadWanted
{
    IconReadNone = -1,
    IconReadNewIcons = 0,
    IconReadOldIcons = 2,
    IconReadIconLocation = 3,
    IconReadNewThumbnails = 4,
    IconReadOldThumbnails = 6,
};

class IconReadVisibleRows
{
public:
    virtual ~IconReadVisibleRows() = default;
    virtual bool Valid(int* version) = 0;
    virtual bool Contains(int index, bool overlay, bool surround, bool* valid, int* version) = 0;
};

inline void IconReadSurroundRows(int& first, int& count)
{
    const int shown = first;
    if (first > 0)
        first -= count;
    if (first < 0)
        first = 0;
    count = count * 2 + (shown - first);
}

inline void IconReadClampRows(int first, int& count, int total)
{
    if (first + count > total)
        count = total - first;
    if (count < 0)
        count = 0;
}

enum class IconReadStep
{
    Icon,
    Overlay,
    Done,
};

class IconReadOrder
{
public:
    IconReadOrder(int wanted, bool readOverlays, bool onlyVisible, bool thumbnails)
        : wanted_(wanted), canReadOverlays_(readOverlays), onlyVisible_(onlyVisible), thumbnails_(thumbnails)
    {
    }

    IconReadStep Next(int iconCount, int rowCount, IconReadVisibleRows& rows, int& index)
    {
        for (;;)
        {
            if (i_ < (overlaysNow_ ? rowCount : iconCount))
            {
                bool skip = false;
                if (selectMode_ == 1)
                {
                    int version;
                    if (rows.Valid(&version))
                    {
                        Restart(version);
                        continue;
                    }
                }
                else if (selectMode_ == 2 || selectMode_ == 3)
                {
                    int version;
                    bool valid;
                    const bool contains = rows.Contains(i_, overlaysNow_, selectMode_ == 3, &valid, &version);
                    if (!contains && valid && version == lastVersion_)
                        skip = true;
                    else if (!valid)
                    {
                        i_ = 0;
                        selectMode_ = 1;
                        overlaysNow_ = false;
                        continue;
                    }
                    else if (version != lastVersion_)
                    {
                        Restart(version);
                        continue;
                    }
                }
                else
                {
                    int version;
                    if (rows.Valid(&version) && version != lastVersion_)
                    {
                        Restart(version);
                        continue;
                    }
                }
                index = i_++;
                if (skip)
                {
                    someSkipped_ = true;
                    continue;
                }
                return overlaysNow_ ? IconReadStep::Overlay : IconReadStep::Icon;
            }

            if (canReadOverlays_ && !overlaysNow_)
            {
                i_ = 0;
                overlaysNow_ = true;
                continue;
            }
            overlaysNow_ = false;
            if (!onlyVisible_ && (selectMode_ == 2 || selectMode_ == 3))
            {
                i_ = 0;
                selectMode_++;
                continue;
            }
            canReadOverlays_ = false;
            bool done = false;
            switch (wanted_)
            {
            case IconReadNewIcons:
                wanted_ = thumbnails_ ? IconReadNewThumbnails : IconReadOldIcons;
                break;
            case IconReadNewThumbnails:
                wanted_ = IconReadOldIcons;
                break;
            case IconReadOldIcons:
                if (thumbnails_)
                    wanted_ = IconReadOldThumbnails;
                else
                    done = true;
                break;
            default:
                done = true;
                break;
            }
            if (done)
                return IconReadStep::Done;
            if (selectMode_ == 4)
                selectMode_ = 2;
            i_ = 0;
        }
    }

    int Wanted() const { return wanted_; }
    bool SomeSkipped() const { return someSkipped_; }
    int LastVersion() const { return lastVersion_; }

private:
    void Restart(int version)
    {
        i_ = 0;
        lastVersion_ = version;
        selectMode_ = 2;
        overlaysNow_ = false;
    }

    int wanted_;
    bool canReadOverlays_;
    bool onlyVisible_;
    bool thumbnails_;
    int selectMode_ = 1;
    bool overlaysNow_ = false;
    int lastVersion_ = -1;
    bool someSkipped_ = false;
    int i_ = 0;
};
