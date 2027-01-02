// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "text/QuickSearchMask.h"

#include <functional>
#include <string>

struct PaneQuickSearchRows
{
    int count = 0;
    int dirCount = 0;
    std::function<const wchar_t*(int)> name;
    std::function<bool(int)> hasExtension;
};

struct PaneQuickSearchState
{
    std::wstring mask;
    std::wstring matched;
};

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

inline int PaneQuickSearchFindTyped(const PaneQuickSearchRows& rows, PaneQuickSearchState& state, int from, bool next,
                                    bool skip, bool wholeString, const std::wstring& text, wchar_t (*foldChar)(wchar_t))
{
    state.mask.append(text);
    const int index = PaneQuickSearchFind(rows, state, from, next, skip, wholeString, foldChar);
    if (index < 0 && !text.empty())
        state.mask.erase(state.mask.size() - text.size());
    return index;
}

inline int PaneQuickSearchType(const PaneQuickSearchRows& rows, PaneQuickSearchState& state, int caret,
                               const std::wstring& text, wchar_t (*foldChar)(wchar_t))
{
    int index = PaneQuickSearchFindTyped(rows, state, caret, true, false, false, text, foldChar);
    if (index < 0)
        index = PaneQuickSearchFindTyped(rows, state, caret, false, true, false, text, foldChar);
    return index;
}

inline bool PaneQuickSearchBackspace(const PaneQuickSearchRows& rows, PaneQuickSearchState& state, int caret,
                                     wchar_t (*foldChar)(wchar_t))
{
    if (state.mask.empty())
        return false;
    state.mask.pop_back();
    PaneQuickSearchFind(rows, state, caret, false, false, false, foldChar);
    return true;
}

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

inline bool PaneQuickSearchRight(PaneQuickSearchState& state, const wchar_t* name, bool blocked)
{
    const size_t len = state.matched.size();
    for (size_t i = 0; i < len; i++)
        if (name[i] == 0)
            return false;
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

struct PaneQuickSearchMoveInput
{
    PaneQuickSearchKey key = PaneQuickSearchKey::Down;
    bool shift = false, ctrl = false, alt = false;
    int caret = 0;
    int count = 0;
    int pageSpan = 0;
    std::function<int(int from, bool next, bool skip)> find;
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
            newIndex = found ? index : in.caret;
        }
        break;
    }
    }
    return newIndex;
}

struct PaneQuickSearchCaretText
{
    int from = 0;
    int count = 0;
    int offset = 0;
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
    if ((!isDir || sortDirsByExt) && detailed && extensionColumn && hasExt && extStart > 1 && matchedLen >= preLen)
    {
        t.from = preLen;
        t.count = matchedLen - preLen;
        t.offset = nameColumnWidth + 4 - (3 + iconSize);
        t.extension = true;
    }
    return t;
}

inline void PaneIconsQuickSearchCaret(int itemLeft, int itemTop, int itemWidth, int iconBlock, int line1Width, int textWidth,
                                      int& x, int& y)
{
    if (textWidth > line1Width)
        textWidth = line1Width;
    x = itemLeft + (itemWidth - line1Width) / 2 + textWidth - 1;
    y = itemTop + iconBlock + 3 + 2 - 1;
}

inline void PaneTilesQuickSearchCaret(int itemLeft, int itemTop, int icon48, int maxTextWidth, int fontHeight, int lines,
                                      int textWidth, int& x, int& y)
{
    if (textWidth > maxTextWidth)
        textWidth = maxTextWidth;
    const int textH = lines * fontHeight + 4;
    x = itemLeft + icon48 + 7 + textWidth;
    y = itemTop + (icon48 - textH) / 2 + 6;
}

inline int PaneQuickSearchCaretX(int itemLeft, int iconSize, int textWidth, const PaneQuickSearchCaretText& t,
                                 bool detailed, int nameColumnWidth, int xOffset)
{
    int x = itemLeft + 3 + iconSize + textWidth + t.offset;
    if (detailed && !t.extension && x >= nameColumnWidth)
        x = nameColumnWidth - 3;
    return x - xOffset;
}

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
