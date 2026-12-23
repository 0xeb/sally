// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "renamer_text.h"

inline constexpr const char RenamerMenuTimeFormat[] = "HH-mm-ss";
inline constexpr const char RenamerMenuDateFormat[] = "yyyy-MM-dd";

inline bool FormatWideDateTime(bool date, const std::wstring& format, const SYSTEMTIME& st,
                               std::string& utf8)
{
    utf8.clear();
    const int needed = date ? GetDateFormatW(LOCALE_USER_DEFAULT, 0, &st, format.c_str(), NULL, 0)
                            : GetTimeFormatW(LOCALE_USER_DEFAULT, 0, &st, format.c_str(), NULL, 0);
    if (needed <= 0)
        return false;
    std::vector<wchar_t> buffer(static_cast<size_t>(needed), L'\0');
    const int written = date ? GetDateFormatW(LOCALE_USER_DEFAULT, 0, &st, format.c_str(),
                                              buffer.data(), needed)
                             : GetTimeFormatW(LOCALE_USER_DEFAULT, 0, &st, format.c_str(),
                                              buffer.data(), needed);
    if (written <= 0)
        return false;
    return TryWideToRenamerText(buffer.data(), utf8, written - 1);
}
