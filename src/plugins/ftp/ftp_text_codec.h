// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <cstddef>
#include <string>
#include <string_view>

enum class CFtpTextDecodeStatus
{
    Success,
    InvalidInput,
    Failure,
};

enum class CFtpTextCompareStatus
{
    Equal,
    NotEqual,
    Failure,
};

enum class CFtpTextEncodeStatus
{
    Success,
    InvalidInput,
    Failure,
};

class CFtpTextCodec
{
public:
    CFtpTextCodec(BOOL utf8Negotiated, UINT legacyCodePage);

    UINT GetCodePage() const;
    BOOL IsValid() const;

    BOOL Decode(const char* bytes, size_t length, std::wstring& text) const noexcept;
    void DecodeName(const char* bytes, size_t length, std::wstring& text) const noexcept;
    CFtpTextDecodeStatus DecodeForComparison(const char* bytes, size_t length,
                                             std::wstring& text) const noexcept;
    BOOL Encode(const wchar_t* text, size_t length, std::string& bytes) const noexcept;
    CFtpTextEncodeStatus EncodeWithStatus(const wchar_t* text, size_t length,
                                          std::string& bytes) const noexcept;
    BOOL EncodeUploadName(const wchar_t* text, size_t length, std::string& bytes) const noexcept;

private:
    BOOL Utf8Negotiated;
    UINT LegacyCodePage;
};

UINT FtpLocalTextCodePage() noexcept;
CFtpTextCodec FtpLocalTextCodec() noexcept;
CFtpTextCodec FtpUtf8TextCodec() noexcept;

BOOL FtpDecodeLocalText(const char* bytes, std::wstring& text) noexcept;
BOOL FtpDecodeLocalText(std::string_view bytes, std::wstring& text) noexcept;
BOOL FtpEncodeLocalText(const wchar_t* text, std::string& bytes) noexcept;

BOOL FtpEncodeLocalTextForByteLog(const wchar_t* text, std::string_view fallback,
                                  std::string& bytes) noexcept;

BOOL FtpLocalByteOffsetToUtf16(std::string_view bytes, size_t byteOffset,
                               size_t& utf16Offset) noexcept;
int FtpLocalParserCaretOffset(std::string_view bytes, int byteOffset) noexcept;
int FtpParserCaretOffset(const CFtpTextCodec& codec, std::string_view bytes, int byteOffset) noexcept;

void FtpTrimIncompleteListingBytes(std::string& listing) noexcept;

BOOL FtpEncodeNetworkHost(const wchar_t* host, std::string& asciiHost) noexcept;

BOOL FtpEncodeProxyCredentials(const wchar_t* user, const wchar_t* password,
                               BOOL enforceSocks5Limit,
                               std::string& userBytes,
                               std::string& passwordBytes,
                               DWORD& error) noexcept;

BOOL FtpBuildSocks4Request(BYTE request, DWORD hostIP, unsigned short hostPort,
                           std::string_view asciiHost, std::string_view user,
                           BOOL socks4A, std::string& requestBytes) noexcept;
BOOL FtpBuildSocks5Login(std::string_view user, std::string_view password,
                         std::string& requestBytes) noexcept;
BOOL FtpBuildSocks5Request(BYTE request, DWORD hostIP, unsigned short hostPort,
                           std::string_view asciiHost, std::string& requestBytes) noexcept;
BOOL FtpBuildHttpConnectRequest(std::string_view asciiHost, unsigned short hostPort,
                                std::string_view user, std::string_view password,
                                BOOL includeCredentials, std::string& requestBytes) noexcept;

BOOL FtpStoreProtocolBytes(std::string_view bytes, std::string& output) noexcept;

BOOL FtpStoreLocalTextBytes(std::string_view bytes, std::string& output) noexcept;

BOOL FtpEqualLocalTextNoCase(std::string_view first, std::string_view second) noexcept;
CFtpTextCompareStatus FtpCompareLocalTextNoCase(std::string_view first,
                                                std::string_view second) noexcept;

CFtpTextCompareStatus FtpCompareWideText(std::wstring_view first,
                                         std::wstring_view second,
                                         BOOL ignoreCase) noexcept;
CFtpTextCompareStatus FtpContainsWideTextNoCase(std::wstring_view text,
                                                std::wstring_view sample) noexcept;
CFtpTextCompareStatus FtpEndsWithWideTextNoCase(std::wstring_view text,
                                                std::wstring_view suffix) noexcept;

