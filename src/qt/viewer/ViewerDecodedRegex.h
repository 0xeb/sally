// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The internal viewer's regular-expression search in decoded text, a step at a time (CViewerWindow::FindDecodedRegex):
// UTF-8 and UTF-16 lines given to the byte engine as UTF-8, a match mapped back to the file's bytes of whole
// characters. The engine is prepared by the caller: FoldEncoding::Utf8, the pattern in UTF-8, searching forward.

#include "common/ViewerSearch.h"
#include "common/ViewerTextLayout.h"
#include "common/regexp.h"
#include "common/text/DecodedRegexLine.h"
#include "common/text/RegexWordBoundary.h"

#include <algorithm>
#include <cstdint>

namespace sally::viewer
{
enum class DecodedRegexStep
{
    More, // call again
    Found,
    NotFound,
    EmptyMatch,  // the expression matches an empty string
    EngineError, // the engine's GetLastErrorText
    TextError,   // 'error': the line could not be converted
    ReadError,
};

namespace decoded_regex_detail
{
// The text as units (bytes, or UTF-16 units) for the line-end helpers, which look at the control characters only
struct Units
{
    const CodePageText& text;
    std::int64_t start, width;
    bool big;

    explicit Units(const CodePageText& t)
        : text(t), start(t.Start()), width(t.Encoding() == Sally::Unicode::BomEncoding::Utf8 ? 1 : 2),
          big(t.Encoding() == Sally::Unicode::BomEncoding::Utf16Be) {}
    unsigned Unit(std::int64_t index) const
    {
        const std::int64_t at = start + index * width;
        if (width == 1)
            return text.ByteAt(at);
        const unsigned a = text.ByteAt(at), b = text.ByteAt(at + 1);
        return big ? a << 8 | b : a | b << 8;
    }
    std::uint8_t operator()(std::int64_t index) const { return static_cast<std::uint8_t>((std::min)(Unit(index), 0xFFu)); }
    std::int64_t Count() const { return (std::max<std::int64_t>)(0, text.Size() - start) / width; }
    std::int64_t Index(std::int64_t offset) const { return (offset - start) / width; }
    std::int64_t Offset(std::int64_t index) const { return start + index * width; }
};

// The start of the character 'offset' falls into: a window's start may cut one
inline std::int64_t CharacterStart(const Units& units, std::int64_t offset)
{
    std::int64_t index = (std::max<std::int64_t>)(0, units.Index(offset));
    if (units.width == 1)
        for (int i = 0; i < 3 && index > 0 && index < units.Count() && (units.Unit(index) & 0xC0) == 0x80; i++)
            index--;
    else if (index > 0 && index < units.Count() && (units.Unit(index - 1) & 0xFC00) == 0xD800 && (units.Unit(index) & 0xFC00) == 0xDC00)
        index--;
    return units.Offset(index);
}
} // namespace decoded_regex_detail

// From 'findOffset': forward the first match starting there or later, backward the last one ending there or earlier
// (the engine never runs backwards over UTF-8). 'findOffset' moves over the lines without a match; on Found it is
// the match's far side, 'matchStart' and 'matchEnd' the match.
inline DecodedRegexStep FindDecodedRegexStep(const CodePageText& text, CRegularExpression& regexp, bool forward, bool wholeWords,
                                             std::int64_t& findOffset, std::int64_t& matchStart, std::int64_t& matchEnd, DWORD& error,
                                             std::int64_t budget = FindStepBytes)
{
    const decoded_regex_detail::Units units(text);
    const std::int64_t first = units.start, size = units.Offset(units.Count()), longest = FindLineLen / units.width;
    CodePageLayout eol = text.Layout();
    eol.eolNul = true;
    std::int64_t cursor = std::clamp(findOffset, first, (std::max)(first, size));
    std::int64_t read = 0;
    while (forward ? cursor < size : cursor > first)
    {
        std::int64_t lineBegin = 0, lineEnd = 0, after = 0; // units
        const std::int64_t at = units.Index(cursor);
        bool ended;
        if (forward)
        {
            if (!FindLineBegin(units, units.Count(), at, at - longest, eol, lineBegin, after))
                lineBegin = at;
            std::int64_t limit = (std::min)(units.Count(), lineBegin + longest);
            ended = FindNextLineEnd(units, units.Count(), lineBegin, limit, eol, lineEnd, after);
            if (!ended && limit < units.Count() && limit - at < 4)
            {
                // the window before left a character's part: go on from it, not over the same window again
                lineBegin = at;
                limit = (std::min)(units.Count(), lineBegin + longest);
                ended = FindNextLineEnd(units, units.Count(), lineBegin, limit, eol, lineEnd, after);
            }
            if (!ended)
                lineEnd = after = limit;
        }
        else
        {
            ended = FindNextLineEnd(units, units.Count(), at, at + longest, eol, lineEnd, after);
            if (!ended)
                lineEnd = at;
            if (!FindLineBegin(units, units.Count(), lineEnd, lineEnd - longest, eol, lineBegin, after))
                lineBegin = after = (std::max<std::int64_t>)(0, lineEnd - longest);
        }
        if (text.Failed())
            return DecodedRegexStep::ReadError;
        const std::int64_t end = units.Offset(lineEnd);
        std::int64_t next = units.Offset(after);
        if (lineBegin < lineEnd)
        {
            const std::int64_t begin = decoded_regex_detail::CharacterStart(units, units.Offset(lineBegin));
            Sally::Unicode::DecodedRun run;
            if (!text.DecodeRange(begin, end, ended || end >= size, run))
                return DecodedRegexStep::ReadError;
            if (forward && !ended && run.CellCount() != 0 && run.RawEnd.back() < end)
                next = run.RawEnd.back();
            sally::text::DecodedRegexLine line;
            if (!line.Build(run, error))
                return DecodedRegexStep::TextError;
            if (!regexp.SetLine(line.Text.data(), line.Text.data() + line.Text.size()))
                return DecodedRegexStep::EngineError;
            bool found = false;
            for (int from = forward ? static_cast<int>(line.StartAt(findOffset)) : 0; from <= static_cast<int>(line.Text.size());)
            {
                int length = 0;
                const int hit = regexp.SearchForward(from, length);
                if (hit == -1)
                    break;
                if (length == 0)
                    return DecodedRegexStep::EmptyMatch;
                sally::text::DecodedRegexLine::Match match;
                if (line.Map(static_cast<std::size_t>(hit), static_cast<std::size_t>(length), match) &&
                    (forward ? match.RawStart >= findOffset : match.RawEnd <= findOffset) &&
                    (!wholeWords || sally::text::HasWideWordBoundariesUtf8(line.Text, match.ByteStart, match.ByteEnd - match.ByteStart)))
                {
                    matchStart = match.RawStart;
                    matchEnd = match.RawEnd;
                    found = true;
                    if (forward)
                        break;
                }
                from = hit + 1; // overlapping candidates too; always further
            }
            if (found)
            {
                findOffset = forward ? matchEnd : matchStart;
                return DecodedRegexStep::Found;
            }
        }
        if (forward ? next <= cursor : next >= cursor)
            break;
        read += forward ? next - cursor : cursor - next;
        cursor = findOffset = next;
        if (read >= budget)
            return DecodedRegexStep::More;
    }
    return DecodedRegexStep::NotFound;
}
} // namespace sally::viewer
