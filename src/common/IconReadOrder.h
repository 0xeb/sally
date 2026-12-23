// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The order in which a panel's icon reader visits its rows (the panel's icon reader thread): one
// round goes through the icons the panel wants, first the visible rows, then a page around them,
// then the rest; in each part the new icons, then the new thumbnails, the inherited (old) icons
// and the old thumbnails, and on a disk's first round the rows' overlays after each part's icons.
// A change of the visible rows starts again from them. Native's reader and the Qt frontends share
// this order; each reads the icons itself.

// What a round reads (CIconData's flags): an icon from its file, its icon location, a thumbnail
enum IconReadWanted
{
    IconReadNone = -1,         // nothing (an unexpected panel type)
    IconReadNewIcons = 0,      // read from the file (disk, or a plugin's own icons)
    IconReadOldIcons = 2,      // inherited from the listing before a refresh
    IconReadIconLocation = 3,  // archives and plugins with icons from the registry
    IconReadNewThumbnails = 4, // the first thumbnails
    IconReadOldThumbnails = 6, // inherited, or only a preview
};

// The panel's visible rows as the reader sees them (CVisibleItemsArray): a version that changes
// with them, and whether row 'index' is among them ('surround': the page around them). Asked
// under the reader's lock.
class IconReadVisibleRows
{
public:
    virtual ~IconReadVisibleRows() = default;
    // IsArrValid: false while the panel has not told the visible rows since they changed
    virtual bool Valid(int* version) = 0;
    // ArrContains / ArrContainsIndex: 'overlay' is the row (directories first, then files),
    // otherwise the icon's entry
    virtual bool Contains(int index, bool overlay, bool surround, bool* valid, int* version) = 0;
};

// CVisibleItemsArray::RefreshArr: the page around the visible rows ('first', 'count': the rows
// shown, the last one partly) - a page above them (none above the first row) and a page below
inline void IconReadSurroundRows(int& first, int& count)
{
    const int shown = first;
    if (first > 0)
        first -= count;
    if (first < 0)
        first = 0;
    count = count * 2 + (shown - first);
}

// the rows kept within the listing's 'total'
inline void IconReadClampRows(int first, int& count, int total)
{
    if (first + count > total)
        count = total - first;
    if (count < 0)
        count = 0;
}

enum class IconReadStep
{
    Icon,    // read the icon (or thumbnail) entry 'index' if its flag is Wanted() and not done yet
    Overlay, // read the overlay of row 'index' if not done yet
    Done,    // the round is over
};

class IconReadOrder
{
public:
    // 'wanted': the round's first kind (IconReadNewIcons for a disk or a plugin's own icons,
    // IconReadIconLocation for archives and registry icons); 'readOverlays': a disk's first round
    // with an overlay handler; 'onlyVisible': only the visible rows (an inactive window's refresh,
    // or user-menu icons still loading); 'thumbnails': read thumbnails after the icons
    IconReadOrder(int wanted, bool readOverlays, bool onlyVisible, bool thumbnails)
        : wanted_(wanted), canReadOverlays_(readOverlays), onlyVisible_(onlyVisible), thumbnails_(thumbnails)
    {
    }

    // The next entry to look at; 'iconCount' the icon cache's entries, 'rowCount' the panel's rows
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
                else // selectMode_ == 4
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

            // a part is over: its overlays, then the next part, then the next kind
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
            canReadOverlays_ = false; // the first part read them all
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
    // a row outside the visible ones was passed over (an only-visible round leaves work behind)
    bool SomeSkipped() const { return someSkipped_; }
    // the visible rows' version the round went by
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
    // 1 in order (the visible rows unknown), 2 the visible rows, 3 a page around them, 4 in order
    int selectMode_ = 1;
    bool overlaysNow_ = false;
    int lastVersion_ = -1;
    bool someSkipped_ = false;
    int i_ = 0;
};
