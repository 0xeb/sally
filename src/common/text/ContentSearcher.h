// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "common/text/CaseFolding.h"
#include "common/text/EncodingDetector.h"

namespace sally::text
{

enum class SearchOutcome
{
    Found,
    NotFound,
    NoMatchPossible,
};

struct SearchOptions
{
    bool caseSensitive = false;
    bool wholeWords = false;
    DetectionOptions detection;
};

struct SearchResult
{
    SearchOutcome outcome = SearchOutcome::NotFound;
    std::int64_t rawOffset = 0;
    Encoding encoding = Encoding::LegacyBytes;

    bool found() const { return outcome == SearchOutcome::Found; }
};

SearchResult SearchContent(const std::uint8_t* content, std::size_t contentSize,
                           const std::wstring& needle,
                           const SearchOptions& options = SearchOptions());

bool NeedleIsRepresentableInAnsi(const std::wstring& needle, std::string* ansiOut = nullptr);

bool IsWordCharacterW(wchar_t c);

}
