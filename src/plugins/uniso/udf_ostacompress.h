// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <string>

inline bool DecodeOSTACompressedOwned(const BYTE* id, int len, std::wstring& result) noexcept
{
    if (id == nullptr || len <= 0 || (id[0] != 8 && id[0] != 16))
        return false;

    try
    {
        const int bytesPerCharacter = id[0] == 16 ? 2 : 1;
        const int usableBytes = id[0] == 16 ? (len - 1) & ~1 : len - 1;
        std::wstring staged;
        staged.reserve((size_t)usableBytes / bytesPerCharacter);
        for (int offset = 1; offset < 1 + usableBytes; offset += bytesPerCharacter)
        {
            wchar_t ch = id[0] == 16 ? (wchar_t)((id[offset] << 8) | id[offset + 1]) : (wchar_t)id[offset];
            if (ch == L'\0')
                break;
            staged.push_back(ch);
        }
        result.swap(staged);
        return true;
    }
    catch (...)
    {
        return false;
    }
}
