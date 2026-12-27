// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "picture_codec.h"

#include <algorithm>
#include <cmath>
#include <new>
#include <stdexcept>

namespace pictview
{
namespace portable
{

bool Limits::Allow(uint32_t width, uint32_t height) const
{
    return width != 0 && height != 0 && width <= MaxWidth && height <= MaxHeight &&
           static_cast<uint64_t>(width) * height <= MaxPixels;
}

Status Pixels::Allocate(uint32_t width, uint32_t height)
{
    try
    {
        Bgra.assign(static_cast<size_t>(width) * height * 4, 0);
    }
    catch (const std::bad_alloc&)
    {
        return Status::OutOfMemory;
    }
    catch (const std::length_error&)
    {
        return Status::OutOfMemory;
    }
    Width = width;
    Height = height;
    Indices.clear();
    return Status::Ok;
}

void Unpremultiply(std::vector<uint8_t>& bgra)
{
    for (size_t i = 0; i + 3 < bgra.size(); i += 4)
    {
        const unsigned alpha = bgra[i + 3];
        if (alpha == 0 || alpha == 255)
            continue;
        for (size_t c = 0; c < 3; ++c)
            bgra[i + c] = static_cast<uint8_t>(std::min(255u, (bgra[i + c] * 255u + alpha / 2) / alpha));
    }
}

uint8_t LinearToByte(float value)
{
    if (!(value > 0.0f))
        return 0;
    if (value >= 1.0f)
        return 255;
    const float curved = value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
    return static_cast<uint8_t>(curved * 255.0f + 0.5f);
}

bool ReadTiffFacts(const uint8_t* block, size_t size, uint32_t directory, TiffFacts& facts)
{
    if (size < 8 || (block[0] != 'I' && block[0] != 'M') || block[1] != block[0])
        return false;
    const bool big = block[0] == 'M';
    auto u16 = [&](size_t at) { return big ? (uint32_t(block[at]) << 8) | block[at + 1] : Le16(block + at); };
    auto u32 = [&](size_t at) { return big ? (u16(at) << 16) | u16(at + 2) : Le32(block + at); };
    const size_t at = directory != 0 ? directory : u32(4);
    if (at > size - 2)
        return false;
    const uint32_t count = u16(at);
    double x = 0.0;
    double y = 0.0;
    uint32_t unit = 2;
    for (uint32_t i = 0; i < count; ++i)
    {
        const size_t entry = at + 2 + static_cast<size_t>(i) * 12;
        if (entry > size - 8 || entry + 12 > size)
            break;
        const uint32_t tag = u16(entry);
        const uint32_t type = u16(entry + 2);
        if (tag == 274 && type == 3)
        {
            const uint32_t value = u16(entry + 8);
            if (value >= 1 && value <= 8)
                facts.Orientation = static_cast<int>(value);
        }
        else if ((tag == 282 || tag == 283) && type == 5)
        {
            const size_t value = u32(entry + 8);
            if (value <= size - 8 && u32(value + 4) != 0)
                (tag == 282 ? x : y) = static_cast<double>(u32(value)) / u32(value + 4);
        }
        else if (tag == 296 && type == 3)
        {
            unit = u16(entry + 8);
        }
    }
    if (unit == 2 || unit == 3)
    {
        facts.DpiX = unit == 3 ? x * 2.54 : x;
        facts.DpiY = unit == 3 ? y * 2.54 : y;
    }
    return true;
}

}
}
