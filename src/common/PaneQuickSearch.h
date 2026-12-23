// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A panel's quick search, toolkit-neutral (CFilesWindow's QSFindNext, OnChar's search and the
// quick-search keys of OnSysKeyDown): typing in a panel puts the caret on the first row, from the
// caret on, whose name the typed text matches from its start (common/text/QuickSearchMask.h);
// Up/Down/PageUp/PageDown/Home/End go between the matches; Backspace, Left and Right edit the text.
// The state is the text typed ('mask', wildcards as typed) and the part of the caret's name it
// covers ('matched', in the name's own case: where the text caret stands). Native's panel and the
// Qt panes decide alike; each draws its own caret and ends the search on its own events.

#include "text/QuickSearchMask.h"

#include <functional>
#include <string>

// The rows searched, in panel order: 'dirCount' folders, then the files
struct PaneQuickSearchRows
{
    int count = 0;
    int dirCount = 0;
    std::function<const wchar_t*(int)> name;   // the row's (long) name
    std::function<bool(int)> hasExtension;     // a folder: a '.' anywhere in its name; a file: its Ext
};

struct PaneQuickSearchState
{
    std::wstring mask;    // QuickSearchMask: what was typed
    std::wstring matched; // QuickSearch: the caret's name as far as the mask reaches
};

// QSFindNext: from 'from' (one row further with 'skip') towards the end ('next') or the start, no
// wrap, the first row the mask matches; 'matched' becomes the part of its name the mask covers. The
// ".." row (the first folder) matches only an empty mask, and then covers nothing. -1 when none
// (the state unchanged).
inline int PaneQuickSearchFind(const PaneQuickSearchRows& rows, PaneQuickSearchState& state, int from, bool next,
                               bool skip, bool wholeString, wchar_t (*foldChar)(wchar_t))
{
    const int len = static_cast<int>(state.mask.size());
    const int delta = skip ? 1 : 0;
    int offset = 0;
    const std::wstring mask = QuickSearchPrepareMask(state.mask.c_str());
    for (int i = next ? from + delta : from - delta; next ? i < rows.count : i >= 0; next ? i++ : i--)
    {
        const wchar_t* name = rows.name(i);
        const bool hasExtension = rows.hasExtension(i);
        if (i == 0 && i < rows.dirCount && name[0] == L'.' && name[1] == L'.' && name[2] == 0)
        {
            if (len == 0)
            {
                state.matched.clear();
                return i;
            }
        }
        else if (QuickSearchAgree(name, hasExtension, mask.c_str(), wholeString, offset, foldChar))
        {
            state.matched.assign(name, static_cast<size_t>(offset));
            return i;
        }
    }
    return -1;
}

// QSFindNext with typed text: 'text' (a character: one or two code units) appended to the mask
// for the search, taken back when nothing matches
inline int PaneQuickSearchFindTyped(const PaneQuickSearchRows& rows, PaneQuickSearchState& state, int from, bool next,
                                    bool skip, bool wholeString, const std::wstring& text, wchar_t (*foldChar)(wchar_t))
{
    state.mask.append(text);
    const int index = PaneQuickSearchFind(rows, state, from, next, skip, wholeString, foldChar);
    if (index < 0 && !text.empty())
        state.mask.erase(state.mask.size() - text.size()); // the whole character, a surrogate pair too
    return index;
}

// OnChar: a typed character searches on from the caret (its row included), then back from it; the
// row found, or -1 (nothing matched: the character is dropped, no beep)
inline int PaneQuickSearchType(const PaneQuickSearchRows& rows, PaneQuickSearchState& state, int caret,
                               const std::wstring& text, wchar_t (*foldChar)(wchar_t))
{
    int index = PaneQuickSearchFindTyped(rows, state, caret, true, false, false, text, foldChar);
    if (index < 0)
        index = PaneQuickSearchFindTyped(rows, state, caret, false, true, false, text, foldChar);
    return index;
}

// Backspace: the mask's last code unit dropped, and the caret's row matched again (the caret
// stays: the row the search finds is not used); false with an empty mask
inline bool PaneQuickSearchBackspace(const PaneQuickSearchRows& rows, PaneQuickSearchState& state, int caret,
                                     wchar_t (*foldChar)(wchar_t))
{
    if (state.mask.empty())
        return false;
    state.mask.pop_back();
    PaneQuickSearchFind(rows, state, caret, false, false, false, foldChar);
    return true;
}

