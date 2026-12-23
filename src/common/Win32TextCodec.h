// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalCodePage.h"

#include <limits>
#include <new>
#include <stdexcept>
#include <string>
#include <cwchar>

enum class Win32TextConversionError
{
    None,
    InvalidArgument,
    InputTooLarge,
    UnsupportedCodePage,
    InvalidInput,
    UnrepresentableCharacter,
    OutOfMemory,
    SystemError,
};

struct Win32TextConversionResult
{
    Win32TextConversionError Error;
    DWORD Win32Error;

    bool Succeeded() const { return Error == Win32TextConversionError::None; }
    explicit operator bool() const { return Succeeded(); }
};

namespace Win32TextCodecDetail
{
inline Win32TextConversionResult Success()
{
    return {Win32TextConversionError::None, ERROR_SUCCESS};
}

inline Win32TextConversionResult Failure(Win32TextConversionError error, DWORD win32Error)
{
    return {error, win32Error};
}

inline bool ResolveCodePage(UINT requested, UINT& resolved)
{
    if (requested == CP_ACP)
        resolved = SalGetACP();
    else if (requested == CP_OEMCP)
        resolved = SalGetOEMCP();
    else
        resolved = requested;
    return resolved != CP_UTF7 && SalIsValidCodePage(resolved) != FALSE;
}

inline Win32TextConversionResult DecodeFailure(DWORD error)
{
    if (error == ERROR_NO_UNICODE_TRANSLATION)
        return Failure(Win32TextConversionError::InvalidInput, error);
    if (error == ERROR_INVALID_PARAMETER || error == ERROR_INVALID_FLAGS)
        return Failure(Win32TextConversionError::UnsupportedCodePage, error);
    return Failure(Win32TextConversionError::SystemError,
                   error == ERROR_SUCCESS ? ERROR_INVALID_DATA : error);
}

inline Win32TextConversionResult EncodeFailure(DWORD error)
{
    if (error == ERROR_NO_UNICODE_TRANSLATION)
        return Failure(Win32TextConversionError::UnrepresentableCharacter, error);
    if (error == ERROR_INVALID_PARAMETER || error == ERROR_INVALID_FLAGS)
        return Failure(Win32TextConversionError::UnsupportedCodePage, error);
    return Failure(Win32TextConversionError::SystemError,
                   error == ERROR_SUCCESS ? ERROR_INVALID_DATA : error);
}
}

inline Win32TextConversionResult Win32DecodeText(UINT codePage, const char* bytes, size_t length,
                                                 std::wstring& text)
{
    using namespace Win32TextCodecDetail;
    if (bytes == nullptr && length != 0)
        return Failure(Win32TextConversionError::InvalidArgument, ERROR_INVALID_PARAMETER);
    if (length > static_cast<size_t>((std::numeric_limits<int>::max)()))
        return Failure(Win32TextConversionError::InputTooLarge, ERROR_ARITHMETIC_OVERFLOW);

    UINT resolvedCodePage = 0;
    if (!ResolveCodePage(codePage, resolvedCodePage))
        return Failure(Win32TextConversionError::UnsupportedCodePage, ERROR_INVALID_PARAMETER);
    if (length == 0)
    {
        std::wstring empty;
        text.swap(empty);
        return Success();
    }

    const int inputLength = static_cast<int>(length);
    SalSetLastError(ERROR_SUCCESS);
    const int required = SalMultiByteToWideChar(resolvedCodePage, MB_ERR_INVALID_CHARS, bytes,
                                             inputLength, nullptr, 0);
    if (required <= 0)
        return DecodeFailure(SalGetLastError());

    try
    {
        std::wstring converted(static_cast<size_t>(required), L'\0');
        SalSetLastError(ERROR_SUCCESS);
        if (SalMultiByteToWideChar(resolvedCodePage, MB_ERR_INVALID_CHARS, bytes, inputLength,
                                converted.data(), required) != required)
            return DecodeFailure(SalGetLastError());
        text.swap(converted);
        return Success();
    }
    catch (const std::bad_alloc&)
    {
        return Failure(Win32TextConversionError::OutOfMemory, ERROR_NOT_ENOUGH_MEMORY);
    }
    catch (const std::length_error&)
    {
        return Failure(Win32TextConversionError::OutOfMemory, ERROR_NOT_ENOUGH_MEMORY);
    }
}

