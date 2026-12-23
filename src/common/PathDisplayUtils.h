// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

inline std::vector<wchar_t> MakeCompactPathBuffer(std::wstring_view text)
{
    std::vector<wchar_t> buffer(text.size() + MAX_PATH + 1, L'\0');
    if (!text.empty())
        memcpy(buffer.data(), text.data(), text.size() * sizeof(wchar_t));
    return buffer;
}

std::wstring MakeCopyWithBackslashIfNeededW(const wchar_t* name);

BOOL NameEndsWithBackslashW(const wchar_t* name);

BOOL PathContainsValidComponents(const wchar_t* path);

std::wstring AlterFileNameW(const wchar_t* filename, int format, int change, bool isDir);
