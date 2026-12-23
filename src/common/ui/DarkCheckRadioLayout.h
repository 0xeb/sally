// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/ThemedButtonLayout.h"

#include <algorithm>
#include <cstdint>

struct DarkCheckRadioLayout
{
    ButtonLayoutRect glyph;
    ButtonLayoutRect text;
};

inline DarkCheckRadioLayout DarkCheckRadioLayoutFor(std::uint32_t style, const ButtonLayoutRect& client, int glyphWidth,
                                                    int glyphHeight, int fontHeight, int aveCharWidth)
{
    if (glyphWidth <= 0)
        glyphWidth = (std::max)(12, fontHeight);
    if (glyphHeight <= 0)
        glyphHeight = (std::max)(12, fontHeight);
    const int margin = (std::max)(2, aveCharWidth / 2);
    const int spacing = (std::max)(4, aveCharWidth / 2);
    const int height = client.bottom - client.top;
    const std::uint32_t vertical = style & ButtonStyleVCenter;
    int glyphTop = client.top + (height - glyphHeight) / 2;
    if (vertical == ButtonStyleTop)
        glyphTop = client.top;
    else if (vertical == ButtonStyleBottom)
        glyphTop = client.bottom - glyphHeight;

    DarkCheckRadioLayout l;
    l.glyph.top = glyphTop;
    l.glyph.bottom = glyphTop + glyphHeight;
    l.text = client;
    if ((style & ButtonStyleLeftText) != 0)
    {
        l.glyph.right = client.right - margin;
        l.glyph.left = l.glyph.right - glyphWidth;
        l.text.left = client.left + margin;
        l.text.right = (std::max)(l.text.left, l.glyph.left - spacing);
    }
    else
    {
        l.glyph.left = client.left + margin;
        l.glyph.right = l.glyph.left + glyphWidth;
        l.text.left = (std::min)(client.right, l.glyph.right + spacing);
        l.text.right = client.right - margin;
    }
    return l;
}

inline ButtonLayoutRect DarkCheckRadioFocus(const DarkCheckRadioLayout& l, const ButtonLayoutRect& client)
{
    ButtonLayoutRect focus = l.text;
    if (focus.right <= focus.left || focus.bottom <= focus.top)
        focus = l.glyph;
    focus.left--, focus.top--, focus.right++, focus.bottom++;
    focus.left = (std::max)(focus.left, client.left);
    focus.top = (std::max)(focus.top, client.top);
    focus.right = (std::min)(focus.right, client.right);
    focus.bottom = (std::min)(focus.bottom, client.bottom);
    if (focus.right <= focus.left || focus.bottom <= focus.top)
        return {};
    return focus;
}