inline Win32TextConversionResult Win32EncodeText(UINT codePage, const wchar_t* text, size_t length,
                                                 std::string& bytes)
{
    using namespace Win32TextCodecDetail;
    if (text == nullptr && length != 0)
        return Failure(Win32TextConversionError::InvalidArgument, ERROR_INVALID_PARAMETER);
    if (length > static_cast<size_t>((std::numeric_limits<int>::max)()))
        return Failure(Win32TextConversionError::InputTooLarge, ERROR_ARITHMETIC_OVERFLOW);

    UINT resolvedCodePage = 0;
    if (!ResolveCodePage(codePage, resolvedCodePage))
        return Failure(Win32TextConversionError::UnsupportedCodePage, ERROR_INVALID_PARAMETER);
    if (length == 0)
    {
        std::string empty;
        bytes.swap(empty);
        return Success();
    }

    const bool utf8 = resolvedCodePage == CP_UTF8;
    const DWORD flags = utf8 ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
    BOOL usedDefault = FALSE;
    BOOL* usedDefaultPointer = utf8 ? nullptr : &usedDefault;
    const int inputLength = static_cast<int>(length);
    SalSetLastError(ERROR_SUCCESS);
    const int required = SalWideCharToMultiByte(resolvedCodePage, flags, text, inputLength, nullptr,
                                             0, nullptr, usedDefaultPointer);
    if (required <= 0)
        return EncodeFailure(SalGetLastError());
    if (usedDefault)
        return Failure(Win32TextConversionError::UnrepresentableCharacter,
                       ERROR_NO_UNICODE_TRANSLATION);

    try
    {
        std::string converted(static_cast<size_t>(required), '\0');
        usedDefault = FALSE;
        SalSetLastError(ERROR_SUCCESS);
        if (SalWideCharToMultiByte(resolvedCodePage, flags, text, inputLength, converted.data(),
                                required, nullptr, usedDefaultPointer) != required)
            return EncodeFailure(SalGetLastError());
        if (usedDefault)
            return Failure(Win32TextConversionError::UnrepresentableCharacter,
                           ERROR_NO_UNICODE_TRANSLATION);
        bytes.swap(converted);
        return Success();
    }
    catch (const std::bad_alloc&)
    {
        return Failure(Win32TextConversionError::OutOfMemory, ERROR_NOT_ENOUGH_MEMORY);
    }
    catch (const std::length_error&)
    {
        return Failure(Win32TextConversionError::OutOfMemory, ERROR_NOT_ENOUGH_MEMORY);
    }
}

inline Win32TextConversionResult Win32DecodeText(UINT codePage, const std::string& bytes,
                                                 std::wstring& text)
{
    return Win32DecodeText(codePage, bytes.data(), bytes.size(), text);
}

inline Win32TextConversionResult Win32EncodeText(UINT codePage, const std::wstring& text,
                                                 std::string& bytes)
{
    return Win32EncodeText(codePage, text.data(), text.size(), bytes);
}

inline Win32TextConversionResult Win32DecodeTextPermissive(UINT codePage, const char* bytes,
                                                           size_t length, std::wstring& text)
{
    using namespace Win32TextCodecDetail;
    if (bytes == nullptr && length != 0)
        return Failure(Win32TextConversionError::InvalidArgument, ERROR_INVALID_PARAMETER);
    if (length > static_cast<size_t>((std::numeric_limits<int>::max)()))
        return Failure(Win32TextConversionError::InputTooLarge, ERROR_ARITHMETIC_OVERFLOW);

    UINT resolvedCodePage = 0;
    if (!ResolveCodePage(codePage, resolvedCodePage))
        return Failure(Win32TextConversionError::UnsupportedCodePage, ERROR_INVALID_PARAMETER);
    if (length == 0)
    {
        std::wstring empty;
        text.swap(empty);
        return Success();
    }

    const int inputLength = static_cast<int>(length);
    SalSetLastError(ERROR_SUCCESS);
    const int required = SalMultiByteToWideChar(resolvedCodePage, 0, bytes, inputLength, nullptr, 0);
    if (required <= 0)
        return DecodeFailure(SalGetLastError());
    try
    {
        std::wstring converted(static_cast<size_t>(required), L'\0');
        SalSetLastError(ERROR_SUCCESS);
        if (SalMultiByteToWideChar(resolvedCodePage, 0, bytes, inputLength, converted.data(),
                                required) != required)
        {
            return DecodeFailure(SalGetLastError());
        }
        text.swap(converted);
        return Success();
    }
    catch (const std::bad_alloc&)
    {
        return Failure(Win32TextConversionError::OutOfMemory, ERROR_NOT_ENOUGH_MEMORY);
    }
    catch (const std::length_error&)
    {
        return Failure(Win32TextConversionError::OutOfMemory, ERROR_NOT_ENOUGH_MEMORY);
    }
}

inline void Win32DecodeTextLenient(UINT codePage, const char* bytes, size_t length,
                                   std::wstring& text)
{
    if (bytes == nullptr || length == 0)
    {
        text.clear();
        return;
    }
    if (Win32DecodeText(codePage, bytes, length, text).Succeeded())
        return;

    std::wstring latin1;
    latin1.reserve(length);
    for (size_t index = 0; index < length; ++index)
        latin1.push_back(static_cast<wchar_t>(static_cast<unsigned char>(bytes[index])));
    text.swap(latin1);
}

