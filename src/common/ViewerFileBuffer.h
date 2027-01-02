// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sally::viewer
{
class ViewerByteReader
{
public:
    virtual ~ViewerByteReader() = default;
    virtual bool Open(std::int64_t& size, std::wstring& error) = 0;
    virtual bool ReadAt(std::int64_t offset, std::uint8_t* out, std::int64_t bytes, std::int64_t& read,
                        std::wstring& error) = 0;
    virtual void Close() = 0;
};

class MemoryByteReader final : public ViewerByteReader
{
public:
    explicit MemoryByteReader(std::vector<std::uint8_t> bytes = {}) : bytes_(std::move(bytes)) {}
    bool Open(std::int64_t& size, std::wstring&) override
    {
        size = static_cast<std::int64_t>(bytes_.size());
        return true;
    }
    bool ReadAt(std::int64_t offset, std::uint8_t* out, std::int64_t bytes, std::int64_t& read, std::wstring&) override
    {
        const std::int64_t size = static_cast<std::int64_t>(bytes_.size());
        read = offset < 0 || offset >= size ? 0 : (std::min)(bytes, size - offset);
        if (read > 0)
            std::memcpy(out, bytes_.data() + offset, static_cast<size_t>(read));
        return true;
    }
    void Close() override {}
    std::vector<std::uint8_t>& Bytes() { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
};

enum class ViewerReadFailure
{
    None,
    Changed,
    Read,
    Open,
};

class ViewerFileBuffer
{
public:
    static constexpr std::int64_t BufferSize = 60000;
    static constexpr std::int64_t Half = BufferSize / 2;

    ViewerFileBuffer() : buffer_(static_cast<size_t>(BufferSize)) {}

    void Attach(ViewerByteReader* reader, std::int64_t fileSize)
    {
        reader_ = reader;
        fileSize_ = std::max<std::int64_t>(0, fileSize);
        seek_ = loaded_ = 0;
        failure_ = ViewerReadFailure::None;
        error_.clear();
    }
    void Invalidate() { seek_ = loaded_ = 0; }
    void SetCodeTable(const std::uint8_t* table)
    {
        useTable_ = table != nullptr;
        if (useTable_)
            std::memcpy(table_, table, sizeof(table_));
        Invalidate();
    }

    std::int64_t Size() const { return fileSize_; }
    std::int64_t Seek() const { return seek_; }
    std::int64_t Loaded() const { return loaded_; }
    std::uint64_t Loads() const { return loads_; }
    std::uint64_t BytesRead() const { return bytesRead_; }
    ViewerReadFailure Failure() const { return failure_; }
    const std::wstring& Error() const { return error_; }
    void ClearFailure()
    {
        failure_ = ViewerReadFailure::None;
        error_.clear();
    }

    std::int64_t Prepare(std::int64_t offset, std::int64_t bytes, bool& fatal)
    {
        fatal = false;
        if (failure_ != ViewerReadFailure::None)
        {
            fatal = true;
            return 0;
        }
        if (seek_ <= offset)
        {
            if (seek_ + loaded_ >= offset + bytes)
                return bytes;
            if (seek_ + loaded_ == fileSize_)
                return seek_ + loaded_ > offset ? seek_ + loaded_ - offset : 0;
            if (offset + bytes - (seek_ + loaded_) < Half && (loaded_ <= Half || seek_ + Half <= offset))
                fatal = !LoadBehind();
            else
            {
                seek_ = offset;
                loaded_ = 0;
                fatal = !LoadBehind();
            }
        }
        else if (seek_ - offset < Half)
            fatal = !LoadBefore();
        else
        {
            seek_ = offset;
            loaded_ = 0;
            fatal = !LoadBehind();
        }
        if (seek_ <= offset)
        {
            if (seek_ + loaded_ >= offset + bytes)
                return bytes;
            return seek_ + loaded_ > offset ? seek_ + loaded_ - offset : 0;
        }
        return 0;
    }

    const std::uint8_t* Data(std::int64_t offset) const { return buffer_.data() + (offset - seek_); }

    std::uint8_t At(std::int64_t offset, bool* ok = nullptr)
    {
        bool fatal = false;
        const bool have = offset >= 0 && offset < fileSize_ && Prepare(offset, 1, fatal) == 1;
        if (ok != nullptr)
            *ok = have;
        return have ? *Data(offset) : 0;
    }

    std::vector<std::uint8_t> Read(std::int64_t offset, std::int64_t bytes)
    {
        std::vector<std::uint8_t> out;
        offset = std::max<std::int64_t>(0, offset);
        bytes = std::max<std::int64_t>(0, (std::min)(bytes, fileSize_ - offset));
        out.reserve(static_cast<size_t>(bytes));
        while (bytes > 0)
        {
            bool fatal = false;
            const std::int64_t len = Prepare(offset, (std::min)(bytes, Half), fatal);
            if (fatal || len <= 0)
                break;
            out.insert(out.end(), Data(offset), Data(offset) + len);
            offset += len;
            bytes -= len;
        }
        return out;
    }

private:
    bool OpenChecked()
    {
        if (reader_ == nullptr)
            return false;
        std::int64_t size = 0;
        std::wstring error;
        if (!reader_->Open(size, error))
        {
            Fail(ViewerReadFailure::Open, error);
            return false;
        }
        if (size != fileSize_)
        {
            reader_->Close();
            Fail(ViewerReadFailure::Changed, L"");
            return false;
        }
        return true;
    }

    void Fail(ViewerReadFailure failure, const std::wstring& error)
    {
        seek_ = loaded_ = 0;
        failure_ = failure;
        error_ = error;
    }

    void Code(std::uint8_t* start, std::uint8_t* end) const
    {
        if (useTable_)
            for (std::uint8_t* s = start; s < end; s++)
                *s = table_[*s];
    }

    bool ReadInto(std::int64_t at, std::uint8_t* out, std::int64_t read)
    {
        std::int64_t got = 0;
        std::wstring error;
        const bool ok = reader_->ReadAt(at, out, read, got, error);
        reader_->Close();
        loads_++;
        bytesRead_ += static_cast<std::uint64_t>(std::max<std::int64_t>(got, 0));
        if (!ok || got != read)
        {
            Fail(ViewerReadFailure::Read, ok ? std::wstring() : error);
            return false;
        }
        Code(out, out + read);
        return true;
    }

    bool LoadBefore()
    {
        if (!OpenChecked())
            return false;
        const std::int64_t read = seek_ >= Half ? Half : seek_;
        if (read == 0)
        {
            reader_->Close();
            return false;
        }
        if (loaded_ > 0)
        {
            const std::int64_t space = BufferSize - read;
            if (space < loaded_)
                loaded_ = space;
            std::memmove(buffer_.data() + read, buffer_.data(), static_cast<size_t>(loaded_));
            seek_ -= read;
        }
        if (!ReadInto(seek_, buffer_.data(), read))
            return false;
        loaded_ += read;
        return true;
    }

    bool LoadBehind()
    {
        if (!OpenChecked())
            return false;
        const std::int64_t read = fileSize_ - (seek_ + loaded_) >= Half ? Half : fileSize_ - (seek_ + loaded_);
        if (read <= 0)
        {
            reader_->Close();
            return false;
        }
        const std::int64_t seekEnd = seek_ + loaded_;
        std::int64_t keep = 0;
        if (loaded_ > 0)
        {
            const std::int64_t space = BufferSize - read;
            if (space < loaded_)
            {
                std::memmove(buffer_.data(), buffer_.data() + (loaded_ - space), static_cast<size_t>(space));
                loaded_ = keep = space;
                seek_ = seekEnd - loaded_;
            }
            else
                keep = loaded_;
        }
        if (!ReadInto(seekEnd, buffer_.data() + keep, read))
            return false;
        loaded_ += read;
        return true;
    }

    ViewerByteReader* reader_ = nullptr;
    std::vector<std::uint8_t> buffer_;
    std::int64_t fileSize_ = 0;
    std::int64_t seek_ = 0;
    std::int64_t loaded_ = 0;
    std::uint64_t loads_ = 0, bytesRead_ = 0;
    bool useTable_ = false;
    std::uint8_t table_[256] = {};
    ViewerReadFailure failure_ = ViewerReadFailure::None;
    std::wstring error_;
};
}
