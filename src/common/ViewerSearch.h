// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneColumnText.h"
#include "ViewerSelection.h"
#include "text/MaskGroup.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace sally::viewer
{
constexpr std::int64_t FindLineLen = 10000;
constexpr std::int64_t FindChunk = 64 * 1024;
constexpr std::int64_t FindStepBytes = 4 * 1024 * 1024;
constexpr int FindWaitDelayMs = 1000;
constexpr std::int64_t BigSelectionBytes = 100 * 1024 * 1024;

template <class Read>
bool FindBytesStep(Read&& read, std::int64_t size, const std::vector<std::uint8_t>& pattern, bool forward,
                   bool caseSensitive, bool wholeWords, std::int64_t& offset, std::int64_t& found,
                   std::int64_t budget = FindStepBytes)
{
    found = -1;
    const std::int64_t length = static_cast<std::int64_t>(pattern.size());
    if (length == 0 || length > size)
        return true;
    std::int64_t done = 0;
    for (;;)
    {
        std::int64_t lo, hi;
        if (forward)
        {
            lo = std::max<std::int64_t>(0, offset);
            hi = (std::min)(size - length, lo + FindChunk - 1);
            if (lo > hi)
                return true;
        }
        else
        {
            hi = (std::min)(offset, size) - length;
            if (hi < 0)
                return true;
            lo = std::max<std::int64_t>(0, hi - FindChunk + 1);
        }
        const std::int64_t from = std::max<std::int64_t>(0, lo - 1), to = (std::min)(size, hi + length + 1);
        const std::vector<std::uint8_t> bytes = read(from, to - from);
        if (static_cast<std::int64_t>(bytes.size()) < to - from)
            return true;
        const auto at = [&](std::int64_t i) { return bytes[static_cast<size_t>(i - from)]; };
        const auto matches = [&](std::int64_t s) {
            for (std::int64_t k = 0; k < length; k++)
                if (FoldByte(at(s + k), caseSensitive) != FoldByte(pattern[static_cast<size_t>(k)], caseSensitive))
                    return false;
            return !wholeWords || ((s == 0 || !WordByte(at(s - 1))) && (s + length >= size || !WordByte(at(s + length))));
        };
        if (forward)
        {
            for (std::int64_t s = lo; s <= hi; s++)
                if (matches(s))
                {
                    found = s;
                    return true;
                }
            offset = hi + 1;
        }
        else
        {
            for (std::int64_t s = hi; s >= lo; s--)
                if (matches(s))
                {
                    found = s;
                    return true;
                }
            if (lo == 0)
                return true;
            offset = lo - 1 + length;
        }
        done += hi - lo + 1;
        if (done >= budget)
            return false;
    }
}

template <class ByteAt>
bool SearchLineEndAt(const ByteAt& byteAt, std::int64_t size, std::int64_t q, const CodePageLayout& eol)
{
    const std::uint8_t c = byteAt(q);
    if (c == 0)
        return true;
    if (c == '\n')
        return eol.eolLf || (eol.eolCrlf && q > 0 && byteAt(q - 1) == '\r');
    if (c == '\r')
        return eol.eolCr && !(eol.eolCrlf && q + 1 < size && byteAt(q + 1) == '\n');
    return false;
}

template <class ByteAt>
bool FindNextLineEnd(const ByteAt& byteAt, std::int64_t size, std::int64_t seek, std::int64_t maxSeek,
                     const CodePageLayout& eol, std::int64_t& lineEnd, std::int64_t& next)
{
    maxSeek = (std::min)(maxSeek, size);
    for (std::int64_t q = std::max<std::int64_t>(0, seek); q < maxSeek; q++)
    {
        const std::uint8_t c = byteAt(q);
        if (c > '\r')
            continue;
        if (c == '\r' && eol.eolCrlf && q + 1 < size && byteAt(q + 1) == '\n')
        {
            lineEnd = q;
            next = q + 2;
            return true;
        }
        if (SearchLineEndAt(byteAt, size, q, eol))
        {
            lineEnd = q;
            next = q + 1;
            return true;
        }
    }
    return false;
}

template <class ByteAt>
bool FindLineBegin(const ByteAt& byteAt, std::int64_t size, std::int64_t seek, std::int64_t minSeek,
                   const CodePageLayout& eol, std::int64_t& lineBegin, std::int64_t& previousLineEnd)
{
    const std::int64_t low = std::max<std::int64_t>(0, minSeek);
    for (std::int64_t q = (std::min)(seek, size) - 1; q >= low; q--)
    {
        if (byteAt(q) > '\r' || !SearchLineEndAt(byteAt, size, q, eol))
            continue;
        lineBegin = q + 1;
        previousLineEnd = byteAt(q) == '\n' && eol.eolCrlf && q > 0 && byteAt(q - 1) == '\r' ? q - 1 : q;
        return true;
    }
    if (low == 0)
    {
        lineBegin = previousLineEnd = 0;
        return true;
    }
    return false;
}

enum class BigSelectionAnswer
{
    Yes,
    No,
    Cancel
};

struct BigSelectionMemory
{
    int action = 0;
    bool NeedsAsking(std::int64_t bytes) const { return bytes > BigSelectionBytes && action == 0; }
    bool Allowed(std::int64_t bytes) const { return bytes <= BigSelectionBytes || action == 1; }
    bool Answer(BigSelectionAnswer answer)
    {
        if (answer == BigSelectionAnswer::Yes)
            action = 2;
        if (answer == BigSelectionAnswer::No)
            action = 1;
        return answer == BigSelectionAnswer::No;
    }
};

inline std::int64_t HexTipOffset(std::int64_t x, int row, std::int64_t seekY, std::int64_t fileSize)
{
    int length = 0;
    HexOffsetMode(fileSize, length);
    if (!(x > 9 - 8 + length && x < 61 - 8 + length))
        return -1;
    x -= 9 - 8 + length;
    std::int64_t col = x / 13;
    const std::int64_t subCol = x % 13;
    if (subCol % 3 < 1)
        return -1;
    col = col * 4 + subCol / 3;
    const std::int64_t offset = seekY + static_cast<std::int64_t>(row) * 16 + col;
    return offset < fileSize ? offset : -1;
}

inline std::wstring HexTipText(const std::wstring& format, std::int64_t offset, std::int64_t fileSize,
                               const std::wstring& thousands)
{
    int length = 0;
    const int mode = HexOffsetMode(fileSize, length);
    const auto word = [offset](int shift) {
        wchar_t b[8];
        std::swprintf(b, 8, L"%04X", static_cast<unsigned>((static_cast<std::uint64_t>(offset) >> shift) & 0xFFFF));
        return std::wstring(b);
    };
    std::wstring hex;
    for (int group = mode - 1; group >= 0; group--)
        hex += (hex.empty() ? L"" : L" ") + word(16 * group);
    const std::wstring text = hex + L" (" + PaneGroupedNumber(static_cast<std::uint64_t>(offset), thousands) + L")";
    std::wstring out = format;
    const size_t at = out.find(L"%s");
    if (at == std::wstring::npos)
        return text;
    return out.replace(at, 2, text);
}

struct OtherFile
{
    std::wstring name;
    bool selected = false;
};

enum class OtherFileStep
{
    Next,
    Previous,
    NextSelected,
    PreviousSelected,
    First,
    Last
};

inline int OtherFileIndex(const std::vector<OtherFile>& files, const std::wstring& current, int lastIndex,
                          OtherFileStep step, const MaskGroup& masks, const MaskFolds& folds,
                          bool (*sameName)(const std::wstring&, const std::wstring&))
{
    const int count = static_cast<int>(files.size());
    const bool previous = step == OtherFileStep::Previous || step == OtherFileStep::PreviousSelected || step == OtherFileStep::Last;
    const bool selectedOnly = step == OtherFileStep::NextSelected || step == OtherFileStep::PreviousSelected;
    int index = lastIndex;
    if (step == OtherFileStep::First || step == OtherFileStep::Last)
        index = -1;
    if (index == -1)
    {
        if (step == OtherFileStep::Last)
            index = count;
        else if (step != OtherFileStep::First)
        {
            for (int i = 0; i < count; i++)
                if (sameName(files[static_cast<size_t>(i)].name, current))
                {
                    index = i;
                    break;
                }
            if (index == -1)
                return -1;
        }
    }
    else
    {
        if (index >= count || index < 0 || !sameName(files[static_cast<size_t>(index)].name, current))
            for (int i = 0; i < count; i++)
                if (sameName(files[static_cast<size_t>(i)].name, current))
                {
                    index = i;
                    break;
                }
        if (index >= count)
            index = previous ? count : count - 1;
        if (index < 0)
            index = 0;
    }
    bool selExists = false;
    if (selectedOnly)
        for (const OtherFile& f : files)
            selExists = selExists || f.selected;
    const bool preferSelected = selectedOnly && selExists;
    for (;;)
    {
        index += previous ? -1 : 1;
        if (index < 0 || index >= count)
            return -1;
        const OtherFile& f = files[static_cast<size_t>(index)];
        if ((f.selected || !preferSelected) && masks.Agree(f.name.c_str(), nullptr, folds))
            return selectedOnly && !f.selected ? -1 : index;
    }
}
}
