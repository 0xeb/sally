// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The internal viewer's code-page text, toolkit-neutral: how CViewerWindow::Paint (vtText, not decoded) cuts
// the bytes into rows - the enabled line ends, tabs expanded to the tab size, rows wrapped at the window's
// columns - and how the view moves over those rows (FindSeekBefore, MaxSeekY, the line and page commands).
// The bytes come through native's sliding buffer (ViewerFileBuffer.h); decoded UTF-8 and UTF-16 text is laid out
// by native's TextEngine (viewer_text_core.h).

#include "ViewerFileBuffer.h"
#include "common/unicode/ViewerBomText.h"
#include "viewer_text_core.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sally::viewer
{
struct CodePageLayout
{
    bool eolCrlf = true; // Configuration.EOL_CRLF, EOL_CR, EOL_LF, EOL_NULL: every line end on by default
    bool eolCr = true;
    bool eolLf = true;
    bool eolNul = true;
    int tabSize = 8;  // Configuration.TabSize
    bool wrap = true; // WrapText
    int columns = 0;  // (Width - BORDER_WIDTH) / CharWidth: the row's width when wrapped
};

// One displayed row: its cells (a byte each, a tab expanded to spaces), where it starts, where its text ends
// (before a line end), where the next row starts, and whether a line end closed it
struct CodePageRow
{
    std::int64_t begin = 0;
    std::int64_t end = 0;
    std::int64_t next = 0;
    std::string cells; // code-page text: a byte a cell; decoded text: as many spaces as it has cells
    bool eol = false;
    bool decoded = false;             // decoded text: 'wide' holds the cells' characters
    std::wstring wide;                // the characters (a tab's spaces included)
    std::vector<std::int64_t> cellStart; // each cell's first byte (a tab's cells share its byte)
};

// The row starting at 'offset' (the text paint's inner loop, viewer.cpp:1338-1475): a CR LF, CR, LF or NUL
// that is enabled ends it and is part of it; a tab moves to the next tab stop (cut at the edge when wrapped);
// a wrapped row ends after 'columns' cells, the byte that does not fit starting the next row
template <class ByteAt>
CodePageRow LayoutCodePageRowAt(const ByteAt& data, std::int64_t size, std::int64_t offset, const CodePageLayout& layout)
{
    CodePageRow row;
    row.begin = offset;
    std::int64_t i = offset;
    std::int64_t lineLen = 0;
    int eolSize = 0;
    const int columns = (std::max)(layout.columns, 0);
    while (i < size)
    {
        const std::uint8_t c = data(i);
        if (c == '\r' && i + 1 < size && data(i + 1) == '\n' && layout.eolCrlf)
        {
            eolSize = 2;
            break;
        }
        if (c == '\r' && layout.eolCr)
        {
            eolSize = 1;
            break;
        }
        if ((c == '\n' && layout.eolLf) || (c == 0 && layout.eolNul))
        {
            eolSize = 1;
            break;
        }
        if (c == '\t')
        {
            const int tabSize = (std::max)(layout.tabSize, 1);
            int tab = static_cast<int>(tabSize - (lineLen % tabSize));
            if (layout.wrap && lineLen + tab - 1 >= columns)
                tab = static_cast<int>(std::max<std::int64_t>(1, columns - lineLen)); // at most to the edge, at least 1
            row.cells.append(static_cast<size_t>(tab), ' ');
            lineLen += tab;
        }
        else
        {
            row.cells.push_back(static_cast<char>(c));
            lineLen++;
        }
        i++;
        if (layout.wrap && lineLen >= columns && i < size)
        {
            // the next byte: a line end still closes this row, anything else starts the next one
            const std::uint8_t n = data(i);
            const bool lineEnd = (n == '\r' && ((i + 1 < size && data(i + 1) == '\n' && layout.eolCrlf) || layout.eolCr)) ||
                                 (n == '\n' && layout.eolLf) || (n == 0 && layout.eolNul);
            if (!lineEnd)
                break;
        }
    }
    row.end = i;
    row.eol = eolSize != 0;
    row.next = i + eolSize;
    return row;
}

inline CodePageRow LayoutCodePageRow(const std::uint8_t* data, std::int64_t size, std::int64_t offset,
                                     const CodePageLayout& layout)
{
    return LayoutCodePageRowAt([data](std::int64_t i) { return data[i]; }, size, offset, layout);
}

// The text's rows and the view's moves over them. The bytes come through the sliding buffer
// (ViewerFileBuffer.h), never read whole: the rows are laid out in a window around the place asked for - from the
// start of a line some rows above it (FindPreviousEOL's scan back to the line ends) to some rows below it - and
// laid out again when a place outside it is asked for. A window of 0 rows lays out the whole text at once
// (Set). Decoded text (UTF-8, UTF-16: rule/view-files/encoding) is laid out by native's TextEngine
// (viewer_text_core.h): a row's cells are then characters, each with the bytes it came from.
class CodePageText
{
public:
    CodePageText() : own_(std::make_unique<Own>()) {}
    CodePageText(CodePageText&&) = default;
    CodePageText& operator=(CodePageText&&) = default;

    // bytes held in memory, laid out whole
    void Set(std::vector<std::uint8_t> bytes, const CodePageLayout& layout)
    {
        own_->reader.Bytes() = std::move(bytes);
        own_->buffer.Attach(&own_->reader, static_cast<std::int64_t>(own_->reader.Bytes().size()));
        buffer_ = &own_->buffer;
        windowRows_ = 0;
        Relayout(layout);
    }

    // the viewed file through its buffer; 'windowRows' the rows kept around a place (0: all of them)
    void Attach(ViewerFileBuffer* buffer, const CodePageLayout& layout, int windowRows)
    {
        buffer_ = buffer;
        windowRows_ = (std::max)(windowRows, 0);
        Relayout(layout);
    }

    // decoded text (UTF-8, UTF-16) from 'textStart' (after the byte order mark); LegacyBytes: code-page text
    void SetEncoding(Sally::Unicode::BomEncoding encoding, std::int64_t textStart)
    {
        decoded_.encoding = encoding;
        decoded_.textStart = Sally::Unicode::IsDecodedEncoding(encoding) ? std::max<std::int64_t>(0, textStart) : 0;
        Invalidate();
    }
    bool Decoded() const { return Sally::Unicode::IsDecodedEncoding(decoded_.encoding); }
    Sally::Unicode::BomEncoding Encoding() const { return decoded_.encoding; }
    std::int64_t Start() const { return decoded_.textStart; } // the first row's start (TextContentOffset)

    void SetWindowRows(int rows)
    {
        if (rows != windowRows_)
        {
            windowRows_ = (std::max)(rows, 0);
            Invalidate();
        }
    }

    void Relayout(const CodePageLayout& layout)
    {
        layout_ = layout;
        Invalidate();
    }

    // the rows laid out again from the file (a conversion, a reload)
    void Invalidate() const
    {
        rows_.clear();
        valid_ = false;
        maxSeekY_.clear();
        if (decoded_.source != nullptr)
            decoded_.source->Reset(Size());
    }

    std::int64_t Size() const { return buffer_ != nullptr ? buffer_->Size() : 0; }
    ViewerFileBuffer* Buffer() const { return buffer_; }
    // the window's rows: valid until a place outside the window is asked for
    const std::vector<CodePageRow>& Rows() const
    {
        if (!valid_)
            EnsureWindow(rows_.empty() ? Start() : rows_.front().begin);
        return rows_;
    }
    const CodePageLayout& Layout() const { return layout_; }
    bool Whole() const { return windowRows_ == 0; }
    // the window's first row is the text's first row
    bool WindowAtStart() const { return !Rows().empty() && rows_.front().begin <= Start(); }

    std::uint8_t ByteAt(std::int64_t offset) const { return buffer_ != nullptr ? buffer_->At(offset) : 0; }
    std::vector<std::uint8_t> Read(std::int64_t offset, std::int64_t bytes) const
    {
        return buffer_ != nullptr ? buffer_->Read(offset, bytes) : std::vector<std::uint8_t>();
    }
    // decoded text: the characters around 'offset' that 'isWord' accepts (TextEngine::FindWordRange); false when the
    // file could not be read
    bool DecodedWordAt(std::int64_t offset, bool (*isWord)(std::uint32_t), std::int64_t& start, std::int64_t& end) const
    {
        if (buffer_ == nullptr || !Decoded())
            return false;
        Sally::Viewer::TextEngine engine(*decoded_.Source(buffer_), DecodedConfig(false));
        return engine.FindWordRange(offset, isWord, start, end) == Sally::Viewer::TextStatus::Ok;
    }
    bool Failed() const { return buffer_ == nullptr || buffer_->Failure() != ViewerReadFailure::None; }

    // the index of the row holding 'offset' (the last row starting at or before it) in the window, which moves
    // there first when it must; -1: no rows
    int RowAt(std::int64_t offset) const
    {
        EnsureWindow(offset);
        return Index(offset);
    }

    // FindSeekBefore(seek, lines): the start of the row 'lines' - 1 rows above the one holding 'seek'
    std::int64_t SeekBefore(std::int64_t seek, int lines) const
    {
        const int at = RowAt(seek);
        if (at < 0)
            return Start();
        return rows_[static_cast<size_t>((std::max)(0, at - (std::max)(lines - 1, 0)))].begin;
    }

    // HeightChanged: MaxSeekY, the top of the last page - 'pageRows' (Height / CharHeight, at least 1) rows
    // ending with the file's end (kept until the rows are laid out again)
    std::int64_t MaxSeekY(int pageRows) const
    {
        pageRows = (std::max)(pageRows, 1);
        for (const auto& known : maxSeekY_)
            if (known.first == pageRows)
                return known.second;
        const std::int64_t max = SeekBefore(Size(), pageRows);
        maxSeekY_.emplace_back(pageRows, max);
        return max;
    }

    // the bytes of the row starting at 'seek' (FirstLineSize)
    std::int64_t RowSize(std::int64_t seek) const
    {
        const int at = RowAt(seek);
        return at < 0 || rows_[static_cast<size_t>(at)].begin != seek ? 0 : rows_[static_cast<size_t>(at)].next - seek;
    }

    // FindPreviousEOL's scan without the wrap: the start of the line holding the byte at 'offset' (just after
    // the enabled line end before it, or the text's start)
    std::int64_t LineStart(std::int64_t offset) const
    {
        const std::int64_t start = Start();
        offset = (std::min)(offset, Size());
        if (offset <= start)
            return start;
        if (Decoded())
        {
            std::int64_t result = start;
            Sally::Viewer::TextLayoutConfig config = DecodedConfig(false);
            Sally::Viewer::TextEngine engine(*decoded_.Source(buffer_), config);
            if (engine.FindSeekBefore(offset, 1, result) != Sally::Viewer::TextStatus::Ok)
                return start;
            return result;
        }
        for (std::int64_t q = offset - 1; q >= 0; q--)
        {
            const std::uint8_t c = ByteAt(q); // backwards through the buffer: LoadBefore half a buffer at a time
            if (Failed())
                return 0;
            if (c <= '\r' && IsLineEndAt(q, c))
                return q + 1;
        }
        return 0;
    }

    // DecodeTextRange: decoded text's characters wholly inside [start, end) with the bytes each came from ('flush':
    // a sequence cut by 'end' as U+FFFD); false on a read error
    bool DecodeRange(std::int64_t start, std::int64_t end, bool flush, Sally::Unicode::DecodedRun& run) const
    {
        run.Clear();
        if (!Decoded() || buffer_ == nullptr)
            return false;
        Sally::Viewer::TextEngine engine(*decoded_.Source(buffer_), DecodedConfig(false));
        return engine.DecodeRange(start, end, flush, run) == Sally::Viewer::TextStatus::Ok && !Failed();
    }

    // the start of the line before the one starting at 'lineStart'
    std::int64_t PreviousLineStart(std::int64_t lineStart) const
    {
        if (lineStart <= Start())
            return Start();
        if (Decoded())
        {
            std::int64_t result = Start();
            Sally::Viewer::TextEngine engine(*decoded_.Source(buffer_), DecodedConfig(false));
            if (engine.FindSeekBefore(lineStart, 2, result) != Sally::Viewer::TextStatus::Ok)
                return Start();
            return result;
        }
        return LineStart(lineStart - 1);
    }

    // the rows of the line starting at 'lineStart', up to the one holding 'upTo' (all when -1)
    std::vector<CodePageRow> LineRows(std::int64_t lineStart, std::int64_t upTo = -1) const
    {
        std::vector<CodePageRow> out;
        std::int64_t offset = lineStart;
        while (offset < Size())
        {
            CodePageRow row = LayoutAt(offset);
            if (upTo >= 0 && row.begin > upTo)
                break;
            const bool eol = row.eol;
            offset = row.next;
            out.push_back(std::move(row));
            if (eol || Failed())
                break;
        }
        return out;
    }

private:
    struct Own
    {
        MemoryByteReader reader;
        ViewerFileBuffer buffer;
    };

    // the buffer as native's decoded text reads it (DecodedReader, DecodedSource: its own chunks)
    class BufferReader final : public Sally::Viewer::IRandomAccessReader
    {
    public:
        explicit BufferReader(ViewerFileBuffer* buffer) : buffer_(buffer) {}
        bool Open() override { return buffer_ != nullptr && buffer_->Failure() == ViewerReadFailure::None; }
        void Close() override {}
        bool ReadAt(std::int64_t offset, void* out, std::size_t size, std::size_t& read) override
        {
            const std::vector<std::uint8_t> bytes = buffer_->Read(offset, static_cast<std::int64_t>(size));
            read = bytes.size();
            if (read > 0)
                std::memcpy(out, bytes.data(), read);
            return buffer_->Failure() == ViewerReadFailure::None;
        }
        ViewerFileBuffer* buffer_;
    };
    struct DecodedState
    {
        Sally::Unicode::BomEncoding encoding = Sally::Unicode::BomEncoding::LegacyBytes;
        std::int64_t textStart = 0;
        std::shared_ptr<BufferReader> reader;
        std::shared_ptr<Sally::Viewer::ChunkedByteSource> source;
        Sally::Viewer::ChunkedByteSource* Source(ViewerFileBuffer* buffer)
        {
            if (reader == nullptr || reader->buffer_ != buffer)
            {
                reader = std::make_shared<BufferReader>(buffer);
                source = std::make_shared<Sally::Viewer::ChunkedByteSource>(*reader, 16 * 1024);
            }
            if (source->Size() != (buffer != nullptr ? buffer->Size() : 0))
                source->Reset(buffer != nullptr ? buffer->Size() : 0);
            return source.get();
        }
    };

    Sally::Viewer::TextLayoutConfig DecodedConfig(bool wrap) const
    {
        Sally::Viewer::TextLayoutConfig config;
        config.Encoding = decoded_.encoding;
        config.TextStart = decoded_.textStart;
        config.FileSize = Size();
        config.Eol.Crlf = layout_.eolCrlf;
        config.Eol.Cr = layout_.eolCr;
        config.Eol.Lf = layout_.eolLf;
        config.Eol.Nul = layout_.eolNul;
        config.TabSize = (std::max)(layout_.tabSize, 1);
        config.WrapColumns = wrap && layout_.wrap ? (std::max)(layout_.columns, 1) : 0;
        return config;
    }

    // whether the byte 'c' at 'q' ends a line as the forward layout takes it (a CR of an enabled CR LF does not:
    // the LF after it does)
    bool IsLineEndAt(std::int64_t q, std::uint8_t c) const
    {
        if (c == '\n')
            return layout_.eolLf || (layout_.eolCrlf && q > 0 && ByteAt(q - 1) == '\r');
        if (c == '\r')
            return layout_.eolCr && !(layout_.eolCrlf && q + 1 < Size() && ByteAt(q + 1) == '\n');
        return c == 0 && layout_.eolNul;
    }

    CodePageRow LayoutAt(std::int64_t offset) const
    {
        if (!Decoded())
        {
            ViewerFileBuffer& b = *buffer_;
            CodePageRow row = LayoutCodePageRowAt([&b](std::int64_t i) { return b.At(i); }, Size(), offset, layout_);
            if (row.next <= offset) // a row of nothing (a wrap of zero columns): one byte
                row.next = row.end = offset + 1;
            return row;
        }
        Sally::Unicode::DecodedRun run;
        Sally::Viewer::DecodedRunSink sink(run);
        Sally::Viewer::TextEngine engine(*decoded_.Source(buffer_), DecodedConfig(true));
        Sally::Viewer::RowLayout layout;
        engine.LayoutRow(offset, &sink, layout);
        CodePageRow row;
        row.begin = offset;
        row.end = layout.LineEnd;
        row.next = (std::max)(layout.NextLineBegin, offset + 1);
        row.eol = layout.Eol;
        row.decoded = true;
        row.cells.assign(run.CellCount(), ' ');
        row.wide.reserve(run.CellCount());
        for (size_t i = 0; i < run.CellCount(); i++)
        {
            const std::uint32_t scalar = run.Scalars[i];
            row.wide.push_back(sizeof(wchar_t) == 2 && scalar > 0xFFFF ? L'\xFFFD' : static_cast<wchar_t>(scalar));
            row.cellStart.push_back(run.RawStart[i]);
        }
        return row;
    }

    int Index(std::int64_t offset) const
    {
        const auto it = std::upper_bound(rows_.begin(), rows_.end(), offset,
                                         [](std::int64_t o, const CodePageRow& r) { return o < r.begin; });
        return static_cast<int>(it - rows_.begin()) - 1;
    }

    // the window holds 'offset' with half its rows above and below it (or the text's start or end): kept; else
    // laid out again from the start of a line windowRows_ lines above to windowRows_ rows below
    void EnsureWindow(std::int64_t offset) const
    {
        if (buffer_ == nullptr)
            return;
        if (valid_ && (Whole() || Covers(offset)))
            return;
        rows_.clear();
        valid_ = true;
        std::int64_t from = Start();
        if (!Whole())
        {
            from = LineStart(offset);
            for (int n = 0; n < windowRows_ && from > Start() && !Failed(); n++)
                from = PreviousLineStart(from);
        }
        const std::int64_t size = Size();
        bool lastEol = false;
        int after = -1; // rows laid out after the one holding 'offset'
        while (from < size && !Failed())
        {
            CodePageRow row = LayoutAt(from);
            lastEol = row.eol;
            from = row.next;
            if (after >= 0)
                after++;
            else if (row.next > offset)
                after = 0;
            rows_.push_back(std::move(row));
            if (!Whole() && after >= windowRows_)
                break;
        }
        reachesEnd_ = from >= size;
        if (reachesEnd_ && lastEol) // the empty line after the last line end (the paint's "add the last empty line")
        {
            CodePageRow empty;
            empty.begin = empty.end = empty.next = size;
            empty.decoded = Decoded();
            rows_.push_back(empty);
        }
    }

    bool Covers(std::int64_t offset) const
    {
        if (rows_.empty())
            return false;
        const bool fromStart = rows_.front().begin <= Start();
        if (offset < rows_.front().begin && !fromStart)
            return false;
        if (offset >= rows_.back().next && !(reachesEnd_ && offset <= Size()))
            return false;
        const int at = (std::max)(Index(offset), 0);
        const int half = windowRows_ / 2;
        return (fromStart || at >= half) && (reachesEnd_ || static_cast<int>(rows_.size()) - 1 - at >= half);
    }

    std::unique_ptr<Own> own_;
    ViewerFileBuffer* buffer_ = nullptr;
    mutable DecodedState decoded_;
    CodePageLayout layout_;
    int windowRows_ = 0;
    mutable std::vector<CodePageRow> rows_;
    mutable bool valid_ = false;
    mutable bool reachesEnd_ = false;
    mutable std::vector<std::pair<int, std::int64_t>> maxSeekY_;
};

// The view's top (SeekY) and first column (OriginX) and the keys' commands on them (CM_LINEUP, CM_LINEDOWN,
// CM_PAGEUP, CM_PAGEDOWN, CM_FILEBEGIN, CM_FILEEND, CM_LEFT, CM_RIGHT, CM_FASTLEFT, CM_FASTRIGHT;
// viewer_interaction_scrolling.cpp:189-240, 1948-2130). 'paintedRows' is Height / CharHeight + 1, the rows a
// paint draws, the last one cut by the window's bottom.
struct CodePageView
{
    std::int64_t seekY = 0;
    std::int64_t originX = 0;

    static int FullRows(int paintedRows) { return (std::max)(paintedRows - 1, 0); }

    // ViewSize - LastLineSize: the bytes of the fully visible rows, the last one left out when the page is full
    static std::int64_t PageStep(const CodePageText& text, std::int64_t seekY, int paintedRows)
    {
        const int top = text.RowAt(seekY);
        if (top < 0)
            return 0;
        const int rows = static_cast<int>(text.Rows().size());
        int counted = 0;
        std::int64_t size = 0, last = 0;
        for (int i = top; i < rows && counted < paintedRows - 1; i++, counted++)
        {
            const std::int64_t len = text.Rows()[static_cast<size_t>(i)].next - text.Rows()[static_cast<size_t>(i)].begin;
            if (len == 0)
                break; // the empty last line ends the paint (Prepare reads nothing there)
            size += len;
            last = counted == paintedRows - 2 ? len : last;
        }
        return std::max<std::int64_t>(0, size - last);
    }

    // the longest row the page shows, in cells (GetMaxVisibleLineLen)
    static std::int64_t MaxVisibleLineLen(const CodePageText& text, std::int64_t seekY, int paintedRows)
    {
        const int top = text.RowAt(seekY);
        std::int64_t longest = 0;
        for (int i = (std::max)(top, 0), n = 0; top >= 0 && i < static_cast<int>(text.Rows().size()) && n < paintedRows; i++, n++)
            longest = std::max<std::int64_t>(longest, static_cast<std::int64_t>(text.Rows()[static_cast<size_t>(i)].cells.size()));
        return longest;
    }

    bool LineDown(const CodePageText& text, int paintedRows)
    {
        const std::int64_t max = text.MaxSeekY(FullRows(paintedRows));
        if (seekY >= max)
            return false;
        const std::int64_t next = (std::min)(max, seekY + text.RowSize(seekY));
        const bool moved = next != seekY;
        seekY = next;
        return moved;
    }

    bool LineUp(const CodePageText& text)
    {
        if (seekY <= 0)
            return false;
        seekY = std::max<std::int64_t>(0, text.SeekBefore(seekY, 2));
        return true;
    }

    bool PageDown(const CodePageText& text, int paintedRows)
    {
        const std::int64_t max = text.MaxSeekY(FullRows(paintedRows));
        if (seekY >= max)
            return false;
        const std::int64_t size = PageStep(text, seekY, paintedRows);
        seekY = (std::min)(max, seekY + (size == 0 ? text.RowSize(seekY) : size)); // no full row: one row down
        return true;
    }

    bool PageUp(const CodePageText& text, int paintedRows)
    {
        if (seekY <= 0)
            return false;
        seekY = text.SeekBefore(seekY, (std::max)(2, FullRows(paintedRows)));
        return true;
    }

    bool Begin()
    {
        if (seekY == 0 && originX == 0)
            return false;
        seekY = 0;
        originX = 0;
        return true;
    }

    bool End(const CodePageText& text, int paintedRows)
    {
        const std::int64_t max = text.MaxSeekY(FullRows(paintedRows));
        if (seekY == max && originX == 0)
            return false;
        seekY = max;
        originX = 0;
        return true;
    }

    // Left and Right by a column, Ctrl+Left and Ctrl+Right by a sixth of the columns (FAST_LEFTRIGHT), never
    // past the longest row the page shows (GetMaxOriginX)
    bool Left(int columns, bool fast)
    {
        if (originX <= 0)
            return false;
        originX = std::max<std::int64_t>(0, originX - (fast ? (std::max)(1, columns / 6) : 1));
        return true;
    }

    bool Right(const CodePageText& text, int paintedRows, int columns, bool fast)
    {
        const std::int64_t longest = MaxVisibleLineLen(text, seekY, paintedRows);
        const std::int64_t maxOriginX = longest > columns ? longest - columns : 0;
        if (originX >= maxOriginX)
            return false;
        originX = (std::min)(maxOriginX, originX + (fast ? (std::max)(1, columns / 6) : 1));
        return true;
    }
};
} // namespace sally::viewer
