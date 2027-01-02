// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "TileGeometry.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>

struct PaneSelectionRows
{
    int count = 0;
    bool upDirFirst = false;
    std::function<bool(int)> get;
    std::function<void(int, bool)> set;
};

struct PaneSelectionChange
{
    int delta = 0;
    int first = -1, last = -1;

    bool Changed() const { return first != -1; }
    void Note(int row, bool selected)
    {
        delta += selected ? 1 : -1;
        if (first == -1 || row < first)
            first = row;
        if (row > last)
            last = row;
    }
    void Merge(const PaneSelectionChange& o)
    {
        delta += o.delta;
        if (o.first != -1 && (first == -1 || o.first < first))
            first = o.first;
        if (o.last > last)
            last = o.last;
    }
};

inline bool PaneRowSelectable(const PaneSelectionRows& rows, int row)
{
    return row >= 0 && row < rows.count && !(row == 0 && rows.upDirFirst);
}

inline PaneSelectionChange PaneSetSel(PaneSelectionRows& rows, bool select, int row)
{
    PaneSelectionChange c;
    if (PaneRowSelectable(rows, row) && rows.get(row) != select)
    {
        rows.set(row, select);
        c.Note(row, select);
    }
    return c;
}

inline PaneSelectionChange PaneSetSelRange(PaneSelectionRows& rows, bool select, int a, int b)
{
    PaneSelectionChange c;
    if (a > b)
        std::swap(a, b);
    for (int row = a < 0 ? 0 : a; row <= b && row < rows.count; row++)
        c.Merge(PaneSetSel(rows, select, row));
    return c;
}

inline bool PaneRightButtonSelects(bool ctrl, bool primaryContextMenu)
{
    return ctrl != !primaryContextMenu;
}

inline PaneSelectionChange PaneSetSelAll(PaneSelectionRows& rows, bool select)
{
    return PaneSetSelRange(rows, select, 0, rows.count - 1);
}

inline PaneSelectionChange PaneInvertSel(PaneSelectionRows& rows, int from)
{
    PaneSelectionChange c;
    for (int row = from < 0 ? 0 : from; row < rows.count; row++)
        c.Merge(PaneSetSel(rows, !rows.get(row), row));
    return c;
}

inline PaneSelectionChange PaneSetSelWhere(PaneSelectionRows& rows, bool select, int from,
                                           const std::function<bool(int)>& matches, bool* matched = nullptr)
{
    PaneSelectionChange c;
    bool any = false;
    for (int row = from < 0 ? 0 : from; row < rows.count; row++)
        if (PaneRowSelectable(rows, row) && matches(row))
        {
            any = true;
            c.Merge(PaneSetSel(rows, select, row));
        }
    if (matched != nullptr)
        *matched = any;
    return c;
}

inline int PaneFindSelected(const PaneSelectionRows& rows, int from, bool next, bool skip)
{
    const int delta = skip ? 1 : 0;
    if (next)
    {
        for (int row = from + delta; row < rows.count; row++)
            if (row >= 0 && rows.get(row))
                return row;
    }
    else
    {
        for (int row = from - delta; row >= 0; row--)
            if (row < rows.count && rows.get(row))
                return row;
    }
    return -1;
}

struct PaneShiftRange
{
    int start = 0;
    bool polarity = true;
    bool caretMarked = false;
};

inline PaneShiftRange PaneShiftBegin(const PaneSelectionRows& rows, int caret)
{
    PaneShiftRange r;
    r.start = caret;
    r.polarity = !(caret >= 0 && caret < rows.count && rows.get(caret));
    return r;
}

namespace pane_selection_detail
{
inline bool InRange(const PaneShiftRange& r, int caret, bool caretMarked, int row)
{
    if (row == caret)
        return caretMarked;
    return caret > r.start ? row >= r.start && row < caret : caret < r.start ? row > caret && row <= r.start : false;
}
}

inline PaneSelectionChange PaneShiftMove(PaneSelectionRows& rows, PaneShiftRange& range, int from, int to, bool edge)
{
    using pane_selection_detail::InRange;
    PaneSelectionChange c;
    const int lo = (std::min)((std::min)(from, to), range.start), hi = (std::max)((std::max)(from, to), range.start);
    for (int row = lo; row <= hi; row++)
    {
        const bool was = InRange(range, from, range.caretMarked, row);
        const bool now = InRange(range, to, edge, row);
        if (was != now)
            c.Merge(PaneSetSel(rows, now ? range.polarity : !range.polarity, row));
    }
    range.caretMarked = edge;
    return c;
}

enum class PaneViewKind
{
    Detailed,
    Brief,
    Icons,
};

struct PaneMoveGeometry
{
    PaneViewKind view = PaneViewKind::Detailed;
    int entireItemsInColumn = 1;
    int entireColumns = 1;
    int columns = 1;
};

enum class PaneMoveKey
{
    Up,
    Down,
    PageUp,
    PageDown,
    Left,
    Right,
    Home,
    End,
};

struct PaneCaretMoveResult
{
    int caret = 0;
    bool edge = false;
    bool forced = false;
    int scrollColumns = 0;
};

