// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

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
constexpr std::int64_t TextMaxLineLen = 10000;
constexpr std::int64_t RecognizeFileTypeBufferLen = 10000;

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

inline std::string HexRow(const CodePageText& text, std::int64_t offset)
{
    return HexRowAt([&text](std::int64_t i) { return text.ByteAt(i); }, text.Size(), offset);
}

inline std::int64_t HexRowCells(std::int64_t fileSize)
{
    int length = 0;
    HexOffsetMode(fileSize, length);
    return 62 + 16 - 8 + length;
}

struct HexView
{
    std::int64_t seekY = 0;
    std::int64_t originX = 0;

    static std::int64_t MaxSeekY(std::int64_t size, int pageRows)
    {
        return std::max<std::int64_t>(0, std::max<std::int64_t>(0, size - 1) / 16 + 1 - (std::max)(1, pageRows)) * 16;
    }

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
        seekY = (std::min)(max, seekY + 16);
        return true;
    }

    bool LineUp()
    {
        if (seekY <= 0)
            return false;
        seekY = std::max<std::int64_t>(0, seekY - 16);
        return true;
    }

    bool PageDown(std::int64_t size, int paintedRows)
    {
        const std::int64_t max = MaxSeekY(size, CodePageView::FullRows(paintedRows));
        if (seekY >= max)
            return false;
        const std::int64_t step = std::max<std::int64_t>(0, ViewSize(size, seekY, paintedRows) - 16);
        seekY = (std::min)(max, seekY + (step == 0 ? 16 : step));
        return true;
    }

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

inline bool BackwardMeetsLongLine(const CodePageText& text, std::int64_t seek, int rows)
{
    if (text.Size() <= text.Start())
        return false;
    int left = (std::max)(rows, 1);
    if (text.Decoded())
    {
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
        const std::int64_t first = text.LineStart(from);
        if (from - first > TextMaxLineLen)
            return true;
        left -= std::max<int>(1, static_cast<int>(text.LineRows(first, from).size()));
        if (first <= text.Start() || text.Failed())
            break;
        std::int64_t end = first - 1;
        if (!text.Decoded() && text.ByteAt(end) == '\n' && text.Layout().eolCrlf && end > 0 && text.ByteAt(end - 1) == '\r')
            end--;
        from = end;
    }
    return false;
}

inline bool ForwardMeetsLongLine(const CodePageText& text, std::int64_t seekY, int paintedRows)
{
    if (text.Layout().wrap)
        return false;
    const int top = text.RowAt(seekY);
    for (int i = (std::max)(top, 0), n = 0; top >= 0 && i < static_cast<int>(text.Rows().size()) && n < paintedRows; i++, n++)
        if (text.Rows()[static_cast<size_t>(i)].end - text.Rows()[static_cast<size_t>(i)].begin > TextMaxLineLen)
            return true;
    return false;
}
}