// Left: one character less of the name covered; the mask loses its last unit too, unless one of
// its last two is a wildcard - then it becomes the covered text (back to a plain prefix)
inline bool PaneQuickSearchLeft(PaneQuickSearchState& state)
{
    if (state.matched.empty())
        return false;
    state.matched.pop_back();
    const size_t len2 = state.mask.size();
    if (len2 > 1 && !QuickSearchIsWildChar(state.mask[len2 - 1]) && !QuickSearchIsWildChar(state.mask[len2 - 2]))
        state.mask.pop_back();
    else
        state.mask = state.matched;
    return true;
}

// Right: the caret's name's next character added to both (not on the ".." row, 'blocked', and not
// past the name's end)
inline bool PaneQuickSearchRight(PaneQuickSearchState& state, const wchar_t* name, bool blocked)
{
    const size_t len = state.matched.size();
    for (size_t i = 0; i < len; i++)
        if (name[i] == 0)
            return false; // the name is shorter than what it covered (a row renamed under the search)
    if (blocked || name[len] == 0)
        return false;
    state.matched.push_back(name[len]);
    state.mask.push_back(name[len]);
    return true;
}

enum class PaneQuickSearchKey
{
    Up,
    Down,
    PageUp,
    PageDown,
    Home,
    End,
};

// What a key does among the matches, as OnSysKeyDown's quick-search block: the caret's new row
// ('caret' when nothing moves). 'find' is the search on the current mask (it updates 'matched' as
// it goes); 'mark' marks a row selected (Shift: the rows stepped from), 'notify' says the
// selection changed (WM_USER_SELCHANGED, as often as native posts it); 'selected' tells a selected
// row (Alt: only selected matches). 'pageSpan' is the rows a page shows (columns x whole rows per
// column). Ctrl+Up/Down are swallowed (no scrolling during a quick search).
struct PaneQuickSearchMoveInput
{
    PaneQuickSearchKey key = PaneQuickSearchKey::Down;
    bool shift = false, ctrl = false, alt = false;
    int caret = 0;
    int count = 0;
    int pageSpan = 0;
    std::function<int(int from, bool next, bool skip)> find; // the row, or -1
    std::function<void(int row)> mark;
    std::function<void()> notify;
    std::function<bool(int row)> selected;
};

inline int PaneQuickSearchMove(const PaneQuickSearchMoveInput& in)
{
    const bool shiftOnly = !in.ctrl && in.shift && !in.alt;
    int newIndex = in.caret;
    switch (in.key)
    {
    case PaneQuickSearchKey::Up:
    case PaneQuickSearchKey::Down:
    {
        const bool next = in.key == PaneQuickSearchKey::Down;
        if (in.ctrl && !in.shift && !in.alt)
            break;
        int lastIndex = in.caret;
        if (shiftOnly)
        {
            in.mark(lastIndex);
            in.notify();
        }
        bool found;
        do
        {
            const int index = in.find(lastIndex, next, true);
            found = index >= 0;
            if (found)
            {
                lastIndex = index;
                if (in.selected(lastIndex))
                    break;
            }
        } while (in.alt && found);
        if (found)
            newIndex = lastIndex;
        break;
    }

    case PaneQuickSearchKey::PageUp:
    case PaneQuickSearchKey::PageDown:
    {
        const bool next = in.key == PaneQuickSearchKey::PageDown;
        const int limit = next ? in.caret + in.pageSpan - 2 : in.caret - in.pageSpan + 2;
        newIndex = in.caret;
        bool found;
        do
        {
            if (shiftOnly)
            {
                in.mark(newIndex);
                in.notify();
            }
            const int index = in.find(newIndex, next, true);
            found = index >= 0;
            if (found)
                newIndex = index;
            if (next ? newIndex > limit : newIndex < limit)
                break;
        } while (found);
        break;
    }

    case PaneQuickSearchKey::Home:
    case PaneQuickSearchKey::End:
    {
        const bool home = in.key == PaneQuickSearchKey::Home;
        if (shiftOnly)
        {
            newIndex = in.caret;
            bool found;
            do
            {
                in.mark(newIndex);
                const int index = in.find(newIndex, !home, true);
                found = index >= 0;
                if (found)
                    newIndex = index;
            } while (found);
            in.notify();
        }
        else
        {
            newIndex = home ? 0 : in.count - 1;
            int index = newIndex;
            bool found;
            bool skip = false;
            do
            {
                const int at = in.find(index, home, skip);
                found = at >= 0;
                if (found)
                    index = at;
                skip = true;
                if (found && in.selected(index))
                    break;
            } while (in.alt && found);
            newIndex = found ? index : in.caret; // Alt+Home/End without a selected match: the caret stays
        }
        break;
    }
    }
    return newIndex;
}

