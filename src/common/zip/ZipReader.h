// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"
#include "update/UpdatePlatform.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Sally::Zip
{

enum class ZipError
{
    None,
    Io,
    NotZip,
    Unsupported,
    Encrypted,
    Corrupt,
    UnsafeName,
    DuplicateName,
    Link,
    TooManyEntries,
    TooLarge,
    CrcMismatch,
    SizeMismatch,
};

struct ZipLimits
{
    uint32_t MaxEntries = 20000;
    uint64_t MaxEntrySize = 512ull * 1024 * 1024;
    uint64_t MaxTotalSize = 2048ull * 1024 * 1024;
};

struct ZipEntry
{
    std::wstring Name;
    bool IsDirectory = false;
    uint16_t Method = 0;
    uint16_t Flags = 0;
    uint32_t Crc32 = 0;
    uint64_t CompressedSize = 0;
    uint64_t Size = 0;
    uint64_t LocalHeaderOffset = 0;
    uint64_t DataOffset = 0;
    uint32_t UnixMode = 0;
};

bool NormalizeZipEntryName(const std::wstring& raw, std::wstring& normalized, bool& isDirectory,
                           std::wstring& reason);

class ZipReader
{
public:
    ZipReader() = default;
    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;
    ~ZipReader();

    bool Open(const std::wstring& archivePath, const ZipLimits& limits = ZipLimits());
    void Close();

    const std::vector<ZipEntry>& Entries() const { return m_entries; }
    const ZipEntry* Find(const std::wstring& name) const;

    bool ExtractToMemory(const ZipEntry& entry, std::string& data);
    bool ExtractToFile(const ZipEntry& entry, const std::wstring& destinationPath);
    bool ExtractAll(const std::wstring& destinationRoot,
                    const std::function<void(size_t done, size_t total)>& progress = {});

    ZipError Error() const { return m_error; }
    const std::wstring& ErrorText() const { return m_errorText; }
    DWORD ErrorCode() const { return m_errorCode; }

private:
    class Sink;
    bool Fail(ZipError error, const std::wstring& text, DWORD code = 0);
    bool ReadAt(uint64_t offset, void* buffer, size_t size);
    bool ReadEntryData(const ZipEntry& entry, Sink& sink);

    Sally::Update::UpdateFile m_file;
    uint64_t m_fileSize = 0;
    std::vector<ZipEntry> m_entries;
    ZipError m_error = ZipError::None;
    std::wstring m_errorText;
    DWORD m_errorCode = 0;
};

}
