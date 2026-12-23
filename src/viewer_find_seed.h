// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace Sally
{
namespace Viewer
{

const long long kFindSeedMaxBytes = 4096;

const long long kFindSeedMaxChars = 1024;

inline long long ClampFindSeedRange(long long startSel, long long endSel)
{
    if (endSel <= startSel)
        return endSel;
    if (endSel - startSel > kFindSeedMaxBytes)
        return startSel + kFindSeedMaxBytes;
    return endSel;
}

inline void ClampFindSeedText(std::wstring& text)
{
    if (text.size() <= static_cast<std::size_t>(kFindSeedMaxChars))
        return;
    text.resize(static_cast<std::size_t>(kFindSeedMaxChars));
    if (!text.empty() && text.back() >= 0xD800 && text.back() <= 0xDBFF)
        text.pop_back();
}

}
}
