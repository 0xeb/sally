// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

struct SalIconPixels
{
    int size = 0;
    std::vector<std::uint32_t> argb;
    std::vector<std::uint8_t> mask;

    bool IsValid() const { return size > 0 && argb.size() == static_cast<std::size_t>(size) * size; }
    bool HasAlpha() const
    {
        for (std::uint32_t p : argb)
            if ((p >> 24) != 0)
                return true;
        return false;
    }
};

inline bool FindIcoFrame(const unsigned char* data, std::size_t length, int wanted, std::size_t& offset,
                         std::size_t& size, int* bppOut = nullptr, std::size_t* colorsOut = nullptr)
{
    auto u16 = [&](std::size_t at) { return static_cast<unsigned>(data[at] | data[at + 1] << 8); };
    auto u32 = [&](std::size_t at) { return static_cast<std::uint32_t>(u16(at) | u16(at + 2) << 16); };
    if (length < 6 || u16(0) != 0 || u16(2) != 1)
        return false;
    const unsigned count = u16(4);
    bool found = false;
    int bestBpp = 0;
    for (unsigned i = 0; i < count; i++)
    {
        const std::size_t entry = 6 + 16 * static_cast<std::size_t>(i);
        if (entry + 16 > length)
            return found;
        const int width = data[entry] == 0 ? 256 : data[entry];
        const std::uint32_t bytes = u32(entry + 8), at = u32(entry + 12);
        if (width != wanted || at > length || bytes > length - at || bytes < 40)
            continue;
        const int bpp = static_cast<int>(u16(at + 14));
        if (u32(at) != 40 || static_cast<int>(u32(at + 4)) != wanted || u32(at + 16) != 0 ||
            (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32))
            continue;
        const std::size_t colors = bpp <= 8 ? (u32(at + 32) != 0 ? u32(at + 32) : (1u << bpp)) : 0;
        const std::size_t colorStride = static_cast<std::size_t>((wanted * bpp + 31) / 32) * 4;
        const std::size_t maskStride = static_cast<std::size_t>((wanted + 31) / 32) * 4;
        if (40 + colors * 4 + (colorStride + maskStride) * wanted > bytes || bpp <= bestBpp)
            continue;
        offset = at;
        size = bytes;
        bestBpp = bpp;
        if (bppOut != nullptr)
            *bppOut = bpp;
        if (colorsOut != nullptr)
            *colorsOut = colors;
        found = true;
    }
    return found;
}

inline bool ReadIcoFrame(const unsigned char* data, std::size_t length, int wanted, SalIconPixels& icon)
{
    std::size_t h = 0, bytes = 0, colors = 0;
    int bpp = 0;
    if (!FindIcoFrame(data, length, wanted, h, bytes, &bpp, &colors))
        return false;
    const std::size_t palette = h + 40;
    const std::size_t bits = palette + colors * 4;
    const std::size_t colorStride = static_cast<std::size_t>((wanted * bpp + 31) / 32) * 4;
    const std::size_t maskStride = static_cast<std::size_t>((wanted + 31) / 32) * 4;
    const std::size_t maskBits = bits + colorStride * wanted;
    icon.size = wanted;
    icon.argb.assign(static_cast<std::size_t>(wanted) * wanted, 0);
    icon.mask.assign(static_cast<std::size_t>(wanted) * wanted, 0);
    for (int y = 0; y < wanted; y++)
    {
        const std::size_t row = bits + static_cast<std::size_t>(wanted - 1 - y) * colorStride;
        const std::size_t maskRow = maskBits + static_cast<std::size_t>(wanted - 1 - y) * maskStride;
        for (int x = 0; x < wanted; x++)
        {
            std::uint32_t argb = 0;
            if (bpp == 32)
            {
                const unsigned char* p = data + row + static_cast<std::size_t>(x) * 4;
                argb = static_cast<std::uint32_t>(p[3]) << 24 | p[2] << 16 | p[1] << 8 | p[0];
            }
            else if (bpp == 24)
            {
                const unsigned char* p = data + row + static_cast<std::size_t>(x) * 3;
                argb = static_cast<std::uint32_t>(p[2]) << 16 | p[1] << 8 | p[0];
            }
            else
            {
                const std::size_t bit = static_cast<std::size_t>(x) * bpp;
                const unsigned byte = data[row + bit / 8];
                const unsigned index = (byte >> (8 - bpp - bit % 8)) & ((1u << bpp) - 1);
                if (index < colors)
                {
                    const unsigned char* q = data + palette + index * 4;
                    argb = static_cast<std::uint32_t>(q[2]) << 16 | q[1] << 8 | q[0];
                }
            }
            icon.argb[static_cast<std::size_t>(y) * wanted + x] = argb;
            icon.mask[static_cast<std::size_t>(y) * wanted + x] = (data[maskRow + x / 8] >> (7 - x % 8)) & 1;
        }
    }
    return true;
}
