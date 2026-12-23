// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Sally's PNG images as 32-bit pixels, toolkit-neutral: pnglite decodes, then
// each colour type is expanded as LoadPNGBitmapCreateDIB always has (formerly iconlist.cpp),
// into top-down 0xAARRGGBB words - a 32-bpp DIB section's bytes. Native Sally fills its DIB
// with them; the Qt frontend decodes the toolbar strip with the same code.

#include "../dep/pnglite/pnglite.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// SALPNG_GETALPHA, SALPNG_PREMULTIPLE (spl_gen.h)
constexpr unsigned PngGetAlpha = 0x00000002;
constexpr unsigned PngPremultiply = 0x00000004;

// The size png_get_data needs for 'png''s expanded rows; false for an unknown colour type.
inline bool PngExpandedSize(const png_t& png, unsigned& size)
{
    unsigned bytes = png.width * png.height;
    switch (png.color_type)
    {
    case PNG_GREYSCALE:
    case PNG_INDEXED:
        break;
    case PNG_TRUECOLOR:
        bytes *= 3;
        break;
    case PNG_GREYSCALE_ALPHA:
        bytes *= 2;
        break;
    case PNG_TRUECOLOR_ALPHA:
        bytes *= 4;
        break;
    default:
        return false;
    }
    size = bytes;
    return true;
}

// Expands png_get_data's rows into 'out' (width * height words); false for an unknown colour
// type. 'badIndex' counts palette indices past the palette (those pixels are left as they were).
inline bool PngToPixels(const png_t& png, const unsigned char* buff, unsigned flags, std::uint32_t* out,
                        unsigned& badIndex)
{
    badIndex = 0;
    auto word = [](unsigned alpha, unsigned r, unsigned g, unsigned b) {
        return static_cast<std::uint32_t>(alpha) << 24 | static_cast<std::uint32_t>(r) << 16 |
               static_cast<std::uint32_t>(g) << 8 | static_cast<std::uint32_t>(b);
    };
    const bool getAlpha = (flags & PngGetAlpha) != 0;
    const bool premultiply = (flags & PngPremultiply) != 0;
    for (unsigned row = 0; row < png.height; row++)
    {
        std::uint32_t* dst = out + static_cast<std::size_t>(row) * png.width;
        switch (png.color_type)
        {
        case PNG_GREYSCALE:
        {
            const unsigned char* src = buff + static_cast<std::size_t>(row) * png.width;
            for (unsigned col = 0; col < png.width; col++)
                dst[col] = word(0, src[col], src[col], src[col]);
            break;
        }
        case PNG_GREYSCALE_ALPHA:
        {
            const unsigned char* src = buff + static_cast<std::size_t>(row) * png.width * 2;
            for (unsigned col = 0; col < png.width; col++)
            {
                unsigned char clr = src[2 * col];
                unsigned char alpha = 0;
                if (getAlpha)
                {
                    alpha = src[2 * col + 1];
                    if (premultiply)
                        clr = static_cast<unsigned char>(clr * alpha / 255);
                }
                dst[col] = word(alpha, clr, clr, clr);
            }
            break;
        }
        case PNG_TRUECOLOR:
        {
            const unsigned char* src = buff + static_cast<std::size_t>(row) * png.width * 3;
            for (unsigned col = 0; col < png.width; col++)
                dst[col] = word(0, src[3 * col], src[3 * col + 1], src[3 * col + 2]);
            break;
        }
        case PNG_TRUECOLOR_ALPHA:
        {
            const unsigned char* src = buff + static_cast<std::size_t>(row) * png.width * 4;
            for (unsigned col = 0; col < png.width; col++)
            {
                unsigned char r = src[4 * col], g = src[4 * col + 1], b = src[4 * col + 2];
                unsigned char alpha = 0;
                if (getAlpha)
                {
                    alpha = src[4 * col + 3];
                    if (premultiply)
                    {
                        r = static_cast<unsigned char>(r * alpha / 255);
                        g = static_cast<unsigned char>(g * alpha / 255);
                        b = static_cast<unsigned char>(b * alpha / 255);
                    }
                }
                dst[col] = word(alpha, r, g, b);
            }
            break;
        }
        case PNG_INDEXED:
        {
            const unsigned char* src = buff + static_cast<std::size_t>(row) * png.width;
            for (unsigned col = 0; col < png.width; col++)
            {
                const unsigned index = src[col];
                if (index * 3 + 2 >= png.palettelen)
                {
                    badIndex++;
                    continue;
                }
                unsigned char r = png.palette[index * 3], g = png.palette[index * 3 + 1], b = png.palette[index * 3 + 2];
                unsigned char alpha = 0;
                if (getAlpha)
                {
                    if (index < png.transparencylen)
                    {
                        alpha = png.transparency[index];
                        if (premultiply)
                        {
                            r = static_cast<unsigned char>(r * alpha / 255);
                            g = static_cast<unsigned char>(g * alpha / 255);
                            b = static_cast<unsigned char>(b * alpha / 255);
                        }
                    }
                    else
                    {
                        alpha = 255;
                    }
                }
                dst[col] = word(alpha, r, g, b);
            }
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

// A whole PNG file in memory to pixels (LoadRawPNGBitmap's decoding); false when it cannot be
// read.
inline bool DecodePngPixels(const void* data, std::size_t size, unsigned flags, int& width, int& height,
                            std::vector<std::uint32_t>& pixels)
{
    struct Reader
    {
        const unsigned char* at;
        static unsigned Read(void* output, size_t bytes, size_t count, void* user)
        {
            Reader* self = static_cast<Reader*>(user);
            if (output != nullptr)
                std::memcpy(output, self->at, bytes * count);
            self->at += bytes * count;
            return static_cast<unsigned>(bytes * count);
        }
    };
    (void)size;
    png_init(0, 0);
    png_t png;
    Reader reader{static_cast<const unsigned char*>(data)};
    if (png_open(&png, &Reader::Read, &reader) < 0)
        return false;
    unsigned bytes = 0;
    if (!PngExpandedSize(png, bytes))
        return false;
    std::vector<unsigned char> buff(bytes + 1);
    if (png_get_data(&png, buff.data()) < 0)
        return false;
    width = static_cast<int>(png.width);
    height = static_cast<int>(png.height);
    pixels.assign(static_cast<std::size_t>(png.width) * png.height, 0);
    unsigned badIndex = 0;
    const bool known = PngToPixels(png, buff.data(), flags, pixels.data(), badIndex);
    png_free_data(&png);
    return known;
}