CFtpTextCompareStatus FtpMatchEncodedPrefixNoCase(const CFtpTextCodec& codec,
                                                   std::string_view bytes,
                                                   std::wstring_view prefix,
                                                   size_t& matchedBytes) noexcept;
BOOL FtpEncodedCharacterByteLength(const CFtpTextCodec& codec,
                                   std::string_view bytes,
                                   size_t& characterBytes) noexcept;
BOOL FtpAdvanceEncodedCharacters(const CFtpTextCodec& codec,
                                 std::string_view bytes,
                                 size_t characterCount,
                                 size_t& consumedBytes) noexcept;
BOOL FtpRetreatEncodedCharacters(const CFtpTextCodec& codec,
                                 std::string_view bytesBeforeCursor,
                                 size_t characterCount,
                                 size_t& remainingBytes) noexcept;
CFtpTextCompareStatus FtpFindEncodedTextNoCase(const CFtpTextCodec& codec,
                                               std::string_view bytes,
                                               std::wstring_view sample,
                                               size_t& matchOffset,
                                               size_t& matchBytes) noexcept;
BOOL FtpEncodedTextStartsWithAlpha(const CFtpTextCodec& codec,
                                   std::string_view bytes,
                                   BOOL& startsWithAlpha) noexcept;
BOOL FtpEncodedTextStartsWithAlphaNumeric(const CFtpTextCodec& codec,
                                          std::string_view bytes,
                                          BOOL& startsWithAlphaNumeric) noexcept;

BOOL FtpEqualAsciiTokenNoCase(std::string_view first,
                              std::string_view second) noexcept;

BOOL FtpFormatLocalTypeName(std::string_view encodedName, std::wstring_view userDefinedSuffix,
                            std::wstring& text) noexcept;

BOOL FtpSerializeServerTypeColumnRecord(BOOL visible, const char* id, int nameID,
                                        const char* name, int descriptionID,
                                        const char* description, int type,
                                        const char* emptyValue, BOOL leftAlignment,
                                        DWORD fixedWidth, int width, BOOL ignoreWidths,
                                        std::string& record) noexcept;

BOOL FtpStoreWideText(std::wstring_view text, std::wstring& output) noexcept;

BOOL FtpStoreReplyTextBytes(std::string_view bytes, std::string& output) noexcept;

BOOL FtpNormalizeLogLine(std::string& text) noexcept;

void FtpNormalizeWorkerError(std::wstring& text) noexcept;

BOOL FtpFormatWideText(const wchar_t* format, std::wstring_view argument,
                       std::wstring& text) noexcept;

BOOL FtpDecodeServerTextForPresentation(const CFtpTextCodec& codec,
                                        std::string_view bytes,
                                        std::wstring& text) noexcept;

BOOL FtpFormatServerReplyMessage(const CFtpTextCodec& codec, const wchar_t* format,
                                 std::string_view subjectBytes,
                                 std::string_view replyBytes,
                                 std::wstring& message) noexcept;

class CFtpSessionTextPolicy
{
public:
    explicit CFtpSessionTextPolicy(UINT legacyCodePage);

    void ResetForConnection();
    void ApplyUtf8OptionsReply(int replyCode);

    BOOL IsUtf8Negotiated() const;
    UINT GetLegacyCodePage() const;
    CFtpTextCodec GetCodec() const;

private:
    BOOL Utf8Negotiated;
    UINT LegacyCodePage;
};

size_t FtpUtf8Length(const wchar_t* text, size_t length);
size_t FtpFindLogTrimPrefix(const wchar_t* text, size_t length, size_t maxUtf8Bytes,
                            size_t* skippedLines);

BOOL FTPConvertHexEscapeSequencesW(std::wstring& text) noexcept;

BOOL FTPAddHexEscapeSequencesW(std::wstring& text) noexcept;

BOOL FtpFormatWirePath(const CFtpTextCodec& codec, std::string_view bytes,
                       BOOL allowEscapes, std::wstring& text) noexcept;
BOOL FtpParseWirePath(const CFtpTextCodec& codec, std::wstring_view text,
                      BOOL consumeEscapes, std::string& bytes) noexcept;
BOOL FtpParseStoredWirePath(const CFtpTextCodec& codec, std::wstring_view text,
                            BOOL escapedRepresentation, BOOL allowRawEscapes,
                            std::string& bytes) noexcept;
