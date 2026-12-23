// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// A pane's selection, toolkit-neutral: native's rules for which rows are selected and where the
// caret goes, as functions over a small accessor - native keeps the bits in its records, the Qt
// panes in a vector beside their rows. ".." is never selectable. There is no anchor row: a Shift
// range extends from the caret, selecting or unselecting by the caret row's state when Shift went
// down; a range walked back over is unmarked again (the one place this departs from Open
// Salamander, with Select All in an empty folder being silent and Restore Selection skipping "..").

#include "TileGeometry.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>

// What the rules read and write
struct PaneSelectionRows
{
    int count = 0;           // the rows shown, ".." included
    bool upDirFirst = false; // row 0 is ".."
    std::function<bool(int)> get;
    std::function<void(int, bool)> set; // only called when the row's state changes
};

// What a change did: how the selected count moved, the rows to repaint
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

// one row (skipped when it is "..")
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

// rows a..b in either order, ".." skipped
inline PaneSelectionChange PaneSetSelRange(PaneSelectionRows& rows, bool select, int a, int b)
{
    PaneSelectionChange c;
    if (a > b)
        std::swap(a, b);
    for (int row = a < 0 ? 0 : a; row <= b && row < rows.count; row++)
        c.Merge(PaneSetSel(rows, select, row));
    return c;
}

// every row (".." aside)
// OnRButtonDown: whether the right button selects (else it is the context menu's). "Right-click to
// open shortcut menu (hold CTRL to select/unselect)" (Configuration.PrimaryContextMenu, default on;
// the profile's "Primary Context Menu"): on, Ctrl+right selects; off, the right button alone does
inline bool PaneRightButtonSelects(bool ctrl, bool primaryContextMenu)
{
    return ctrl != !primaryContextMenu;
}

inline PaneSelectionChange PaneSetSelAll(PaneSelectionRows& rows, bool select)
{
    return PaneSetSelRange(rows, select, 0, rows.count - 1);
}

// rows 'from'..end flipped (from: the first directory, or the first file when directories are left
// out: InvertSelection, Configuration.IncludeDirs)
inline PaneSelectionChange PaneInvertSel(PaneSelectionRows& rows, int from)
{
    PaneSelectionChange c;
    for (int row = from < 0 ? 0 : from; row < rows.count; row++)
        c.Merge(PaneSetSel(rows, !rows.get(row), row));
    return c;
}

// rows 'from'..end that 'matches' accepts, set to 'select'; 'matched' says whether any matched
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

// The first selected row from 'from' onwards ('next') or backwards, 'skip' leaving 'from' itself
// out; -1: none (SelectFindNext)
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

// A Shift range: the row the caret was on when Shift went down, and whether it selects or
// unselects (the opposite of that row's state: SelectItems)
struct PaneShiftRange
{
    int start = 0;
    bool polarity = true;
    bool caretMarked = false; // the caret row itself is marked (a move that hit an edge)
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
// the rows a range marks with the caret on 'caret': those between its start and the caret, the
// caret row left out unless an edge move marked it
inline bool InRange(const PaneShiftRange& r, int caret, bool caretMarked, int row)
{
    if (row == caret)
        return caretMarked;
    return caret > r.start ? row >= r.start && row < caret : caret < r.start ? row > caret && row <= r.start : false;
}
} // namespace pane_selection_detail

// The caret moving from 'from' to 'to' with Shift held (an edge move - Home, End, or a move held at
// the list's edge - marks the row it lands on too). Moving away from the range's start marks the
// rows left as native does; moving back unmarks them; crossing the start does both.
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

// The views a caret move depends on, and the list's geometry the caller measured
enum class PaneViewKind
{
    Detailed,
    Brief,
    Icons, // Icons, Thumbnails and Tiles move the same way
};

struct PaneMoveGeometry
{
    PaneViewKind view = PaneViewKind::Detailed;
    int entireItemsInColumn = 1; // the rows a column shows whole
    int entireColumns = 1;       // the columns shown whole (Brief)
    int columns = 1;             // the columns (Icons)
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
    bool edge = false;         // a Shift move marks the row it lands on too
    bool forced = false;       // a Shift move held at the list's edge: it marks that row though the caret stays
    int scrollColumns = 0;     // Detailed's Left/Right: scroll sideways instead (-1, +1)
};

// OnSysKeyDown's caret moves: 'findSelected' (Alt+Up/Down/Home/End) is PaneFindSelected's search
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
                r.edge = shiftOnly; // Shift+PgDn selects the last row too (as FAR and TC)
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
            r.caret = ctrl && count > dirCount ? dirCount : 0; // Ctrl+Home: the first file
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

// Insert and Space: the caret row flipped, the caret one row down when there is one
inline int PaneToggleAndAdvance(PaneSelectionRows& rows, int caret, PaneSelectionChange& change)
{
    if (rows.count <= 0)
        return caret;
    change.Merge(PaneSetSel(rows, !rows.get(caret), caret));
    return caret + 1 < rows.count ? caret + 1 : caret;
}

// Shift+click (left button): the rows from the caret to the clicked one, both included, take the
// range's polarity; the caret moves there
inline PaneSelectionChange PaneShiftClick(PaneSelectionRows& rows, bool polarity, int caret, int row)
{
    if (caret == row)
        return {};
    return PaneSetSelRange(rows, polarity, caret, row);
}

// Box selection (dragging from empty space): starting without Shift or Ctrl clears the selection
inline bool PaneBoxStartClears(bool shift, bool ctrl)
{
    return !shift && !ctrl;
}

// A row as the box moves over it: entering selects it and leaving unselects it; with Ctrl, entering
// and leaving each flip it. Returns its new state.
inline bool PaneBoxStep(bool ctrl, bool selected, bool inOld, bool inNew)
{
    if (inOld == inNew)
        return selected;
    if (ctrl)
        return !selected;
    return inNew;
}

// CFilesMap::SetPoint: whether the box covers the item in the map's cell (col, row). The box is its
// corners in the map's absolute coordinates (the list's scroll added; left <= right, top <= bottom),
// 'filesTop' the file area's top in them. The cell must lie between the corners' cells (Detailed has
// one column); then each view checks its own part, the edges inclusive: Detailed and Brief only that the
// box's left edge reaches the item's map width (its icon and name: 'mapWidth'). Icons and Thumbnails
// use the displayed icon or thumbnail frame centred at the cell's top + 2; Tiles use their vertically centred icon.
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
    const bool detailed = view == PaneBoxView::Detailed; // its one column (GetCROfPoint)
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

// With nothing selected a command acts on the caret row, unless it is ".."
inline bool PaneActsOnCaretRow(int selectedCount, bool caretIsUpDir)
{
    return selectedCount == 0 && !caretIsUpDir;
}
