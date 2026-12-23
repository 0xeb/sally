// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SALLY_SAL_COLORS_STANDALONE
#include "precomp.h"
#endif
#include "sal_colors.h"
#include "sal_color_ids.h"
#include "common/ui/SchemeColorResolve.h"
#include <array>
#include <cmath>

namespace
{
double HighlightLuminance(COLORREF color)
{
    static const auto linear = []
    {
        std::array<double, 256> table{};
        for (size_t i = 0; i < table.size(); ++i)
        {
            const double channel = i / 255.0;
            table[i] = channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
        }
        return table;
    }();
    return 0.2126 * linear[GetRValue(color)] + 0.7152 * linear[GetGValue(color)] + 0.0722 * linear[GetBValue(color)];
}

bool HighlightHasContrast(COLORREF foreground, double background)
{
    const double luminance = HighlightLuminance(foreground);
    return luminance >= background ? luminance + 0.05 >= 4.5 * (background + 0.05)
                                   : background + 0.05 >= 4.5 * (luminance + 0.05);
}

COLORREF BlendHighlight(COLORREF color, int endpoint, int amount)
{
    return RGB((GetRValue(color) * (255 - amount) + endpoint * amount + 127) / 255,
               (GetGValue(color) * (255 - amount) + endpoint * amount + 127) / 255,
               (GetBValue(color) * (255 - amount) + endpoint * amount + 127) / 255);
}

int HighlightColorDistance(COLORREF first, COLORREF second)
{
    const int r = int(GetRValue(first)) - GetRValue(second);
    const int g = int(GetGValue(first)) - GetGValue(second);
    const int b = int(GetBValue(first)) - GetBValue(second);
    return r * r + g * g + b * b;
}
}

COLORREF ResolveHighlightTextColor(COLORREF foreground, COLORREF background, bool darkMode)
{
    if (!darkMode)
        return foreground;
    const double backgroundLuminance = HighlightLuminance(background);
    if (HighlightHasContrast(foreground, backgroundLuminance))
        return foreground;

    COLORREF best = foreground;
    int bestDistance = 3 * 255 * 255 + 1;
    for (int endpoint : {255, 0})
    {
        if (!HighlightHasContrast(RGB(endpoint, endpoint, endpoint), backgroundLuminance))
            continue;
        int low = 0;
        int high = 255;
        while (high - low > 1)
        {
            const int middle = (low + high) / 2;
            if (HighlightHasContrast(BlendHighlight(foreground, endpoint, middle), backgroundLuminance))
                high = middle;
            else
                low = middle;
        }
        const COLORREF candidate = BlendHighlight(foreground, endpoint, high);
        const int distance = HighlightColorDistance(foreground, candidate);
        if (distance < bestDistance)
        {
            best = candidate;
            bestDistance = distance;
        }
    }
    return best;
}

COLORREF ResolvePanelColor(int colorIndex, DWORD storedColor, bool darkMode, bool customScheme)
{
    return static_cast<COLORREF>(sally::ui::ResolveSchemeColor(colorIndex, storedColor, darkMode, customScheme));
}

void ResolvePanelPalette(const DWORD* stored, DWORD* effective, bool darkMode, bool customScheme)
{
    for (int i = 0; i < NUMBER_OF_COLORS; ++i)
        effective[i] = (stored[i] & 0xff000000) | ResolvePanelColor(i, stored[i], darkMode, customScheme);
}
