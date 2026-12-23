// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// FindContent - see FindContent.h. Compiles without the native core (no precomp.h).

#include "FindContent.h"

#include "../IFileSystem.h"
#include "../SalText.h"
#include "../text/ContentSearcher.h"
#include "../text/EncodingDetector.h"
#include "../text/LegacySearchTextEncoding.h"
#include "../text/RegexWordBoundary.h"
#include "../text/Utf16RegexBridge.h"
#include "../unicode/HexPattern.h"

#include <algorithm>
#include <vector>

namespace sally::find
{
FindContentPrepared FindPrepareContent(const FindContentOptions& options, FindContentData& data)
{
    FindContentPrepared result;
    if (options.text.empty())
    {
        result.grep = false;
        return result;
    }
    data.EOL_CRLF = options.eolCRLF;
    data.EOL_CR = options.eolCR;
    data.EOL_LF = options.eolLF;
    data.Regular = options.regular;
    data.WholeWords = options.wholeWords;
    if (options.regular)
    {
        const WORD regexpFlags = static_cast<WORD>(sfForward | (options.caseSensitive ? sfCaseSensitive : 0));
        data.RegExp.Clear();
        data.RegExpUtf8.Clear();
        // RegExpUtf8's pattern and subject are both UTF-8, so it must not fold case through the
        // code page's byte table; set before Set(), which compiles the folded pattern
        data.RegExpUtf8.SetFoldEncoding(CRegularExpression::FoldEncoding::Utf8);

        std::string utf8Pattern;
        const Win32TextConversionResult utf8Result = sally::legacy_search::EncodePatternUtf8(options.text, utf8Pattern);
        if (!utf8Result)
        {
            result.error = FindContentPrepareError::RegExpEncoding;
            result.outOfMemory = utf8Result.Error == Win32TextConversionError::OutOfMemory;
            result.win32Error = utf8Result.Win32Error;
            return result;
        }
        if (!data.RegExpUtf8.Set(utf8Pattern.c_str(), regexpFlags))
        {
            result.error = FindContentPrepareError::RegExp;
            result.engineText = data.RegExpUtf8.GetLastErrorText();
            return result;
        }

        std::string acpPattern;
        const Win32TextConversionResult acpResult = sally::legacy_search::EncodePatternAcpExact(options.text, acpPattern);
        if (acpResult)
        {
            if (!data.RegExp.Set(acpPattern.c_str(), regexpFlags))
            {
                result.error = FindContentPrepareError::RegExp;
                result.engineText = data.RegExp.GetLastErrorText();
                return result;
            }
        }
        else if (acpResult.Error != Win32TextConversionError::UnrepresentableCharacter)
        {
            result.error = FindContentPrepareError::RegExpEncoding;
            result.outOfMemory = acpResult.Error == Win32TextConversionError::OutOfMemory;
            result.win32Error = acpResult.Win32Error;
            return result;
        }

        // UTF-8 is the expression's authoritative form; the code page's exact twin is optional and
        // used only for legacy byte content: an expression that cannot be represented there cannot
        // match such a file, but stays searchable in UTF-8 and UTF-16 files
        result.grep = true;
    }
    else
    {
        if (options.hex)
        {
            // hex is the byte domain's own: literal hex stays byte-exact, quoted text is UTF-8
            std::vector<std::uint8_t> bytes;
            if (!Sally::Unicode::ParseHexPattern(options.text.c_str(), bytes) || bytes.empty())
            {
                result.error = FindContentPrepareError::Hex;
                return result;
            }
            data.SearchData.Set(bytes.empty() ? "" : reinterpret_cast<const char*>(bytes.data()),
                                static_cast<int>(bytes.size()),
                                (WORD)(sfForward | (options.caseSensitive ? sfCaseSensitive : 0)));
        }
        else
            data.SearchData.Clear();
        // plain text is owned and searched as UTF-16; hex alone stays on the byte engine because its
        // input denotes byte values rather than text
        data.GrepCaseSensitive = options.caseSensitive;
        data.GrepText = options.hex ? std::wstring() : options.text;
        result.grep = options.hex ? data.SearchData.IsGood() != FALSE : true;
    }
    return result;
}

bool FindContentContext::TestView(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize,
                                  const wchar_t*, char* txt, FindContentData& data)
{
    return FindTestContentView(ok, fileOffset, totalSize, viewSize, txt, data, *this);
}

int FindSearchForward(FindContentData& data, FindContentContext& context, char* txt, int size, int off)
{
    if (size < 0)
        return -1;
    int curOff = off, curSize = (std::min)(FindGrepLineLength, size - curOff);
    int found;
    while (!context.Stopped())
    {
        if (curSize >= data.SearchData.GetLength())
            found = data.SearchData.SearchForward(txt + curOff, curSize, 0); // find
        else
            break; // not found
        if (found == -1)
        {
            curOff += curSize - data.SearchData.GetLength() + 1;
            curSize = (std::min)(FindGrepLineLength, size - curOff);
        }
        else
            return curOff + found;
    }
    return -1;
}

namespace
{
// an expression over UTF-16 content: the view re-encoded to UTF-8 (ASCII-transparent, so the line
// splitter and the byte engine are right over it) with each byte's raw offset, so an incomplete
// last line resumes where it started; the same lines, the same line length and the same whole
// words as the UTF-8 arm
bool TestUtf16RegexContent(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize, char* txt,
                           FindContentData& data, FindContentContext& context, const sally::text::DetectionResult& enc)
{
    if (!data.RegExpUtf8.IsGood())
        return true; // no usable UTF-8 pattern: no match

    const std::uint8_t* body = (const std::uint8_t*)txt + enc.textOffset;
    const std::size_t bodySize = (std::size_t)viewSize - (std::size_t)enc.textOffset;
    const bool bigEndian = enc.encoding == sally::text::Encoding::Utf16Be;

    std::string decoded;
    std::vector<std::int64_t> offsets;
    const std::size_t rawConsumed = sally::text::DecodeUtf16ToUtf8(body, bodySize, bigEndian, decoded, offsets);

    // whether the file has no more content beyond this view, and whether the decoder consumed every
    // byte it was given (not so only for a trailing lone byte or a high surrogate at the view's edge)
    const bool isLastView = fileOffset + viewSize >= totalSize;
    const bool decodedEverything = rawConsumed == bodySize;

    const char* dbeg = decoded.empty() ? NULL : decoded.data();
    const char* dtotalEnd = dbeg + decoded.size();
    const char* dcur = dbeg;
    BOOL EOL_CR = data.EOL_CR;
    BOOL EOL_LF = data.EOL_LF;
    BOOL EOL_CRLF = data.EOL_CRLF;
    const BOOL* IsNotAlphaNorNum = data.NotAlphaNorNum;

    while (!context.Stopped() && dcur < dtotalEnd)
    {
        const char* lend = dcur;
        const char* lineLimit = dcur + FindGrepLineLength;
        if (lineLimit > dtotalEnd)
            lineLimit = dtotalEnd;
        const char* nextLineBeg = NULL;
        do
        {
            if (*lend > '\r')
                lend++;
            else
            {
                if (*lend == '\r')
                {
                    if (lend + 1 < dtotalEnd && *(lend + 1) == '\n' && EOL_CRLF)
                    {
                        nextLineBeg = lend + 2;
                        break;
                    }
                    else
                    {
                        if (EOL_CR &&
                            (lend + 1 < dtotalEnd ||
                             !EOL_CRLF ||
                             (isLastView && decodedEverything)))
                        {
                            nextLineBeg = lend + 1;
                            break;
                        }
                    }
                }
                else
                {
                    if (*lend == '\n' && EOL_LF || *lend == 0)
                    {
                        nextLineBeg = lend + 1;
                        break;
                    }
                }
                lend++;
            }
        } while (lend < lineLimit);
        if (nextLineBeg == NULL)
            nextLineBeg = lend;

        if (lend == lineLimit && !(isLastView && decodedEverything))
        {
            // an incomplete line at the edge of what this view could decode, with more of the file to
            // come: the next view starts at the raw offset where this line started
            const std::size_t startIdx = (std::size_t)(dcur - dbeg);
            const std::int64_t rawLineStart = startIdx < offsets.size() ? offsets[startIdx] : (std::int64_t)rawConsumed;
            fileOffset += (DWORD)((std::int64_t)enc.textOffset + rawLineStart);
            return true;
        }

        if (data.RegExpUtf8.SetLine(dcur, lend))
        {
            int foundLen, start = 0;
        UTF16_REGEXP_NEXT:
            int found = data.RegExpUtf8.SearchForward(start, foundLen);
            if (found != -1)
            {
                if (data.WholeWords)
                {
                    if (sally::text::HasWideWordBoundariesUtf8(
                            std::string_view(dcur, static_cast<std::size_t>(lend - dcur)),
                            static_cast<std::size_t>(found), static_cast<std::size_t>(foundLen)))
                    {
                        ok = TRUE;
                        return true;
                    }
                    start = found + 1;
                    if (start < lend - dcur)
                        goto UTF16_REGEXP_NEXT;
                }
                else
                {
                    ok = TRUE;
                    return true;
                }
            }
        }
        else
        {
            context.RegExpError(data.RegExpUtf8.GetLastErrorText());
            return false;
        }

        dcur = nextLineBeg;
    }
    // the end of what this view decoded without a hit: past the whole raw view
    fileOffset += viewSize;
    return true;
}
} // namespace

bool FindTestContentView(BOOL& ok, std::uint64_t& fileOffset, std::uint64_t totalSize, DWORD viewSize, char* txt,
                         FindContentData& data, FindContentContext& context)
{
    const BOOL* IsNotAlphaNorNum = data.NotAlphaNorNum;
    if (data.Regular)
    {
        char *beg, *end, *nextBeg, *totalEnd, *endLimit;
        BOOL EOL_CR = data.EOL_CR;
        BOOL EOL_LF = data.EOL_LF;
        BOOL EOL_CRLF = data.EOL_CRLF;

        // the expression for this file's encoding: UTF-8 content takes the UTF-8 expression (the
        // encoding is ASCII-transparent: a CR or LF byte is never inside a sequence, so the line
        // splitter and the engine are right over it), UTF-16 content is re-encoded first, legacy
        // content takes the code page's exact twin. Detected per view: a view that detects as legacy
        // bytes has no sequences in it (pure ASCII), where both expressions agree.
        CRegularExpression* regExp = &data.RegExp;
        sally::text::DetectionResult enc;
        if (data.RegExpUtf8.IsGood())
        {
            enc = sally::text::Detect((const std::uint8_t*)txt, viewSize);
            if (enc.encoding == sally::text::Encoding::Utf8)
                regExp = &data.RegExpUtf8;
            else if (enc.encoding == sally::text::Encoding::Utf16Le || enc.encoding == sally::text::Encoding::Utf16Be)
                return TestUtf16RegexContent(ok, fileOffset, totalSize, viewSize, txt, data, context, enc);
        }
        if (!regExp->IsGood())
        {
            fileOffset += viewSize;
            return true;
        }
        beg = txt;
        totalEnd = txt + viewSize;

        while (!context.Stopped() && beg < totalEnd)
        {
            end = beg;
            endLimit = beg + FindGrepLineLength;
            if (endLimit > totalEnd)
                endLimit = totalEnd;
            nextBeg = NULL;
            do
            {
                if (*end > '\r')
                    end++;
                else
                {
                    if (*end == '\r')
                    {
                        if (end + 1 < totalEnd && *(end + 1) == '\n' && EOL_CRLF)
                        {
                            nextBeg = end + 2;
                            break;
                        }
                        else
                        {
                            if (EOL_CR &&
                                (end + 1 < totalEnd ||                // it was able to test that there is no LF there
                                 !EOL_CRLF ||                         // LF should not be considered an EOL
                                 fileOffset + viewSize >= totalSize)) // it is the end of the file
                            {
                                nextBeg = end + 1;
                                break;
                            }
                        }
                    }
                    else
                    {
                        if (*end == '\n' && EOL_LF || *end == 0)
                        {
                            nextBeg = end + 1;
                            break;
                        }
                    }
                    end++;
                }
            } while (end < endLimit);
            if (nextBeg == NULL)
                nextBeg = end;

            if (end == endLimit &&                 // no line ending character was found
                fileOffset + viewSize < totalSize) // the end of the file is not in the view
            {                                      // the line may go on past the view: the next view starts with it
                fileOffset += DWORD(beg - txt);
                return true;
            }

            // line beg->end
            if (regExp->SetLine(beg, end))
            {
                int foundLen, start = 0;

            GREP_REGEXP_NEXT:

                int found = regExp->SearchForward(start, foundLen);
                if (found != -1)
                {
                    if (data.WholeWords)
                    {
                        const bool wholeWord = regExp == &data.RegExpUtf8
                            ? sally::text::HasWideWordBoundariesUtf8(
                                  std::string_view(beg, static_cast<std::size_t>(end - beg)),
                                  static_cast<std::size_t>(found), static_cast<std::size_t>(foundLen))
                            : (found == 0 || *(beg + found - 1) != '_' && IsNotAlphaNorNum[*(beg + found - 1)]) &&
                                  (found + foundLen == (end - beg) ||
                                   *(beg + found + foundLen) != '_' && IsNotAlphaNorNum[*(beg + found + foundLen)]);
                        if (wholeWord)
                        {
                            ok = TRUE; // found
                            break;
                        }
                        start = found + 1;
                        if (start < end - beg)
                            goto GREP_REGEXP_NEXT;
                    }
                    else
                    {
                        ok = TRUE; // found
                        break;
                    }
                }
            }
            else
            {
                context.RegExpError(regExp->GetLastErrorText());
                return false; // do not search this file further
            }

            beg = nextBeg;
        }
        // the line ends exactly at the end of the view (may also be the end of the file)
        if (beg >= totalEnd)
            fileOffset += viewSize; // the offset moved on to continue searching
    }
    else if (!data.GrepText.empty())
    {
        // plain text: the content's encoding detected and wide matched against wide; legacy content
        // byte-wise when the needle converts exactly. NotFound and NoMatchPossible (the content's
        // encoding cannot hold the needle) both leave the file unreported.
        sally::text::SearchOptions options;
        options.caseSensitive = data.GrepCaseSensitive != FALSE;
        options.wholeWords = data.WholeWords != FALSE;
        const sally::text::SearchResult result =
            sally::text::SearchContent((const std::uint8_t*)txt, viewSize, data.GrepText, options);
        if (result.found())
            ok = TRUE;
        else if (!context.Stopped())
        {
            // a hit across the view's end is not reported, so the next view overlaps this one by a
            // needle's worth of bytes in the widest encoding searched (UTF-8: up to 4 bytes a unit)
            const std::uint64_t overlap = (DWORD)(data.GrepText.length() * 4 + 4);
            if (fileOffset + viewSize < totalSize && overlap < viewSize)
                fileOffset = fileOffset + viewSize - overlap;
            else
                fileOffset = totalSize; // the rest of the file fit in this view
        }
    }
    else
    {
        int off = 0;
        while (1)
        {
            off = FindSearchForward(data, context, txt, viewSize, off);
            if (off != -1)
            {
                if (data.WholeWords)
                {
                    if ((fileOffset + off == 0 ||                                                   // the file's beginning
                         off > 0 && txt[off - 1] != '_' && IsNotAlphaNorNum[txt[off - 1]]) &&       // no letter or digit before the pattern
                        (fileOffset + off + data.SearchData.GetLength() >= totalSize ||             // the file's end
                         (DWORD)(off + data.SearchData.GetLength()) < viewSize &&                   // not at the end of the buffer
                             txt[off + data.SearchData.GetLength()] != '_' &&
                             IsNotAlphaNorNum[txt[off + data.SearchData.GetLength()]])) // no letter or digit after the pattern
                    {
                        ok = TRUE; // found
                        break;
                    }
                    off++;
                }
                else
                {
                    ok = TRUE; // found
                    break;
                }
            }
            else
                break; // not found or stopped
        }
        if (!ok && !context.Stopped()) // not found and not stopped
        {
            if (fileOffset + viewSize < totalSize &&
                (std::uint64_t)(DWORD)(data.SearchData.GetLength() + 1) < viewSize)
            {
                fileOffset = fileOffset + viewSize - (DWORD)(data.SearchData.GetLength() + 1);
            }
            else
                fileOffset = totalSize; // the pattern cannot be in the file anymore
        }
    }
    return true; // go on (unless at the end of the file)
}

bool FindTestFileContent(IFileSystem& files, DWORD sizeLow, DWORD sizeHigh, const wchar_t* path, bool isLink,
                         FindContentData& data, FindContentContext& context, DWORD viewSizeLimit, DWORD granularity)
{
    std::uint64_t totalSize = ((std::uint64_t)sizeHigh << 32) | sizeLow;
    std::uint64_t fileOffset = 0;
    DWORD viewSize = 0;
    if (granularity == 0)
        granularity = files.QueryMappingGranularity();

    BOOL ok = FALSE;
    if (totalSize > 0 || isLink)
    {
        DWORD err = ERROR_SUCCESS;
        context.Searching(path); // the file searched
        HANDLE hFile = context.OpenFile(path);
        bool getLinkFileSizeErr = false;
        if (hFile != INVALID_HANDLE_VALUE)
        {
            // links have no size of their own: their target's is read
            bool sized = true;
            if (isLink)
            {
                std::uint64_t size = 0;
                const FileResult got = files.GetHandleFileSize(hFile, &size);
                sized = got.success;
                totalSize = got.success ? size : 0;
                err = got.success ? (DWORD)ERROR_SUCCESS : got.errorCode;
            }
            if (sized)
            {
                HANDLE mFile = NULL;
                const FileResult mapped = files.CreateFileMapObject(hFile, FileMapAccess::Read, mFile);
                if (mapped.success)
                {
                    while (!context.Stopped() && fileOffset < totalSize)
                    {
                        // the offset at the granularity
                        const std::uint64_t mapFileOffset = (fileOffset / granularity) * granularity;

                        // the view's size
                        if ((std::uint64_t)viewSizeLimit <= totalSize - mapFileOffset)
                            viewSize = viewSizeLimit;
                        else
                            viewSize = (DWORD)(totalSize - mapFileOffset);

                        void* view = NULL;
                        const FileResult viewed = files.MapFileView(mFile, FileMapAccess::Read, mapFileOffset, viewSize, view);
                        char* txt = viewed.success ? (char*)view : NULL;
                        if (txt != NULL)
                        {
                            // the view examined
                            const DWORD diff = (DWORD)(fileOffset - mapFileOffset);
                            const bool err2 = !context.TestView(ok, fileOffset, totalSize, viewSize - diff, path, txt + diff, data);
                            files.UnmapFileView(txt);
                            if (err2 || ok)
                                break;
                        }
                        else
                        {
                            // a view that cannot be mapped ends the file's search (its error logged);
                            // native's loop tried the same view again until Find was stopped
                            err = viewed.errorCode;
                            break;
                        }
                    }
                    files.CloseFileMapObject(mFile);
                }
                else
                    err = mapped.errorCode;
            }
            else
                getLinkFileSizeErr = true;
            context.CloseFile(hFile);
        }
        else
            err = SalGetLastError();

        if (err != ERROR_SUCCESS || getLinkFileSizeErr)
            context.FileError(path, getLinkFileSizeErr ? FindContentFileError::LinkSize : FindContentFileError::Open, err);
    }
    return ok != FALSE;
}

const BOOL* FindNotAlphaNorNumTable()
{
    static const struct Table
    {
        BOOL values[256];
        Table()
        {
            for (int i = 0; i < 256; i++)
                values[i] = !SalIsCharAlphaNumeric((char)i);
        }
    } table;
    return table.values;
}
} // namespace sally::find