inline PaneCaretMoveResult PaneCaretMove(PaneMoveKey key, bool shift, bool ctrl, bool alt, int caret, int count,
                                         int dirCount, const PaneMoveGeometry& g,
                                         const std::function<int(int from, bool next, bool skip)>& findSelected)
{
    PaneCaretMoveResult r;
    r.caret = caret;
    const bool shiftOnly = shift && !ctrl && !alt;
    const int last = count - 1;
    switch (key)
    {
    case PaneMoveKey::Up:
        if (caret > 0)
        {
            if (alt)
            {
                const int found = findSelected(caret, false, true);
                if (found >= 0)
                    r.caret = found;
            }
            else if (g.view == PaneViewKind::Icons)
            {
                r.caret -= g.columns;
                if (r.caret < 0)
                {
                    r.caret = 0;
                    r.edge = shiftOnly;
                }
            }
            else
                r.caret--;
        }
        else
            r.edge = shiftOnly;
        break;
    case PaneMoveKey::Down:
        if (caret < last)
        {
            if (alt)
            {
                const int found = findSelected(caret, true, true);
                if (found >= 0)
                    r.caret = found;
            }
            else if (g.view == PaneViewKind::Icons)
            {
                r.caret += g.columns;
                if (r.caret >= count)
                {
                    r.caret = last;
                    r.edge = shiftOnly;
                }
            }
            else
                r.caret++;
        }
        else
            r.edge = shiftOnly;
        break;
    case PaneMoveKey::PageUp:
    case PaneMoveKey::PageDown:
    {
        int page = g.view == PaneViewKind::Detailed ? g.entireItemsInColumn - 1
                   : g.view == PaneViewKind::Brief ? g.entireColumns * g.entireItemsInColumn
                                                   : g.entireItemsInColumn * g.columns;
        if (page <= 0)
            page = 1;
        if (key == PaneMoveKey::PageDown)
        {
            r.caret += page;
            if (r.caret >= count)
            {
                r.caret = last;
                r.edge = shiftOnly;
            }
        }
        else
        {
            r.caret -= page;
            if (r.caret < 0)
            {
                r.caret = 0;
                r.edge = shiftOnly;
            }
        }
        break;
    }
    case PaneMoveKey::Left:
    case PaneMoveKey::Right:
    {
        const bool left = key == PaneMoveKey::Left;
        if (g.view == PaneViewKind::Detailed)
            r.scrollColumns = left ? -1 : 1;
        else if (g.view == PaneViewKind::Brief)
        {
            r.caret += left ? -g.entireItemsInColumn : g.entireItemsInColumn;
            if (r.caret < 0 || r.caret > last)
            {
                r.caret = left ? 0 : last;
                r.edge = shiftOnly;
            }
        }
        else if (left ? caret > 0 : caret < last)
            r.caret += left ? -1 : 1;
        else
            r.edge = shiftOnly;
        break;
    }
    case PaneMoveKey::Home:
        if (alt)
        {
            const int found = findSelected(0, true, false);
            if (found >= 0)
                r.caret = found;
        }
        else
            r.caret = ctrl && count > dirCount ? dirCount : 0;
        r.edge = true;
        break;
    case PaneMoveKey::End:
    {
        const int end = last > 0 ? last : 0;
        if (alt)
        {
            const int found = findSelected(end, false, false);
            if (found >= 0)
                r.caret = found;
        }
        else
            r.caret = end;
        r.edge = true;
        break;
    }
    }
    if (r.caret < 0)
        r.caret = 0;
    r.forced = r.edge && key != PaneMoveKey::Home && key != PaneMoveKey::End;
    return r;
}

inline int PaneToggleAndAdvance(PaneSelectionRows& rows, int caret, PaneSelectionChange& change)
{
    if (rows.count <= 0)
        return caret;
    change.Merge(PaneSetSel(rows, !rows.get(caret), caret));
    return caret + 1 < rows.count ? caret + 1 : caret;
}

inline PaneSelectionChange PaneShiftClick(PaneSelectionRows& rows, bool polarity, int caret, int row)
{
    if (caret == row)
        return {};
    return PaneSetSelRange(rows, polarity, caret, row);
}

inline bool PaneBoxStartClears(bool shift, bool ctrl)
{
    return !shift && !ctrl;
}

inline bool PaneBoxStep(bool ctrl, bool selected, bool inOld, bool inNew)
{
    if (inOld == inNew)
        return selected;
    if (ctrl)
        return !selected;
    return inNew;
}

enum class PaneBoxView
{
    Detailed,
    Brief,
    Icons,
    Thumbnails,
    Tiles,
};

struct PaneBoxRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

inline bool PaneBoxCovers(PaneBoxView view, const PaneBoxRect& box, int filesTop, int col, int row, int itemWidth,
                          int itemHeight, int mapWidth, int squareWidth, int squareHeight)
{
    const bool detailed = view == PaneBoxView::Detailed;
    if (col < (detailed ? 0 : box.left / itemWidth) || col > (detailed ? 0 : box.right / itemWidth) ||
        row < (box.top - filesTop) / itemHeight || row > (box.bottom - filesTop) / itemHeight)
        return false;
    int mx = col * itemWidth, my = row * itemHeight, mw = squareWidth, mh = squareHeight;
    switch (view)
    {
    case PaneBoxView::Detailed:
    case PaneBoxView::Brief:
        return !(box.left > mx + mapWidth);
    case PaneBoxView::Icons:
    case PaneBoxView::Thumbnails:
        mx += (itemWidth - mw) / 2;
        my += 2;
        break;
    case PaneBoxView::Tiles:
        mx += 4;
        my += TileIconOffsetY(itemHeight, mh);
        break;
    }
    return !(box.right < mx || box.left > mx + mw || box.bottom < my || box.top > my + mh);
}

inline bool PaneActsOnCaretRow(int selectedCount, bool caretIsUpDir)
{
    return selectedCount == 0 && !caretIsUpDir;
}
