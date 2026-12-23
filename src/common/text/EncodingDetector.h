// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>

#include "common/unicode/ViewerBomText.h"

namespace sally::text
{

using Encoding = Sally::Unicode::BomEncoding;

enum class Confidence
{
    FromBom,
    Heuristic,
    Fallback,
};

struct DetectionResult
{
    Encoding encoding = Encoding::LegacyBytes;
    Confidence confidence = Confidence::Fallback;
    std::int64_t textOffset = 0;

    bool IsDecoded() const { return Sally::Unicode::IsDecodedEncoding(encoding); }
};

struct DetectionOptions
{
    std::size_t scanBudget = 64 * 1024;
    bool allowUtf16Heuristic = true;
    bool allowUtf8Heuristic = true;
    bool windowMayEndMidCharacter = true;
};

DetectionResult Detect(const std::uint8_t* data, std::size_t size,
                       const DetectionOptions& options = DetectionOptions());

bool ValidateUtf8(const std::uint8_t* data, std::size_t size,
                  bool allowTruncatedTail, bool* sawMultiByte = nullptr);

bool LooksLikeUtf16(const std::uint8_t* data, std::size_t size, bool bigEndian);

}
