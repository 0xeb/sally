// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "../SalWinTypes.h"

class IFileSystem;

namespace sally::find
{

enum class FindResultsFormat
{
    Csv,
    Text,
};

struct FindResultRecord
{
    std::wstring Path;
    std::wstring Name;
    unsigned __int64 Size = 0;
    std::uint64_t LastWrite = 0;
    DWORD Attr = 0;
    bool IsDir = false;

    std::wstring FullPath() const;
};

std::wstring SerializeFindResultsCsv(const std::vector<FindResultRecord>& records);
std::wstring SerializeFindResultsText(const std::vector<FindResultRecord>& records);

bool ParseFindResultsCsv(const std::wstring& text, std::vector<FindResultRecord>& records,
                         std::wstring* error);

struct FindResultsIo
{
    IFileSystem* fs = nullptr;
    std::function<std::wstring(DWORD)> errorText;
};

bool ParseFindResultsText(const FindResultsIo& io, const std::wstring& text, std::vector<FindResultRecord>& records,
                          size_t* skippedRows, std::wstring* error);
bool SaveFindResultsFile(const FindResultsIo& io, const std::wstring& fileName, FindResultsFormat format,
                         const std::vector<FindResultRecord>& records, std::wstring* error);
bool LoadFindResultsFile(const FindResultsIo& io, const std::wstring& fileName, FindResultsFormat format,
                         std::vector<FindResultRecord>& records, size_t* skippedRows, std::wstring* error);

#if defined(_WIN32)
bool ParseFindResultsText(const std::wstring& text, std::vector<FindResultRecord>& records,
                          size_t* skippedRows, std::wstring* error);
bool SaveFindResultsFile(const std::wstring& fileName, FindResultsFormat format,
                         const std::vector<FindResultRecord>& records, std::wstring* error);
bool LoadFindResultsFile(const std::wstring& fileName, FindResultsFormat format,
                         std::vector<FindResultRecord>& records, size_t* skippedRows,
                         std::wstring* error);
#endif

bool TryFindResultsFormatFromPathOrFilter(const std::wstring& fileName, DWORD filterIndex,
                                          FindResultsFormat* format);
void AppendFindResultsDefaultExtension(std::wstring& fileName, FindResultsFormat format);

}
