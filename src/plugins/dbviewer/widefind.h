// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>

namespace sally::dbviewer
{

bool IsWordCharacterWide(wchar_t c);

enum class FindTextDomain
{
    Wide,
    AnsiBytes,
    Utf8Bytes,
};

FindTextDomain ChooseFindTextDomain(bool regularExpression, bool databaseIsUnicode);

bool IsUtf8WordByte(unsigned char b);

int FindWideSubstring(const wchar_t* haystack, std::size_t haystackLen,
                      const wchar_t* needle, std::size_t needleLen,
                      bool caseSensitive, bool wholeWords, int startOffset);

}
