// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Find's content search (TestFileContentW), toolkit-neutral: the options under "Search file content"
// made into searchers (StartSearch: an expression compiled for UTF-8 and, when it converts exactly,
// for the system code page; hex text parsed into bytes; plain text kept wide), then a file mapped in
// views and each view searched - an expression line by line (UTF-16 content re-encoded to UTF-8
// first), plain text through the encoding-aware searcher, hex bytes byte-exact; whole words by the
// characters around a hit. Native's Find thread and the Qt frontend search content alike; what
// becomes of a log entry and how a view's read errors are caught are the caller's.

#include "../SalWinTypes.h"

#include <cstdint>
#include <cstdlib>
#include <string>

extern BYTE LowerCase[256]; // the byte engines' case table (common/str.cpp)

#include "../moore.h"
#include "../regexp.h"

class IFileSystem;

namespace sally::find
{
// the most bytes an expression's line holds (GREP_LINE_LEN)
constexpr int FindGrepLineLength = 10000;
// a mapped view's length: more than a line for an expression with its end of line and the
// mapping's granularity (VOF_VIEW_SIZE: 40 MB, more risks the virtual memory, and 1 KB)
constexpr DWORD FindContentViewSize = 0x2800400;

// what CGrepData holds for the content: the searchers StartSearch made
struct FindContentData
{
    BOOL WholeWords = FALSE; // match whole words only?
    BOOL Regular = FALSE;    // a regular expression?
    BOOL EOL_CRLF = TRUE,    // the ends of an expression's lines (the viewer's settings)
        EOL_CR = TRUE,
         EOL_LF = TRUE;
    CSearchData SearchData; // hex: the bytes
    // plain text: searched as text in UTF-8 and UTF-16 content, byte-wise in the system code page
    // in other content
    std::wstring GrepText;
    BOOL GrepCaseSensitive = FALSE;
    // the expression compiled from the system code page's form (only when the text converts
    // exactly, else not good: such content cannot match) and from UTF-8 (UTF-8 content, and UTF-16
    // content re-encoded)
    CRegularExpression RegExp;
    CRegularExpression RegExpUtf8;
    // IsNotAlphaNorNum: a byte that is neither a letter nor a digit (whole words in hex bytes and
    // expressions)
    const BOOL* NotAlphaNorNum = nullptr;
};

// the options under "Search file content" as StartSearch reads them
struct FindContentOptions
{
    std::wstring text; // Containing
    bool caseSensitive = false;
    bool wholeWords = false;
    bool regular = false;
    bool hex = false;
    bool eolCRLF = true, eolCR = true, eolLF = true; // Configuration.EOL_*
};

enum class FindContentPrepareError
{
    None,
    RegExp,         // the expression does not compile: 'engineText' the engine's message (IDS_INVALIDREGEXP)
    RegExpEncoding, // the expression cannot be converted: 'outOfMemory' or 'win32Error' (IDS_INVALIDREGEXP)
    Hex,            // the hex text is not hex (IDS_FIND_HEX_INVALID)
};

struct FindContentPrepared
{
    FindContentPrepareError error = FindContentPrepareError::None;
    bool grep = false;       // GrepData.Grep: a content to search
    const char* engineText = nullptr; // the expression engine's message (in the system code page)
    bool outOfMemory = false;
    DWORD win32Error = 0;
};

// StartSearch's content part: 'data' made from 'options' (an empty text searches no content)
FindContentPrepared FindPrepareContent(const FindContentOptions& options, FindContentData& data);

enum class FindContentFileError
{
    Open,         // IDS_ERROR_OPENING_FILE2 with the error's text
    LinkSize,     // IDS_GETLINKTGTFILESIZEERROR: a link's target's size could not be read
};

// what the content search needs from its caller (the Find thread's data and window)
class FindContentContext
{
public:
    virtual ~FindContentContext() = default;
    virtual bool Stopped() = 0;                              // StopSearch
    virtual void Searching(const wchar_t* path) = 0;         // the "Searching:" text: the file
    virtual void RegExpError(const char* lastErrorText) = 0; // a log entry: the engine's message
    virtual void FileError(const wchar_t* path, FindContentFileError error, DWORD code) = 0; // a log entry
    // SalCreateFileH(GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_EXISTING,
    // FILE_FLAG_SEQUENTIAL_SCAN); INVALID_HANDLE_VALUE with the last error set
    virtual HANDLE OpenFile(const wchar_t* path) = 0;
    virtual void CloseFile(HANDLE file) = 0;
    // TestFileContentAux: a view searched (FindTestContentView); native catches the view's read
    // errors around it (a log entry, the file left: false with 'ok' false)
    virtual bool TestView(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize,
                          const wchar_t* path, char* txt, FindContentData& data);
};

// SearchForward: the hex bytes searched in 'txt' from 'off' in pieces of a line's length; -1 when
// they are not there (or the search was stopped)
int FindSearchForward(FindContentData& data, FindContentContext& context, char* txt, int size, int off);

// TestFileContentAux's body: the view 'txt' ('viewSize' bytes at 'fileOffset' of 'totalSize') searched;
// 'ok' set on a hit; 'fileOffset' moved to where the next view starts. False when the file is not
// to be searched further (the expression failed on a line).
bool FindTestContentView(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize, char* txt,
                         FindContentData& data, FindContentContext& context);

// TestFileContentW: the file opened, mapped in views of 'viewSize' at 'granularity' and searched until
// a hit, its end, an error or a stop; a link's size is its target's ('isLink'); an empty file holds
// nothing
bool FindTestFileContent(IFileSystem& files, DWORD sizeLow, DWORD sizeHigh, const wchar_t* path, bool isLink,
                         FindContentData& data, FindContentContext& context, DWORD viewSize = FindContentViewSize,
                         DWORD granularity = 0);

// InitLocales' IsNotAlphaNorNum for builds without the native core: a byte that is neither a letter
// nor a digit (SalIsCharAlphaNumeric of the byte)
const BOOL* FindNotAlphaNorNumTable();
} // namespace sally::find
