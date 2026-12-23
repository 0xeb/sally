// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// RGB <-> HLS (0..240) as Sally computes it (color.cpp), toolkit-neutral so the Qt frontend
// derives the same colours. Colours are 0x00BBGGRR, as a Win32 COLORREF.
// HSL space see http://en.wikipedia.org/wiki/HSL_color_space
// Routines taken from "How To Converting Colors Between RGB and HLS (HBS)"
//            http://support.microsoft.com/kb/q29240/
// A point of reference for the algorithms is Foley and Van Dam,
// "Fundamentals of Interactive Computer Graphics," Pages 618-19.
// Their algorithm is in floating point. CHART implements a less
// general (hardwired ranges) integral algorithm.
// There are potential round-off errors throughout; ((0.5 + x)/y) without floating point is
// phrased ((x + (y/2))/y).

#include <cstdint>

namespace sally::ui
{
constexpr int ColorHlsMax = 240; // H, L and S vary over 0..ColorHlsMax
constexpr int ColorRgbMax = 255;
// Hue is undefined if Saturation is 0 (grey-scale); this is where the hue scrollbar is set
constexpr int ColorHlsUndefinedHue = ColorHlsMax * 2 / 3;

constexpr std::uint32_t ColorRgb(int r, int g, int b)
{
    return static_cast<std::uint32_t>(r & 0xFF) | (static_cast<std::uint32_t>(g & 0xFF) << 8) |
           (static_cast<std::uint32_t>(b & 0xFF) << 16);
}

inline void ColorRgbToHls(std::uint32_t rgb, std::uint16_t* hue, std::uint16_t* luminance, std::uint16_t* saturation)
{
    const int r = rgb & 0xFF, g = (rgb >> 8) & 0xFF, b = (rgb >> 16) & 0xFF;
    int h, l, s;
    const std::uint16_t cMax = static_cast<std::uint16_t>(r > g ? (r > b ? r : b) : (g > b ? g : b));
    const std::uint16_t cMin = static_cast<std::uint16_t>(r < g ? (r < b ? r : b) : (g < b ? g : b));
    const std::uint16_t cSum = cMax + cMin;
    l = static_cast<std::uint16_t>(((cSum * static_cast<std::uint32_t>(ColorHlsMax)) + ColorRgbMax) / (2 * ColorRgbMax));
    const std::uint16_t cDif = cMax - cMin;
    if (!cDif)
    { // r=g=b --> achromatic case
        s = 0;
        h = ColorHlsUndefinedHue;
    }
    else
    { // chromatic case
        if (l <= (ColorHlsMax / 2))
            s = static_cast<std::uint16_t>(((cDif * static_cast<std::uint32_t>(ColorHlsMax)) + (cSum / 2)) / cSum);
        else
            s = static_cast<std::uint16_t>(static_cast<std::uint32_t>((cDif * static_cast<std::uint32_t>(ColorHlsMax)) +
                                                                      static_cast<std::uint32_t>((2 * ColorRgbMax - cSum) / 2)) /
                                           (2 * ColorRgbMax - cSum));
        const int rDelta = static_cast<int>((((cMax - r) * static_cast<std::uint32_t>(ColorHlsMax / 6)) + (cDif / 2)) / cDif);
        const int gDelta = static_cast<int>((((cMax - g) * static_cast<std::uint32_t>(ColorHlsMax / 6)) + (cDif / 2)) / cDif);
        const int bDelta = static_cast<int>((((cMax - b) * static_cast<std::uint32_t>(ColorHlsMax / 6)) + (cDif / 2)) / cDif);
        if (static_cast<std::uint16_t>(r) == cMax)
            h = bDelta - gDelta;
        else if (static_cast<std::uint16_t>(g) == cMax)
            h = (ColorHlsMax / 3) + rDelta - bDelta;
        else
            h = ((2 * ColorHlsMax) / 3) + gDelta - rDelta;
        if (h < 0)
            h += ColorHlsMax;
        if (h > ColorHlsMax)
            h -= ColorHlsMax;
    }
    *hue = static_cast<std::uint16_t>(h);
    *luminance = static_cast<std::uint16_t>(l);
    *saturation = static_cast<std::uint16_t>(s);
}

// utility routine for ColorHlsToRgb: the r, g or b value from this tridrant
inline std::uint16_t ColorHueToRgb(std::uint16_t n1, std::uint16_t n2, std::uint16_t hue)
{
    if (hue > ColorHlsMax)
        hue -= ColorHlsMax;
    if (hue < (ColorHlsMax / 6))
        return static_cast<std::uint16_t>(n1 + (((n2 - n1) * hue + (ColorHlsMax / 12)) / (ColorHlsMax / 6)));
    if (hue < (ColorHlsMax / 2))
        return n2;
    if (hue < ((ColorHlsMax * 2) / 3))
        return static_cast<std::uint16_t>(n1 + (((n2 - n1) * (((ColorHlsMax * 2) / 3) - hue) + (ColorHlsMax / 12)) / (ColorHlsMax / 6)));
    return n1;
}

inline std::uint32_t ColorHlsToRgb(std::uint16_t hue, std::uint16_t luminance, std::uint16_t saturation)
{
    std::uint16_t r, g, b;
    if (saturation == 0)
    { // achromatic case
        r = g = b = static_cast<std::uint16_t>((luminance * ColorRgbMax) / ColorHlsMax);
        if (hue != ColorHlsUndefinedHue)
            r = g = b = 0;
    }
    else
    { // chromatic case: the magic numbers
        std::uint16_t magic2;
        if (luminance <= (ColorHlsMax / 2))
            magic2 = static_cast<std::uint16_t>((luminance * (ColorHlsMax + saturation) + (ColorHlsMax / 2)) / ColorHlsMax);
        else
            magic2 = static_cast<std::uint16_t>(luminance + saturation - ((luminance * saturation) + (ColorHlsMax / 2)) / ColorHlsMax);
        const std::uint16_t magic1 = static_cast<std::uint16_t>(2 * luminance - magic2);
        r = static_cast<std::uint16_t>(static_cast<std::uint16_t>((ColorHueToRgb(magic1, magic2, static_cast<std::uint16_t>(hue + static_cast<std::uint16_t>(ColorHlsMax / 3))) *
                                                                    static_cast<std::uint32_t>(ColorRgbMax) + (ColorHlsMax / 2))) /
                                       static_cast<std::uint16_t>(ColorHlsMax));
        g = static_cast<std::uint16_t>(static_cast<std::uint16_t>((ColorHueToRgb(magic1, magic2, hue) * static_cast<std::uint32_t>(ColorRgbMax) + (ColorHlsMax / 2))) /
                                       ColorHlsMax);
        b = static_cast<std::uint16_t>(static_cast<std::uint16_t>((ColorHueToRgb(magic1, magic2, static_cast<std::uint16_t>(hue - static_cast<std::uint16_t>(ColorHlsMax / 3))) *
                                                                    static_cast<std::uint32_t>(ColorRgbMax) + (ColorHlsMax / 2))) /
                                       static_cast<std::uint16_t>(ColorHlsMax));
    }
    return ColorRgb(r < ColorRgbMax ? r : ColorRgbMax, g < ColorRgbMax ? g : ColorRgbMax, b < ColorRgbMax ? b : ColorRgbMax);
}

// GetFullRowHighlight: the full-row highlight of a background - a light one a little darker, a
// dark one a little lighter (luminance -20; +40..+20 below the middle).
inline std::uint32_t ColorFullRowHighlight(std::uint32_t background)
{
    std::uint16_t h, l, s;
    ColorRgbToHls(background, &h, &l, &s);
    if (l < 121)
        l = static_cast<std::uint16_t>(l + 20 + 20 * (120 - l) / 120);
    else
        l = static_cast<std::uint16_t>(l - 20);
    return ColorHlsToRgb(h, l, s);
}
// GetHilightColor: a hot item's colour from its text colour ('text') over its background - the
// text lightened over a dark background, else mixed with the background (or black)
inline std::uint32_t ColorHilight(std::uint32_t text, std::uint32_t background)
{
    auto red = [](std::uint32_t c) { return static_cast<unsigned>(c & 0xFF); };
    auto green = [](std::uint32_t c) { return static_cast<unsigned>((c >> 8) & 0xFF); };
    auto blue = [](std::uint32_t c) { return static_cast<unsigned>((c >> 16) & 0xFF); };
    auto gray = [&](std::uint32_t c) {
        const int brightness = (55 * static_cast<int>(red(c)) + 183 * static_cast<int>(green(c)) + 19 * static_cast<int>(blue(c))) / 255;
        return static_cast<std::uint8_t>(brightness > 255 ? 255 : brightness);
    };
    std::uint16_t h1, l1, s1;
    ColorRgbToHls(text, &h1, &l1, &s1);
    const std::uint8_t gray1 = gray(text);
    const std::uint8_t gray2 = gray(background);
    std::uint32_t res = 0;
    if (gray2 < 170 && gray1 <= 220)
    {
        unsigned wantedGray = static_cast<unsigned>(gray1) + 20 + (220 - static_cast<unsigned>(gray1)) / 2;
        if (wantedGray < static_cast<unsigned>(gray2) + 100)
            wantedGray = static_cast<unsigned>(gray2) + 100;
        if (wantedGray > 255)
            wantedGray = 255;
        bool first = true;
        while (first || l1 != 240)
        {
            first = false;
            l1 = static_cast<std::uint16_t>(l1 + 5);
            if (l1 > 240)
                l1 = 240;
            res = ColorHlsToRgb(h1, l1, s1);
            if (static_cast<unsigned>(gray(res)) >= wantedGray)
                break;
        }
    }
    else
    {
        if ((gray1 >= gray2 ? gray1 - gray2 : gray2 - gray1) > 85 || gray2 < 85 || gray1 < 75)
        {
            if (gray1 > gray2)
                res = ColorRgb(static_cast<int>((4 * red(text) + 3 * red(background)) / 7),
                               static_cast<int>((4 * green(text) + 3 * green(background)) / 7),
                               static_cast<int>((4 * blue(text) + 3 * blue(background)) / 7));
            else
                res = ColorRgb(static_cast<int>((red(text) + red(background)) / 2),
                               static_cast<int>((green(text) + green(background)) / 2),
                               static_cast<int>((blue(text) + blue(background)) / 2));
        }
        else
            res = ColorRgb(0, 0, 0);
    }
    return res;
}
}
