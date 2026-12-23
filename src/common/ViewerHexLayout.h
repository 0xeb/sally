// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The internal viewer's hex mode and its choice of mode, toolkit-neutral: the hex row as CViewerWindow::Paint
// (vtHex) prints it (GetHexOffsetMode, PrintHexOffset, the pairs, the characters), the hex view's moves
// (ZeroLineSize, HeightChanged, CM_PAGEUP/CM_PAGEDOWN, GetMaxVisibleLineLen), the new top after a switch of
// mode (FindNewSeekY, FindBegin), RecognizeFileType's text-or-binary check and Auto-Select's mode, and where a
// line too long for text mode is met (FindPreviousEOL's check, the forward paint's).

#include "ViewerTextLayout.h"
#include "text/EncodingDetector.h"
#include "text/MaskGroup.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace sally::viewer
{
constexpr int HexBytesPerLine = 16;
constexpr std::int64_t TextMaxLineLen = 10000;             // TEXT_MAX_LINE_LEN
constexpr std::int64_t RecognizeFileTypeBufferLen = 10000; // RECOGNIZE_FILE_TYPE_BUFFER_LEN

// GetHexOffsetMode: the offset's form by the file's largest offset (size - 1): 1 "XXXX", 2 "XXXX XXXX",
// 3 three groups, 4 four; 'length' its characters (4, 9, 14, 19)
inline int HexOffsetMode(std::int64_t fileSize, int& length)
{
    const std::uint64_t largest = fileSize <= 0 ? 0 : static_cast<std::uint64_t>(fileSize) - 1;
    if (largest <= 0xFFFFull)
        return length = 4, 1;
    if (largest <= 0xFFFFFFFFull)
        return length = 9, 2;
    if (largest <= 0xFFFFFFFFFFFFull)
        return length = 14, 3;
    return length = 19, 4;
}

// PrintHexOffset
inline std::string HexOffset(std::uint64_t offset, int mode)
{
    std::string out;
    char group[8];
    for (int g = mode - 1; g >= 0; g--)
    {
        std::snprintf(group, sizeof(group), "%04X", static_cast<unsigned>((offset >> (16 * g)) & 0xFFFF));
        if (!out.empty())
            out.push_back(' ');
        out += group;
    }
    return out;
}

// The hex line at 'offset' as Paint prints it: the offset, ": ", 16 pairs (a byte past the file's end as
// spaces, so a short last line keeps the columns), an extra space after every fourth, then the bytes themselves
// (each a cell through the font's mapping); empty past the file's end
template <class ByteAt>
std::string HexRowAt(const ByteAt& data, std::int64_t size, std::int64_t offset)
{
    if (offset < 0 || offset >= size)
        return {};
    int length = 0;
    const int mode = HexOffsetMode(size, length);
    const int len = static_cast<int>(std::min<std::int64_t>(HexBytesPerLine, size - offset));
    std::string row = HexOffset(static_cast<std::uint64_t>(offset), mode);
    row += ": ";
    char pair[8];
    for (int j = 0; j < HexBytesPerLine; j++)
    {
        if (j < len)
        {
            std::snprintf(pair, sizeof(pair), "%02X ", static_cast<unsigned>(data(offset + j)));
            row += pair;
        }
        else
            row += "   ";
        if (j % 4 == 3)
            row.push_back(' ');
    }
    for (int j = 0; j < len; j++)
        row.push_back(static_cast<char>(data(offset + j)));
    return row;
}

inline std::string HexRow(const std::uint8_t* data, std::int64_t size, std::int64_t offset)
{
    return HexRowAt([data](std::int64_t i) { return data[i]; }, size, offset);
}

// the line at 'offset' through the text's buffer
inline std::string HexRow(const CodePageText& text, std::int64_t offset)
{
    return HexRowAt([&text](std::int64_t i) { return text.ByteAt(i); }, text.Size(), offset);
}

// GetMaxVisibleLineLen (vtHex): every hex row's cells
inline std::int64_t HexRowCells(std::int64_t fileSize)
{
    int length = 0;
    HexOffsetMode(fileSize, length);
    return 62 + 16 - 8 + length;
}

// The hex view's top (SeekY, a multiple of 16) and first column, and the keys' commands on them
struct HexView
{
    std::int64_t seekY = 0;
    std::int64_t originX = 0;

    // HeightChanged (vtHex): 'pageRows' Height / CharHeight, the fully visible lines
    static std::int64_t MaxSeekY(std::int64_t size, int pageRows)
    {
        return std::max<std::int64_t>(0, std::max<std::int64_t>(0, size - 1) / 16 + 1 - (std::max)(1, pageRows)) * 16;
    }

    // Paint's ViewSize: the bytes of the fully visible lines ('paintedRows' - 1 of them), up to the file's end
    static std::int64_t ViewSize(std::int64_t size, std::int64_t seekY, int paintedRows)
    {
        std::int64_t bytes = 0;
        for (int i = 0; i + 1 < paintedRows; i++)
        {
            const std::int64_t at = seekY + 16 * static_cast<std::int64_t>(i);
            if (at >= size)
                break;
            bytes += std::min<std::int64_t>(16, size - at);
        }
        return bytes;
    }

    bool LineDown(std::int64_t size, int paintedRows)
    {
        const std::int64_t max = MaxSeekY(size, CodePageView::FullRows(paintedRows));
        if (seekY >= max)
            return false;
        seekY = (std::min)(max, seekY + 16); // FirstLineSize
        return true;
    }

    bool LineUp()
    {
        if (seekY <= 0)
            return false;
        seekY = std::max<std::int64_t>(0, seekY - 16); // ZeroLineSize
        return true;
    }

    // CM_PAGEDOWN: by the fully visible lines less the last (LastLineSize 16); none: a line
    bool PageDown(std::int64_t size, int paintedRows)
    {
        const std::int64_t max = MaxSeekY(size, CodePageView::FullRows(paintedRows));
        if (seekY >= max)
            return false;
        const std::int64_t step = std::max<std::int64_t>(0, ViewSize(size, seekY, paintedRows) - 16);
        seekY = (std::min)(max, seekY + (step == 0 ? 16 : step));
        return true;
    }

    // CM_PAGEUP (vtHex): ViewSize - LastLineSize rounded up to whole lines, at least one
    bool PageUp(std::int64_t size, int paintedRows)
    {
        if (seekY <= 0)
            return false;
        std::int64_t len = ViewSize(size, seekY, paintedRows) - 16;
        if (len % 16 != 0)
            len += 16 - (len % 16);
        seekY = std::max<std::int64_t>(0, seekY - std::max<std::int64_t>(16, len));
        return true;
    }

    bool Begin()
    {
        if (seekY == 0 && originX == 0)
            return false;
        seekY = originX = 0;
        return true;
    }

    bool End(std::int64_t size, int paintedRows)
    {
        const std::int64_t max = MaxSeekY(size, CodePageView::FullRows(paintedRows));
        if (seekY == max && originX == 0)
            return false;
        seekY = max;
        originX = 0;
        return true;
    }

    bool Left(int columns, bool fast)
    {
        if (originX <= 0)
            return false;
        originX = std::max<std::int64_t>(0, originX - (fast ? (std::max)(1, columns / 6) : 1));
        return true;
    }

    // GetMaxOriginX: until the row's end is at the window's right edge
    bool Right(std::int64_t size, int columns, bool fast)
    {
        const std::int64_t cells = HexRowCells(size);
        const std::int64_t maxOriginX = cells > columns ? cells - columns : 0;
        if (originX >= maxOriginX)
            return false;
        originX = (std::min)(maxOriginX, originX + (fast ? (std::max)(1, columns / 6) : 1));
        return true;
    }
};

// ChangeType's FindNewSeekY: the old top in the new mode - at or past its last page the last page, 0 the start,
// else FindBegin: the 16-byte line holding it (hex), the row holding it (text)
inline std::int64_t NewHexSeekY(std::int64_t oldSeekY, std::int64_t size, int paintedRows)
{
    const std::int64_t max = HexView::MaxSeekY(size, CodePageView::FullRows(paintedRows));
    if (oldSeekY >= max)
        return max;
    return oldSeekY <= 0 ? 0 : oldSeekY - (oldSeekY % 16);
}

inline std::int64_t NewTextSeekY(std::int64_t oldSeekY, const CodePageText& text, int paintedRows)
{
    const std::int64_t max = text.MaxSeekY(CodePageView::FullRows(paintedRows));
    if (oldSeekY >= max)
        return max;
    return oldSeekY <= 0 ? 0 : text.SeekBefore(oldSeekY, 1);
}

// CCodeTables::RecognizeFileType (forceText FALSE), whether the bytes are text: empty, or valid UTF-8 with a
// multi-byte sequence; else binary once more than one in 200 is a disallowed control character (below 0x20
// other than NUL, BEL, BS, TAB, LF, VT, FF, CR, 0x04, 0x1A) or more than ten NULs come in a row. The code-page
// tables it also scores leave control characters as they are, so they do not change the answer.
inline bool RecognizeText(const std::uint8_t* data, std::size_t size)
{
    if (size == 0)
        return true;
    bool multiByte = false;
    if (sally::text::ValidateUtf8(data, size, true, &multiByte) && multiByte)
        return true;
    const std::size_t minBinar = size / 200;
    std::size_t binar = 0;
    int nulls = 0;
    for (std::size_t i = 0; i < size; i++)
    {
        const std::uint8_t c = data[i];
        if (c < ' ' && c != 0 && c != '\a' && c != '\b' && c != '\r' && c != '\f' && c != '\n' && c != '\t' &&
            c != '\v' && c != 0x1A && c != 0x04)
        {
            if (++binar > minBinar)
                return false;
        }
        if (c == 0)
        {
            if (++nulls > 10)
                return false;
        }
        else
            nulls = 0;
    }
    return true;
}

// FileChanged's choice of the mode on opening under Auto-Select (DefViewMode 0): "Force Text mode for files",
// then "Force Hex mode for files", then the first 10000 bytes; 'quiet' whether a long line met while the file is
// opened may switch to hex without asking (CanSwitchQuietlyToHex: not when text is forced)
struct ModeChoice
{
    bool hex = false;
    bool quiet = true;
};

inline ModeChoice ChooseViewMode(const std::wstring& name, const MaskFolds& folds, const std::uint8_t* data, std::int64_t size,
                                 const std::wstring& textMasks = L"*.txt;*.602;*.xml", const std::wstring& hexMasks = L"")
{
    auto agrees = [&](const std::wstring& masks) {
        MaskGroup group;
        int error = 0;
        return !masks.empty() && group.Prepare(masks, false, error) && group.Agree(name.c_str(), nullptr, folds);
    };
    ModeChoice choice;
    if (agrees(textMasks))
    {
        choice.quiet = false;
        return choice;
    }
    if (agrees(hexMasks))
    {
        choice.hex = true;
        return choice;
    }
    choice.hex = !RecognizeText(data, static_cast<std::size_t>((std::min)(size, RecognizeFileTypeBufferLen)));
    return choice;
}

// Where the text's lines are too long for text mode (more than TEXT_MAX_LINE_LEN bytes):
// - backwards, FindSeekBefore(seek, rows) as FindPreviousEOL scans: from 'seek' back to the start of its line,
//   then from each line's end to the start of the line before, 'rows' rows in all; a scan that passes more than
//   10000 bytes of one line meets it
inline bool BackwardMeetsLongLine(const CodePageText& text, std::int64_t seek, int rows)
{
    if (text.Size() <= text.Start())
        return false;
    int left = (std::max)(rows, 1);
    if (text.Decoded())
    {
        // decoded text: a line end is a character of its own (a CR LF's LF is no place to start from), so the
        // lines are walked by their starts (FindPreviousDecodedEOL)
        std::int64_t lineStart = text.LineStart(seek);
        if (seek - lineStart > TextMaxLineLen)
            return true;
        left -= std::max<int>(1, static_cast<int>(text.LineRows(lineStart, seek).size()));
        while (left > 0 && lineStart > text.Start() && !text.Failed())
        {
            const std::int64_t previous = text.PreviousLineStart(lineStart);
            if (lineStart - previous > TextMaxLineLen)
                return true;
            left -= std::max<int>(1, static_cast<int>(text.LineRows(previous).size()));
            lineStart = previous;
        }
        return false;
    }
    std::int64_t from = seek;
    while (left > 0)
    {
        const std::int64_t first = text.LineStart(from); // the scan back to the line end before 'from'
        if (from - first > TextMaxLineLen)
            return true;
        left -= std::max<int>(1, static_cast<int>(text.LineRows(first, from).size()));
        if (first <= text.Start() || text.Failed())
            break;
        std::int64_t end = first - 1; // the line end before it: its CR LF's CR, or its single byte
        if (!text.Decoded() && text.ByteAt(end) == '\n' && text.Layout().eolCrlf && end > 0 && text.ByteAt(end - 1) == '\r')
            end--;
        from = end;
    }
    return false;
}

// - forwards, the paint's check: an unwrapped row (a whole line) of more than 10000 bytes among the rows painted
inline bool ForwardMeetsLongLine(const CodePageText& text, std::int64_t seekY, int paintedRows)
{
    if (text.Layout().wrap)
        return false; // a wrapped row ends at the window's width
    const int top = text.RowAt(seekY);
    for (int i = (std::max)(top, 0), n = 0; top >= 0 && i < static_cast<int>(text.Rows().size()) && n < paintedRows; i++, n++)
        if (text.Rows()[static_cast<size_t>(i)].end - text.Rows()[static_cast<size_t>(i)].begin > TextMaxLineLen)
            return true;
    return false;
}
} // namespace sally::viewer
