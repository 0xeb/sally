// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <new>
#include <stdexcept>
#include <string>

#include "plugin_text_encoding.h"

inline BOOL EncodeRegSzFromNarrowOwned(const char* narrowValue,
                                       std::wstring& wideValue) noexcept
{
    wideValue.clear();
    if (narrowValue == NULL)
        return FALSE;
    return sally::plugin_text::DecodeAcp(narrowValue, wideValue) ? TRUE : FALSE;
}

inline std::wstring EncodeRegSzFromNarrow(const char* narrowValue)
{
    std::wstring wideValue;
    EncodeRegSzFromNarrowOwned(narrowValue, wideValue);
    return wideValue;
}

inline BOOL DecodeRegSzToNarrow(const wchar_t* wideValue, char* narrowBuf, int narrowBufSize)
{
    if (wideValue == NULL || narrowBuf == NULL || narrowBufSize <= 0)
        return FALSE;
    std::string staged;
    if (!sally::plugin_text::EncodeAcpExact(wideValue, staged) ||
        staged.size() + 1 > static_cast<size_t>(narrowBufSize))
        return FALSE;
    std::memcpy(narrowBuf, staged.c_str(), staged.size() + 1);
    return TRUE;
}

inline BOOL DecodeRegSzToNarrowOwned(const wchar_t* wideValue,
                                     std::string& narrowValue) noexcept
{
    narrowValue.clear();
    if (wideValue == NULL)
        return FALSE;
    return sally::plugin_text::EncodeAcpExact(wideValue, narrowValue) ? TRUE : FALSE;
}
