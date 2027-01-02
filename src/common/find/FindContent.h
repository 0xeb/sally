// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../SalWinTypes.h"

#include <cstdint>
#include <cstdlib>
#include <string>

extern BYTE LowerCase[256];

#include "../moore.h"
#include "../regexp.h"

class IFileSystem;

namespace sally::find
{
constexpr int FindGrepLineLength = 10000;
constexpr DWORD FindContentViewSize = 0x2800400;

struct FindContentData
{
    BOOL WholeWords = FALSE;
    BOOL Regular = FALSE;
    BOOL EOL_CRLF = TRUE,
        EOL_CR = TRUE,
         EOL_LF = TRUE;
    CSearchData SearchData;
    std::wstring GrepText;
    BOOL GrepCaseSensitive = FALSE;
    CRegularExpression RegExp;
    CRegularExpression RegExpUtf8;
    const BOOL* NotAlphaNorNum = nullptr;
};

struct FindContentOptions
{
    std::wstring text;
    bool caseSensitive = false;
    bool wholeWords = false;
    bool regular = false;
    bool hex = false;
    bool eolCRLF = true, eolCR = true, eolLF = true;
};

enum class FindContentPrepareError
{
    None,
    RegExp,
    RegExpEncoding,
    Hex,
};

struct FindContentPrepared
{
    FindContentPrepareError error = FindContentPrepareError::None;
    bool grep = false;
    const char* engineText = nullptr;
    bool outOfMemory = false;
    DWORD win32Error = 0;
};

FindContentPrepared FindPrepareContent(const FindContentOptions& options, FindContentData& data);

enum class FindContentFileError
{
    Open,
    LinkSize,
};

class FindContentContext
{
public:
    virtual ~FindContentContext() = default;
    virtual bool Stopped() = 0;
    virtual void Searching(const wchar_t* path) = 0;
    virtual void RegExpError(const char* lastErrorText) = 0;
    virtual void FileError(const wchar_t* path, FindContentFileError error, DWORD code) = 0;
    virtual HANDLE OpenFile(const wchar_t* path) = 0;
    virtual void CloseFile(HANDLE file) = 0;
    virtual bool TestView(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize,
                          const wchar_t* path, char* txt, FindContentData& data);
};

int FindSearchForward(FindContentData& data, FindContentContext& context, char* txt, int size, int off);

bool FindTestContentView(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize, char* txt,
                         FindContentData& data, FindContentContext& context);

bool FindTestFileContent(IFileSystem& files, DWORD sizeLow, DWORD sizeHigh, const wchar_t* path, bool isLink,
                         FindContentData& data, FindContentContext& context, DWORD viewSize = FindContentViewSize,
                         DWORD granularity = 0);

const BOOL* FindNotAlphaNorNumTable();
}
