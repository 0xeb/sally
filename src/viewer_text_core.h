// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/unicode/ViewerBomText.h"

namespace Sally::Viewer
{

using Sally::Unicode::BomEncoding;
using Sally::Unicode::DecodedRun;

struct EolPolicy
{
    bool Crlf = true;
    bool Cr = true;
    bool Lf = true;
    bool Nul = true;
};

struct TextLayoutConfig
{
    BomEncoding Encoding = BomEncoding::Utf8;
    std::int64_t TextStart = 0;
    std::int64_t FileSize = 0;
    EolPolicy Eol;
    int TabSize = 8;
    int WrapColumns = 0;
    std::int64_t LongLineBytes = 0;
};

struct TextWork
{
    std::uint64_t ChunkReads = 0;
    std::uint64_t BytesRead = 0;
    std::uint64_t ReaderOpens = 0;
    std::uint64_t ScalarsDecoded = 0;
    std::uint64_t BytesScannedBack = 0;
};

enum class TextStatus
{
    Ok,
    IoError,
    LongLine,
};

class IRandomAccessReader
{
public:
    virtual ~IRandomAccessReader() = default;
    virtual bool Open() = 0;
    virtual void Close() = 0;
    virtual bool ReadAt(std::int64_t offset, void* buffer, std::size_t size, std::size_t& read) = 0;
};

class MemoryReader : public IRandomAccessReader
{
public:
    MemoryReader(const std::uint8_t* data, std::size_t size) : m_data(data), m_size(size) {}
    bool Open() override { return true; }
    void Close() override {}
    bool ReadAt(std::int64_t offset, void* buffer, std::size_t size, std::size_t& read) override;

private:
    const std::uint8_t* m_data;
    std::size_t m_size;
};

class ChunkedByteSource
{
public:
    explicit ChunkedByteSource(IRandomAccessReader& reader, std::size_t chunkSize = 64 * 1024);
    ChunkedByteSource(const ChunkedByteSource&) = delete;
    ChunkedByteSource& operator=(const ChunkedByteSource&) = delete;
    ~ChunkedByteSource();

    void Reset(std::int64_t size);
    std::int64_t Size() const { return m_size; }
    void SetWork(TextWork* work) { m_work = work; }

    bool View(std::int64_t offset, const std::uint8_t*& data, std::size_t& available);
    bool ViewBefore(std::int64_t end, const std::uint8_t*& data, std::size_t& available);
    std::size_t Copy(std::int64_t offset, std::uint8_t* out, std::size_t size);
    bool Failed() const { return m_failed; }

    class Scope
    {
    public:
        explicit Scope(ChunkedByteSource& source);
        ~Scope();
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        ChunkedByteSource& m_source;
    };

private:
    struct Chunk
    {
        std::int64_t Start = -1;
        std::vector<std::uint8_t> Bytes;
        std::uint64_t LastUse = 0;
    };
    Chunk* Load(std::int64_t offset);
    bool EnsureOpen();
    void CloseIfIdle();

    IRandomAccessReader& m_reader;
    std::size_t m_chunkSize;
    std::int64_t m_size = 0;
    static const int ChunkCount = 4;
    Chunk m_chunks[ChunkCount];
    std::uint64_t m_clock = 0;
    int m_scopes = 0;
    bool m_open = false;
    bool m_failed = false;
    TextWork* m_work = nullptr;
};

class ICellSink
{
public:
    virtual ~ICellSink() = default;
    virtual void OnCell(std::uint32_t scalar, std::int64_t rawStart, std::int64_t rawEnd) = 0;
};

class DecodedRunSink : public ICellSink
{
public:
    explicit DecodedRunSink(DecodedRun& run) : m_run(run) {}
    void OnCell(std::uint32_t scalar, std::int64_t rawStart, std::int64_t rawEnd) override
    {
        m_run.AppendCell(scalar, rawStart, rawEnd);
    }

private:
    DecodedRun& m_run;
};

struct RowLayout
{
    std::int64_t LineEnd = 0;
    std::int64_t NextLineBegin = 0;
    std::int64_t Cells = 0;
    int EolBytes = 0;
    bool Eol = false;
    bool Wrapped = false;
    bool TooLong = false;
};

struct PreviousLineQuery
{
    std::int64_t Seek = 0;
    std::int64_t MinSeek = 0;
    bool AllowWrap = true;
    bool TakeLineBegin = true;
    bool WantFirstLineEndOff = false;
    bool WantFirstLineCharLen = false;
    bool AddLineIfSeekIsWrap = false;
};

struct PreviousLineResult
{
    bool Found = false;
    std::int64_t LineBegin = 0;
    std::int64_t PreviousLineEnd = -1;
    std::int64_t FirstLineEndOff = -1;
    std::int64_t FirstLineCharLen = -1;
};

class TextEngine
{
public:
    TextEngine(ChunkedByteSource& source, const TextLayoutConfig& config, TextWork* work = nullptr);

    const TextLayoutConfig& Config() const { return m_config; }

    TextStatus LayoutRow(std::int64_t rowBegin, ICellSink* sink, RowLayout& row);

    TextStatus FindLineEnd(std::int64_t seek, std::int64_t maxSeek, std::int64_t& lineEnd,
                           std::int64_t& nextLineBegin, bool& found);

    TextStatus DecodeRange(std::int64_t start, std::int64_t end, bool flush, DecodedRun& run);

    TextStatus FindWordRange(std::int64_t offset, bool (*isWord)(std::uint32_t),
                             std::int64_t& start, std::int64_t& end);

    TextStatus FindPreviousLine(const PreviousLineQuery& query, PreviousLineResult& result, int* lines);
    TextStatus FindSeekBefore(std::int64_t seek, int lines, std::int64_t& result,
                              std::int64_t* firstLineEndOff = nullptr, std::int64_t* firstLineCharLen = nullptr,
                              bool addLineIfSeekIsWrap = false);
    TextStatus MaxSeekY(int fullRows, std::int64_t& result);
    TextStatus ZeroLineSize(std::int64_t seekY, std::int64_t& size, std::int64_t* firstLineEndOff = nullptr,
                            std::int64_t* firstLineCharLen = nullptr);
    TextStatus FindBegin(std::int64_t seek, std::int64_t& result);

private:
    bool ReadScalar(std::int64_t pos, std::int64_t limit, bool atLimit, Sally::Unicode::ScalarStep& step);
    bool ReadUnit(std::int64_t pos, std::uint32_t& unit);
    bool EolAt(std::int64_t pos, const Sally::Unicode::ScalarStep& step, int& eolBytes);
    int UnitSize() const;
    std::int64_t Align(std::int64_t offset) const;
    int TabWidth(std::int64_t column, bool clampToRow) const;
    bool ColumnsBetween(std::int64_t from, std::int64_t to, bool wrapping, std::int64_t& columns);

    ChunkedByteSource& m_source;
    TextLayoutConfig m_config;
    TextWork* m_work;
};

Sally::Unicode::BomInfo ProbeTextEncoding(const std::uint8_t* head, std::size_t size);

}
