// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

inline bool CopyHfsRootNameOwned(const wchar_t* decodedName, int nameLen, std::wstring& result) noexcept
{
    if (decodedName == nullptr || nameLen < 0)
        return false;

    try
    {
        std::wstring staged(decodedName, static_cast<size_t>(nameLen));
        result.swap(staged);
        return true;
    }
    catch (...)
    {
        return false;
    }
}
