// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The internal viewer's selection, search and Go To, toolkit-neutral (code-page text and hex): the selection's
// cells in a painted row as CViewerWindow::Paint splits them (viewer.cpp:1079-1225, 1352-1655), the offset under
// a point (GetOffset, GetOffsetOrXAbs), the word or line a double click takes (WM_LBUTTONDBLCLK), the byte search
// of Find (CM_FINDNEXT's CSearchData loops with Whole words, viewer_interaction_scrolling.cpp:1296-1440), the
// view's move to a match (the "show the selection" block, 1478-1509) and Go To Offset's number
// (CTransferInfo::EditLine for an unsigned __int64, winlib.cpp:1110-1220).

#include "ViewerHexLayout.h"
#include "ViewerTextLayout.h"
#include "SalText.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace sally::viewer
{
// StartSelection, EndSelection (-1: none) as Paint and the commands normalize them: the lower and the higher,
// both 0 for an empty selection
struct SelectionSpan
{
    std::int64_t start = 0;
    std::int64_t end = 0;
    bool Empty() const { return start == end; }
};

inline SelectionSpan NormalizedSelection(std::int64_t startSelection, std::int64_t endSelection)
{
    SelectionSpan s;
    s.start = (std::min)(startSelection, endSelection);
    s.end = (std::max)(startSelection, endSelection);
    if (s.start == -1)
        s.start = 0;
    if (s.end == -1)
        s.end = 0;
    if (s.start == s.end)
        s.start = s.end = 0;
    return s;
}

// the cell where the byte at 'offset' of row 'index' starts: the paint's tabSpaces before it (a tab widened as
// LayoutCodePageRow widens it); an offset past the row's text gets every tab's spaces and nothing more
inline std::int64_t CodePageCellOf(const CodePageText& text, size_t index, std::int64_t offset)
{
    const CodePageRow& row = text.Rows()[index];
    if (row.decoded) // the cells that start before it
        return static_cast<std::int64_t>(std::lower_bound(row.cellStart.begin(), row.cellStart.end(), (std::min)(offset, row.end)) -
                                         row.cellStart.begin());
    const CodePageLayout& layout = text.Layout();
    const int columns = (std::max)(layout.columns, 0);
    std::int64_t cells = 0;
    for (std::int64_t i = row.begin; i < row.end && i < offset; i++)
    {
        if (text.ByteAt(i) == '\t')
        {
            const int tabSize = (std::max)(layout.tabSize, 1);
            int tab = static_cast<int>(tabSize - (cells % tabSize));
            if (layout.wrap && cells + tab - 1 >= columns)
                tab = static_cast<int>(std::max<std::int64_t>(1, columns - cells));
            cells += tab;
        }
        else
            cells++;
    }
    return cells;
}

// One code-page row's selection as the text paint splits it (viewer.cpp:1590-1655): u1 normal cells, u2
// selected, u3 normal again, all from the first column shown; 'len2' the cells drawn (none: the row is left of the
// view); 'blackEnd' the rest of the row filled with the selection's background (the selection goes on past the
// row's end). The paint compares the selection's offsets, widened by the tabs' spaces before them, with the row's
// start plus its cells
struct RowSelection
{
    std::int64_t len2 = 0;
    std::int64_t u1 = 0, u2 = 0, u3 = 0;
    bool blackEnd = false;
};

inline RowSelection CodePageRowSelection(const CodePageText& text, size_t index, std::int64_t originX, int columns,
                                         const SelectionSpan& selection)
{
    const CodePageRow& row = text.Rows()[index];
    const std::int64_t lineOffset = row.begin;
    const std::int64_t lineLen = static_cast<std::int64_t>(row.cells.size());
    // the paint's startSelDone/endSelDone: an offset at or before the row's start is not widened
    auto widened = [&](std::int64_t sel) {
        if (sel <= lineOffset)
            return sel;
        const std::int64_t within = (std::min)(sel, row.end);
        return sel + (CodePageCellOf(text, index, within) - (within - lineOffset));
    };
    const std::int64_t startSel = widened(selection.start);
    const std::int64_t endSel = widened(selection.end);
    // lineEndIsWrapped: the row ended by the wrap, not by a line end
    const bool wrapped = !row.eol && row.end < text.Size() && text.Layout().wrap;
    RowSelection r;
    if (originX < lineLen)
    {
        const std::int64_t len2 = std::min<std::int64_t>(columns + 1, lineLen - originX);
        const std::int64_t left = lineOffset + originX, right = lineOffset + originX + len2;
        r.len2 = len2;
        r.u1 = len2;
        r.blackEnd = (wrapped ? startSel < right : startSel <= right) && endSel > right;
        if (startSel <= left)
        {
            if (endSel > left)
            {
                r.u1 = 0;
                r.u2 = (std::min)(right, endSel) - left;
                r.u3 = len2 - r.u2;
            }
        }
        else if (startSel < right && endSel > startSel)
        {
            r.u1 = startSel - left;
            r.u2 = (std::min)(right, endSel) - left - r.u1;
            r.u3 = len2 - r.u2 - r.u1;
        }
    }
    else
        r.blackEnd = (wrapped ? startSel < lineOffset + lineLen : startSel <= lineOffset + lineLen) &&
                     endSel > lineOffset + lineLen;
    return r;
}

// TranslateU2T: a character column's cell (u, from the row's start) to its pair's cell in the hex columns
inline int HexPairCell(int u, bool left, int hexOffsetLength)
{
    const int i = u - (62 - 8 + hexOffsetLength);
    return left ? (10 - 8 + hexOffsetLength + i * 3 + (i / 4)) : (9 - 8 + hexOffsetLength + i * 3 + ((i - 1) / 4));
}

// One hex line's selection (viewer.cpp:1144-1225): the characters [u1, u2) and the pairs [t1, t2), cells from
// the first column shown (negative ones clipped to 0); an empty pair when nothing of the line is selected
struct HexRowSelection
{
    int u1 = 0, u2 = 0, t1 = 0, t2 = 0;
};

inline HexRowSelection HexLineSelection(std::int64_t size, std::int64_t lineOffset, std::int64_t originX,
                                        const SelectionSpan& selection)
{
    int hexOffsetLength = 0;
    HexOffsetMode(size, hexOffsetLength);
    const std::int64_t len = std::min<std::int64_t>(HexBytesPerLine, size - lineOffset);
    const int lineLen = hexOffsetLength + 2 + 16 * 3 + 4 + static_cast<int>(len);
    int u1 = lineLen, u2 = lineLen;
    if (selection.start < lineOffset + len && selection.end > lineOffset)
    {
        u1 = static_cast<int>(lineLen - len);
        if (selection.start > lineOffset)
            u1 += static_cast<int>(selection.start - lineOffset);
        if (selection.end >= lineOffset + len)
            u2 = lineLen;
        else
            u2 = static_cast<int>(lineLen - (lineOffset + len - selection.end));
    }
    int t1 = HexPairCell(u1, true, hexOffsetLength);
    int t2 = HexPairCell(u2, false, hexOffsetLength);
    if (t2 < t1)
        t2 = t1;
    const int ox = static_cast<int>(originX);
    HexRowSelection r;
    r.u1 = (std::max)(0, u1 - ox);
    r.u2 = (std::max)(0, u2 - ox);
    r.t1 = (std::max)(0, t1 - ox);
    r.t2 = (std::max)(0, t2 - ox);
    return r;
}

// GetOffset's column: the cell boundary nearest the point ('leftMost': the cell under it)
inline std::int64_t PointColumn(int x, int borderWidth, int charWidth, bool leftMost)
{
    return leftMost ? (x - borderWidth) / charWidth : (x - borderWidth + charWidth / 2) / charWidth;
}

// GetOffsetOrXAbs (vtText, code-page): the offset at absolute column 'x' of row 'index' - past the text its end,
// at or before its start its start, inside a tab the nearer side of it
inline std::int64_t CodePageOffsetAt(const CodePageText& text, size_t index, std::int64_t x)
{
    const CodePageRow& row = text.Rows()[index];
    const std::int64_t lineCharLen = static_cast<std::int64_t>(row.cells.size());
    if (x >= lineCharLen)
        return row.end;
    if (x <= 0)
        return row.begin;
    if (row.decoded) // the character under the column; inside a tab the nearer side of it
    {
        const size_t at = static_cast<size_t>(x);
        const std::int64_t byte = row.cellStart[at];
        size_t first = at, last = at;
        while (first > 0 && row.cellStart[first - 1] == byte)
            first--;
        while (last + 1 < row.cellStart.size() && row.cellStart[last + 1] == byte)
            last++;
        if (first == last || at <= first + (last - first + 1) / 2)
            return byte;
        return last + 1 < row.cellStart.size() ? row.cellStart[last + 1] : row.end;
    }
    const int tabSize = (std::max)(text.Layout().tabSize, 1);
    std::int64_t lineLen = 0;
    for (std::int64_t off = row.begin; off < row.end; off++)
    {
        if (text.ByteAt(off) == '\t')
        {
            const int tab = static_cast<int>(tabSize - (lineLen % tabSize));
            if (x >= lineLen && x <= lineLen + tab)
                return off + (x > lineLen + tab / 2 ? 1 : 0);
            lineLen += tab;
        }
        else
            lineLen++;
        if (x == lineLen)
            return off + 1;
    }
    return row.end;
}

// GetOffsetOrXAbs (vtHex): the byte at absolute column 'x' of the line at 'lineBegin' - in the pairs (x past the
// offset: which pair), else in the characters; never past the file's end. 'onHexNum': on a digit of a pair, or
// on a character
inline std::int64_t HexOffsetAt(std::int64_t size, std::int64_t lineBegin, std::int64_t x, bool* onHexNum)
{
    int hexOffsetLength = 0;
    HexOffsetMode(size, hexOffsetLength);
    std::int64_t found = 0;
    if (x < 62 - 8 + hexOffsetLength)
    {
        if (onHexNum != nullptr)
            *onHexNum = (x > 9 - 8 + hexOffsetLength && x < 61 - 8 + hexOffsetLength) &&
                        ((((x - (9 - 8 + hexOffsetLength)) % 13) % 3) >= 1);
        if (x > 10 - 8 + hexOffsetLength)
            x = ((x - (9 - 8 + hexOffsetLength)) - (x - (9 - 8 + hexOffsetLength)) / 13) / 3;
        else
            x = 0;
        found = lineBegin + x;
    }
    else
    {
        if (onHexNum != nullptr)
            *onHexNum = true;
        if (x > 62 + 16 - 8 + hexOffsetLength)
            x = 62 + 16 - 8 + hexOffsetLength;
        found = lineBegin + (x - (62 - 8 + hexOffsetLength));
    }
    return (std::min)(found, size);
}

// a word's byte for a double click and Whole words (IsCharAlphaNumeric, '_'): ASCII letters and digits (on Linux
// a byte of 128 or more is no character of the code page, rule/view-files/linux)
inline bool WordByte(std::uint8_t c)
{
    return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// a word's character for a double click in decoded text: every alphabet's letters and digits, '_', and the characters
// outside the basic plane
inline bool DecodedWordCharacter(std::uint32_t scalar)
{
    return scalar == '_' || scalar > 0xFFFF || SalIsCharAlphaNumeric(static_cast<wchar_t>(scalar)) != FALSE;
}

// The text's bytes as the searches read them: through its buffer, a byte at a time
struct TextBytes
{
    const CodePageText& text;
    size_t size() const { return static_cast<size_t>(text.Size()); }
    std::uint8_t operator[](size_t i) const { return text.ByteAt(static_cast<std::int64_t>(i)); }
};

// WM_LBUTTONDBLCLK: the word around 'offset' (letters, digits, '_'), or with 'wholeLine' its line with the
// enabled line end that closes it
template <class Bytes>
SelectionSpan WordOrLineAt(const Bytes& bytes, std::int64_t offset, bool wholeLine, const CodePageLayout& layout)
{
    const std::int64_t size = static_cast<std::int64_t>(bytes.size());
    SelectionSpan s;
    // back: the byte before the word, or the line end before the line
    std::int64_t i = offset - 1;
    if (!wholeLine)
        while (i >= 0 && WordByte(bytes[static_cast<size_t>(i)]))
            i--;
    else
        for (; i >= 0; i--)
        {
            const std::uint8_t c = bytes[static_cast<size_t>(i)];
            if ((layout.eolCr && c == '\r') || (c == '\n' && layout.eolLf) || (layout.eolNul && c == 0))
                break;
            if (c == '\n' && layout.eolCrlf && i > 0 && bytes[static_cast<size_t>(i - 1)] == '\r')
                break;
        }
    s.start = i + 1;
    // forward: the word's end, or past the line end
    std::int64_t j = offset;
    if (!wholeLine)
        while (j < size && WordByte(bytes[static_cast<size_t>(j)]))
            j++;
    else
    {
        for (; j < size; j++)
        {
            const std::uint8_t c = bytes[static_cast<size_t>(j)];
            if (layout.eolLf && c == '\n')
            {
                j++;
                break;
            }
            if (c == '\r')
            {
                if (layout.eolCrlf && j + 1 < size && bytes[static_cast<size_t>(j + 1)] == '\n')
                {
                    j += 2;
                    break;
                }
                if (layout.eolCr)
                {
                    j++;
                    break;
                }
            }
            if (layout.eolNul && c == 0)
            {
                j++;
                break;
            }
        }
    }
    s.end = (std::min)(j, size);
    return s;
}

// CSearchData's comparison: byte for byte, or without case (the code page's lower case: ASCII here)
inline std::uint8_t FoldByte(std::uint8_t c, bool caseSensitive)
{
    return !caseSensitive && c >= 'A' && c <= 'Z' ? static_cast<std::uint8_t>(c - 'A' + 'a') : c;
}

template <class Bytes>
bool MatchesAt(const Bytes& bytes, std::int64_t at, const std::vector<std::uint8_t>& pattern, bool caseSensitive)
{
    for (size_t k = 0; k < pattern.size(); k++)
        if (FoldByte(bytes[static_cast<size_t>(at) + k], caseSensitive) != FoldByte(pattern[k], caseSensitive))
            return false;
    return true;
}

// Whole words: neither byte around the match a letter, a digit or '_'
template <class Bytes>
bool WholeWordAt(const Bytes& bytes, std::int64_t at, std::int64_t length)
{
    const std::int64_t size = static_cast<std::int64_t>(bytes.size());
    if (at > 0 && WordByte(bytes[static_cast<size_t>(at - 1)]))
        return false;
    return !(at + length < size && WordByte(bytes[static_cast<size_t>(at + length)]));
}

// The byte search of Find Next and Find Previous from FindOffset: forward the first match starting at or after
// it, backward the last one ending at or before it; Whole words passes over the matches it refuses. -1: none
template <class Bytes>
std::int64_t FindBytes(const Bytes& bytes, const std::vector<std::uint8_t>& pattern, std::int64_t findOffset, bool forward,
                       bool caseSensitive, bool wholeWords)
{
    const std::int64_t size = static_cast<std::int64_t>(bytes.size());
    const std::int64_t length = static_cast<std::int64_t>(pattern.size());
    if (length == 0 || length > size)
        return -1;
    if (forward)
    {
        for (std::int64_t at = std::max<std::int64_t>(0, findOffset); at + length <= size; at++)
            if (MatchesAt(bytes, at, pattern, caseSensitive) && (!wholeWords || WholeWordAt(bytes, at, length)))
                return at;
        return -1;
    }
    for (std::int64_t at = (std::min)(findOffset, size) - length; at >= 0; at--)
        if (MatchesAt(bytes, at, pattern, caseSensitive) && (!wholeWords || WholeWordAt(bytes, at, length)))
            return at;
    return -1;
}

// "Show the selection": a match outside the page (its start above SeekY, or its end past SeekY + ViewSize) puts
// the row holding its start on top with up to three rows above it - at most (Height / CharHeight - 1) / 2 - never
// past the last page. 'rowStarts' the starts of the rows (text) or the 16-byte lines (hex)
inline std::int64_t MatchSeekY(const std::vector<std::int64_t>& rowStarts, std::int64_t matchStart, int pageRows,
                               std::int64_t maxSeekY)
{
    const auto it = std::upper_bound(rowStarts.begin(), rowStarts.end(), matchStart);
    const std::int64_t row = std::max<std::int64_t>(0, static_cast<std::int64_t>(it - rowStarts.begin()) - 1);
    const std::int64_t above = std::min<std::int64_t>(3, (pageRows - 1) / 2);
    const std::int64_t top = std::max<std::int64_t>(0, row - std::max<std::int64_t>(0, above));
    return rowStarts.empty() ? 0 : (std::min)(rowStarts[static_cast<size_t>(top)], maxSeekY);
}

// Shift+Left/Right/Home/End/Up/Down (CM_EXTSEL_LEFT ... CM_EXTSEL_DOWN, viewer_interaction_scrolling.cpp:2132-2508):
// the end of a selection moved in text mode, row by row as the paint lays them out. The row holding the end is
// looked for among the fully visible rows (a forward block ending where a wrapped row ends belongs to that row);
// when it is not among them the view first moves to it (the end on the last row, or on the first going back),
// the first column. Left and Right step a character, to the previous row's end or the next row's start past the
// row's edge (a wrap's shared offset stepped over by one); Home and End go to the row's start and end; Up and Down
// keep the column where they began (EndSelectionPrefX). A row outside the fully visible ones scrolls the view a
// row; then EnsureXVisibleInView puts the end in the columns. False: nothing to do (no selection, the file's
// start or end)
enum class SelectKey
{
    Left, Right, Home, End, Up, Down
};

inline bool ExtendSelection(const CodePageText& text, CodePageView& view, int fullRows, int columns, std::int64_t start,
                            std::int64_t& end, std::int64_t& prefX, SelectKey key)
{
    if (start == end)
        return false;
    if (key != SelectKey::Up && key != SelectKey::Down)
        prefX = -1;
    const bool wrap = text.Layout().wrap;
    fullRows = (std::max)(fullRows, 1);
    int top = -1, at = -1;
    for (int attempt = 0; attempt < 2 && at < 0; attempt++)
    {
        top = text.RowAt(view.seekY);
        const std::vector<CodePageRow>& rows = text.Rows();
        const bool wrapBeforeFirst = top > 0 && !rows[static_cast<size_t>(top - 1)].eol && wrap;
        for (int i = top; top >= 0 && i < top + fullRows && i < static_cast<int>(rows.size()); i++)
        {
            const CodePageRow& r = rows[static_cast<size_t>(i)];
            const bool last = i + 1 == static_cast<int>(rows.size());
            const bool afterBegin = end > r.begin || (end == r.begin && (i > top || !wrap || start > end || !wrapBeforeFirst));
            const bool beforeNext = end < r.next || (wrap && start < end && end == r.end) || (last && end <= r.next);
            if (afterBegin && beforeNext)
            {
                at = i;
                break;
            }
        }
        if (at < 0 && attempt == 0)
        {
            view.seekY = text.SeekBefore(end, end > view.seekY ? fullRows : 1);
            view.originX = 0;
        }
    }
    if (at < 0)
        return false;
    const std::vector<CodePageRow>& rows = text.Rows();
    auto stepBack = [&](const CodePageRow& r, std::int64_t o) {
        if (!r.decoded)
            return o - 1;
        std::int64_t prev = r.begin;
        for (const std::int64_t c : r.cellStart)
            if (c < o)
                prev = c;
        return prev;
    };
    auto stepForward = [&](const CodePageRow& r, std::int64_t o) {
        if (!r.decoded)
            return o + 1;
        for (const std::int64_t c : r.cellStart)
            if (c > o)
                return c;
        return r.end;
    };
    const CodePageRow& r = rows[static_cast<size_t>(at)];
    int row = at;
    switch (key)
    {
    case SelectKey::Left:
    case SelectKey::Home:
        if (key == SelectKey::Home || end > r.begin)
            end = key == SelectKey::Home ? r.begin : stepBack(r, end);
        else if (at > 0)
        {
            std::int64_t newEnd = rows[static_cast<size_t>(at - 1)].end;
            if (wrap && newEnd == end && newEnd > 0)
                newEnd--; // a wrap's shared offset: one character back on the upper row
            end = newEnd;
            row = at - 1;
        }
        else
            return false;
        break;
    case SelectKey::Right:
    case SelectKey::End:
        if (key == SelectKey::End || end < r.end)
            end = key == SelectKey::End ? r.end : stepForward(r, end);
        else if (at + 1 < static_cast<int>(rows.size()))
        {
            const CodePageRow& next = rows[static_cast<size_t>(at + 1)];
            std::int64_t newEnd = next.begin;
            if (wrap && newEnd == end && newEnd < next.end)
                newEnd++;
            end = newEnd;
            row = at + 1;
        }
        else
            return false;
        break;
    case SelectKey::Up:
    case SelectKey::Down:
    {
        if (prefX == -1)
            prefX = CodePageCellOf(text, static_cast<size_t>(at), end);
        const int target = key == SelectKey::Up ? at - 1 : at + 1;
        if (target < 0 || target >= static_cast<int>(rows.size()))
            return false;
        end = CodePageOffsetAt(text, static_cast<size_t>(target), prefX);
        row = target;
        break;
    }
    }
    const std::int64_t curX = CodePageCellOf(text, static_cast<size_t>(row), end);
    if (row < top) // a row above the view: it scrolls down a row (ScrollViewLineUp)
        view.seekY = rows[static_cast<size_t>(row)].begin;
    else if (row >= top + fullRows) // a row below the fully visible ones: the view scrolls up a row
        view.LineDown(text, fullRows + 1);
    // EnsureXVisibleInView (showPrevChar for a forward block; MAKEVIS_LEFTRIGHT a sixth of the columns)
    std::int64_t x = curX;
    if (x > 0 && end > start)
        x--;
    const std::int64_t margin = (std::max)(0, columns / 6);
    if (x >= view.originX + columns)
    {
        const std::int64_t longest = CodePageView::MaxVisibleLineLen(text, view.seekY, fullRows + 1);
        const std::int64_t maxOriginX = longest > columns ? longest - columns : 0;
        if (maxOriginX > view.originX)
            view.originX = (std::min)(x - columns + margin, maxOriginX);
    }
    if (x >= 0 && x < view.originX)
        view.originX = x > margin ? x - margin : 0;
    return true;
}

// CTransferInfo::EditLine (unsigned __int64): the text as Go To Offset's edit shows a number (upper-case hex or
// decimal), and the number it reads - digits only (hex digits too in hex), a leading '+' allowed, an overflow the
// largest value; false for anything else (the value then 0)
inline std::wstring FormatOffsetText(std::uint64_t value, bool hex)
{
    if (value == 0)
        return L"0";
    std::wstring out;
    const unsigned base = hex ? 16 : 10;
    for (; value != 0; value /= base)
        out.insert(out.begin(), L"0123456789ABCDEF"[value % base]);
    return out;
}

inline bool ParseOffsetText(const std::wstring& text, bool hex, std::uint64_t& value, bool* overflow = nullptr)
{
    value = 0;
    size_t i = 0;
    if (i < text.size() && text[i] == L'+')
        i++;
    std::uint64_t num = 0;
    bool over = false;
    for (; i < text.size(); i++)
    {
        wchar_t c = text[i];
        if (c >= L'a' && c <= L'z')
            c = static_cast<wchar_t>(c - L'a' + L'A');
        const bool digit = c >= L'0' && c <= L'9';
        if (!digit && (!hex || c < L'A' || c > L'F'))
            return false;
        if ((hex && num > 0x0fffffffffffffffull) || (!hex && num > 1844674407370955161ull) ||
            (!hex && num == 1844674407370955161ull && c > L'5'))
            over = true;
        else
            num = num * (hex ? 16 : 10) + static_cast<std::uint64_t>(digit ? c - L'0' : 10 + c - L'A');
    }
    value = over ? ~0ull : num;
    if (overflow != nullptr)
        *overflow = over;
    return true;
}
} // namespace sally::viewer
