// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_ENCODING_DETECTOR_STANDALONE
#include "common/SalWinTypes.h"
#else
#include "precomp.h"
#endif

#include "common/text/EncodingDetector.h"

namespace sally::text
{
namespace
{

struct BomPattern
{
    const std::uint8_t bytes[4];
    std::size_t length;
    Encoding encoding;
    bool supported;
};

const BomPattern kBoms[] = {
    {{0xFF, 0xFE, 0x00, 0x00}, 4, Encoding::LegacyBytes, false},
    {{0x00, 0x00, 0xFE, 0xFF}, 4, Encoding::LegacyBytes, false},
    {{0xEF, 0xBB, 0xBF, 0x00}, 3, Encoding::Utf8, true},
    {{0xFF, 0xFE, 0x00, 0x00}, 2, Encoding::Utf16Le, true},
    {{0xFE, 0xFF, 0x00, 0x00}, 2, Encoding::Utf16Be, true},
};

bool StartsWith(const std::uint8_t* data, std::size_t size, const BomPattern& bom)
{
    if (size < bom.length)
        return false;
    for (std::size_t i = 0; i < bom.length; i++)
        if (data[i] != bom.bytes[i])
            return false;
    return true;
}

std::size_t Utf8SequenceLength(std::uint8_t lead)
{
    if (lead < 0x80)
        return 1;
    if ((lead & 0xE0) == 0xC0)
        return 2;
    if ((lead & 0xF0) == 0xE0)
        return 3;
    if ((lead & 0xF8) == 0xF0)
        return 4;
    return 0;
}

}

bool ValidateUtf8(const std::uint8_t* data, std::size_t size,
                  bool allowTruncatedTail, bool* sawMultiByte)
{
    if (sawMultiByte != nullptr)
        *sawMultiByte = false;
    if (data == nullptr)
        return false;

    std::size_t i = 0;
    while (i < size)
    {
        const std::size_t length = Utf8SequenceLength(data[i]);
        if (length == 0)
            return false;

        if (i + length > size)
        {
            return allowTruncatedTail;
        }

        if (length == 1)
        {
            i++;
            continue;
        }

        for (std::size_t k = 1; k < length; k++)
            if ((data[i + k] & 0xC0) != 0x80)
                return false;

        std::uint32_t scalar = 0;
        switch (length)
        {
        case 2:
            scalar = ((std::uint32_t)(data[i] & 0x1F) << 6) |
                     (std::uint32_t)(data[i + 1] & 0x3F);
            if (scalar < 0x80)
                return false;
            break;
        case 3:
            scalar = ((std::uint32_t)(data[i] & 0x0F) << 12) |
                     ((std::uint32_t)(data[i + 1] & 0x3F) << 6) |
                     (std::uint32_t)(data[i + 2] & 0x3F);
            if (scalar < 0x800)
                return false;
            if (scalar >= 0xD800 && scalar <= 0xDFFF)
                return false;
            break;
        case 4:
            scalar = ((std::uint32_t)(data[i] & 0x07) << 18) |
                     ((std::uint32_t)(data[i + 1] & 0x3F) << 12) |
                     ((std::uint32_t)(data[i + 2] & 0x3F) << 6) |
                     (std::uint32_t)(data[i + 3] & 0x3F);
            if (scalar < 0x10000)
                return false;
            if (scalar > 0x10FFFF)
                return false;
            break;
        default:
            return false;
        }

        if (sawMultiByte != nullptr)
            *sawMultiByte = true;
        i += length;
    }
    return true;
}

bool LooksLikeUtf16(const std::uint8_t* data, std::size_t size, bool bigEndian)
{
    if (data == nullptr || size < 2)
        return false;

    bool expectLowSurrogate = false;
    bool sawAnyUnit = false;
    for (std::size_t i = 0; i + 1 < size; i += 2)
    {
        const std::uint16_t unit = bigEndian
                                       ? (std::uint16_t)((data[i] << 8) | data[i + 1])
                                       : (std::uint16_t)((data[i + 1] << 8) | data[i]);
        sawAnyUnit = true;

        if (unit == 0x0000 || unit == 0xFFFE || unit == 0xFFFF)
            return false;

        const bool isHigh = unit >= 0xD800 && unit <= 0xDBFF;
        const bool isLow = unit >= 0xDC00 && unit <= 0xDFFF;
        if (expectLowSurrogate)
        {
            if (!isLow)
                return false;
            expectLowSurrogate = false;
            continue;
        }
        if (isLow)
            return false;
        if (isHigh)
            expectLowSurrogate = true;
    }

    return sawAnyUnit;
}

DetectionResult Detect(const std::uint8_t* data, std::size_t size,
                       const DetectionOptions& options)
{
    DetectionResult result;
    if (data == nullptr || size == 0)
        return result;

    for (const BomPattern& bom : kBoms)
    {
        if (!StartsWith(data, size, bom))
            continue;
        if (!bom.supported)
        {
            result.encoding = Encoding::LegacyBytes;
            result.confidence = Confidence::Fallback;
            result.textOffset = 0;
            return result;
        }
        result.encoding = bom.encoding;
        result.confidence = Confidence::FromBom;
        result.textOffset = (std::int64_t)bom.length;
        return result;
    }

    const std::size_t window = size < options.scanBudget ? size : options.scanBudget;

    if (options.allowUtf16Heuristic && window >= 4)
    {
        const bool le = LooksLikeUtf16(data, window, false);
        const bool be = LooksLikeUtf16(data, window, true);
        if (le || be)
        {
            std::size_t zerosAtEven = 0;
            std::size_t zerosAtOdd = 0;
            for (std::size_t i = 0; i < window; i++)
            {
                if (data[i] != 0x00)
                    continue;
                if ((i & 1) == 0)
                    zerosAtEven++;
                else
                    zerosAtOdd++;
            }
            const std::size_t zeros = zerosAtEven + zerosAtOdd;
            if (zeros > 0)
            {
                const std::size_t high = zerosAtOdd > zerosAtEven ? zerosAtOdd : zerosAtEven;
                const std::size_t low = zerosAtOdd > zerosAtEven ? zerosAtEven : zerosAtOdd;
                if (high >= 2 && high >= low * 4 && (zerosAtOdd > zerosAtEven ? le : be))
                {
                    result.encoding = zerosAtOdd > zerosAtEven ? Encoding::Utf16Le
                                                               : Encoding::Utf16Be;
                    result.confidence = Confidence::Heuristic;
                    result.textOffset = 0;
                    return result;
                }
            }
        }
    }

    if (options.allowUtf8Heuristic)
    {
        bool sawMultiByte = false;
        if (ValidateUtf8(data, window, options.windowMayEndMidCharacter, &sawMultiByte) &&
            sawMultiByte)
        {
            result.encoding = Encoding::Utf8;
            result.confidence = Confidence::Heuristic;
            result.textOffset = 0;
            return result;
        }
    }

    return result;
}

}