inline Win32TextConversionResult Win32EncodeTextLossy(UINT codePage, const wchar_t* text,
                                                      size_t length, std::string& bytes)
{
    using namespace Win32TextCodecDetail;
    if (text == nullptr && length != 0)
        return Failure(Win32TextConversionError::InvalidArgument, ERROR_INVALID_PARAMETER);
    if (length > static_cast<size_t>((std::numeric_limits<int>::max)()))
        return Failure(Win32TextConversionError::InputTooLarge, ERROR_ARITHMETIC_OVERFLOW);

    UINT resolvedCodePage = 0;
    if (!ResolveCodePage(codePage, resolvedCodePage))
        return Failure(Win32TextConversionError::UnsupportedCodePage, ERROR_INVALID_PARAMETER);
    if (length == 0)
    {
        std::string empty;
        bytes.swap(empty);
        return Success();
    }

    const int inputLength = static_cast<int>(length);
    SalSetLastError(ERROR_SUCCESS);
    const int required = SalWideCharToMultiByte(resolvedCodePage, 0, text, inputLength, nullptr, 0,
                                             nullptr, nullptr);
    if (required <= 0)
        return EncodeFailure(SalGetLastError());
    try
    {
        std::string converted(static_cast<size_t>(required), '\0');
        SalSetLastError(ERROR_SUCCESS);
        if (SalWideCharToMultiByte(resolvedCodePage, 0, text, inputLength, converted.data(), required,
                                nullptr, nullptr) != required)
        {
            return EncodeFailure(SalGetLastError());
        }
        bytes.swap(converted);
        return Success();
    }
    catch (const std::bad_alloc&)
    {
        return Failure(Win32TextConversionError::OutOfMemory, ERROR_NOT_ENOUGH_MEMORY);
    }
    catch (const std::length_error&)
    {
        return Failure(Win32TextConversionError::OutOfMemory, ERROR_NOT_ENOUGH_MEMORY);
    }
}

inline Win32TextConversionResult Win32EncodeTextExact(UINT codePage, const wchar_t* text,
                                                      size_t length, std::string& bytes)
{
    using namespace Win32TextCodecDetail;
    std::string candidate;
    Win32TextConversionResult encoded = Win32EncodeText(codePage, text, length, candidate);
    if (!encoded)
        return encoded;

    std::wstring roundTrip;
    Win32TextConversionResult decoded = Win32DecodeText(codePage, candidate, roundTrip);
    if (!decoded)
        return decoded;
    if (roundTrip.size() != length ||
        (length != 0 && std::wmemcmp(roundTrip.data(), text, length) != 0))
    {
        return Failure(Win32TextConversionError::UnrepresentableCharacter,
                       ERROR_NO_UNICODE_TRANSLATION);
    }
    bytes.swap(candidate);
    return Success();
}

inline Win32TextConversionResult Win32EncodeTextExact(UINT codePage,
                                                      const std::wstring& text,
                                                      std::string& bytes)
{
    return Win32EncodeTextExact(codePage, text.data(), text.size(), bytes);
}

inline constexpr UINT Win32AnsiCodePage = CP_ACP;

inline Win32TextConversionResult Win32EncodeAcpExact(const wchar_t* text, size_t length,
                                                     std::string& bytes)
{
    return Win32EncodeTextExact(Win32AnsiCodePage, text, length, bytes);
}

inline Win32TextConversionResult Win32EncodeAcpExact(const wchar_t* text, std::string& bytes)
{
    if (text == nullptr)
        return Win32TextCodecDetail::Failure(Win32TextConversionError::InvalidArgument,
                                             ERROR_INVALID_PARAMETER);
    return Win32EncodeAcpExact(text, std::wcslen(text), bytes);
}

inline Win32TextConversionResult Win32EncodeAcpExact(const std::wstring& text,
                                                     std::string& bytes)
{
    return Win32EncodeAcpExact(text.data(), text.size(), bytes);
}

inline Win32TextConversionResult Win32EncodeAcpLossy(const wchar_t* text, size_t length,
                                                     std::string& bytes)
{
    return Win32EncodeTextLossy(Win32AnsiCodePage, text, length, bytes);
}

inline Win32TextConversionResult Win32EncodeAcpLossy(const std::wstring& text, std::string& bytes)
{
    return Win32EncodeAcpLossy(text.data(), text.size(), bytes);
}

inline Win32TextConversionResult Win32DecodeAcpPermissive(const char* bytes, size_t length,
                                                          std::wstring& text)
{
    return Win32DecodeTextPermissive(Win32AnsiCodePage, bytes, length, text);
}