// SetQuickSearchCaretPos's text (the Brief and Detailed views): what to measure for the text
// caret - the covered part of the shown name, or, when the Detailed view shows the extension in a
// column of its own and the match reached into it, the covered part of the extension, measured
// from that column ('offset' from the name's text start)
struct PaneQuickSearchCaretText
{
    int from = 0;   // the shown name's characters measured: from here
    int count = 0;  // this many
    int offset = 0; // added to their width
    bool extension = false;
};

inline PaneQuickSearchCaretText PaneQuickSearchCaretMeasure(bool isDir, bool sortDirsByExt, bool detailed,
                                                            bool extensionColumn, int nameLen, int extStart,
                                                            bool hasExt, int matchedLen, int nameColumnWidth,
                                                            int iconSize)
{
    PaneQuickSearchCaretText t;
    t.count = matchedLen;
    const int preLen = isDir && !sortDirsByExt ? nameLen : extStart;
    // a name like ".htaccess" shows in the Name column though it is all extension
    if ((!isDir || sortDirsByExt) && detailed && extensionColumn && hasExt && extStart > 1 && matchedLen >= preLen)
    {
        t.from = preLen;
        t.count = matchedLen - preLen;
        t.offset = nameColumnWidth + 4 - (3 + iconSize);
        t.extension = true;
    }
    return t;
}

// The text caret in the Icons and Thumbnails views: after the matched part of the label's first line
// (a match running on into the second line stays at the first's end), the line centred in the item,
// one pixel left; the first line's top. 'iconBlock' is what is above the label: 2 + 32 in Icons (at
// any icon size), 3 + the thumbnail's height + 2 in Thumbnails.
inline void PaneIconsQuickSearchCaret(int itemLeft, int itemTop, int itemWidth, int iconBlock, int line1Width, int textWidth,
                                      int& x, int& y)
{
    if (textWidth > line1Width)
        textWidth = line1Width;
    x = itemLeft + (itemWidth - line1Width) / 2 + textWidth - 1;
    y = itemTop + iconBlock + 3 + 2 - 1;
}

// The text caret in the Tiles view: after the matched part of the name, at most the lines' width; its
// top from the icon's height (48), not the item's: the text's own top only at the default spacing
inline void PaneTilesQuickSearchCaret(int itemLeft, int itemTop, int icon48, int maxTextWidth, int fontHeight, int lines,
                                      int textWidth, int& x, int& y)
{
    if (textWidth > maxTextWidth)
        textWidth = maxTextWidth;
    const int textH = lines * fontHeight + 4;
    x = itemLeft + icon48 + 7 + textWidth;
    y = itemTop + (icon48 - textH) / 2 + 6;
}

// The text caret's x in the row (the Brief and Detailed views): after the measured text, kept
// within a Name column narrower than the name (it would spill into the next), then scrolled
inline int PaneQuickSearchCaretX(int itemLeft, int iconSize, int textWidth, const PaneQuickSearchCaretText& t,
                                 bool detailed, int nameColumnWidth, int xOffset)
{
    int x = itemLeft + 3 + iconSize + textWidth + t.offset;
    if (detailed && !t.extension && x >= nameColumnWidth)
        x = nameColumnWidth - 3;
    return x - xOffset;
}

// Where a typed character goes with "Redirect typing from panel to Command line (hold ALT for
// Quick Search)" (Configuration.QuickSearchEnterAlt, default off; the profile's "Quick Search
// Enter Alt"). On: a character typed without Ctrl or Alt, Space excepted, while no quick search
// runs, goes to the command line (OnChar's branch: CM_EDITLINE, then the character), rows or
// none; Alt+character (not Ctrl+Alt) types it into the quick search in a panel with rows
// (OnSysKeyDown's branch; the message loop then keeps it from the menu bar). Everything else,
// and everything with the option off, is the panel's as ever. 'typed' is the character (one or
// two code units; empty when the key typed none)
enum class PaneTypedKeyRoute
{
    Panel,
    CommandLine,
    QuickSearch,
};

inline PaneTypedKeyRoute PaneQuickSearchRoute(bool redirect, bool ctrl, bool alt, bool searching,
                                              const std::wstring& typed, bool hasRows)
{
    if (!redirect || ctrl || typed.empty())
        return PaneTypedKeyRoute::Panel;
    for (wchar_t c : typed)
        if (c < 0x20 || c == 0x7F)
            return PaneTypedKeyRoute::Panel;
    if (alt)
        return hasRows ? PaneTypedKeyRoute::QuickSearch : PaneTypedKeyRoute::Panel;
    if (searching || typed == L" ")
        return PaneTypedKeyRoute::Panel;
    return PaneTypedKeyRoute::CommandLine;
}
