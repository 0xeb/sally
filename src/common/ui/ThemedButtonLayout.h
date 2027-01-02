// SPDX-FileCopyrightText: 1993 Johannes Ruscheinski
// SPDX-FileCopyrightText: 1993 David Metcalfe
// SPDX-FileCopyrightText: 1994 Alexandre Julliard
// SPDX-FileCopyrightText: 2008 Reece H. Dunn
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later

#pragma once

#include <cstdint>

struct ButtonLayoutRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
    int Width() const { return right - left; }
    int Height() const { return bottom - top; }
    bool operator==(const ButtonLayoutRect& o) const
    {
        return left == o.left && top == o.top && right == o.right && bottom == o.bottom;
    }
};

constexpr std::uint32_t ButtonStyleLeftText = 0x00000020;
constexpr std::uint32_t ButtonStyleLeft = 0x00000100;
constexpr std::uint32_t ButtonStyleRight = 0x00000200;
constexpr std::uint32_t ButtonStyleCenter = 0x00000300;
constexpr std::uint32_t ButtonStyleTop = 0x00000400;
constexpr std::uint32_t ButtonStyleBottom = 0x00000800;
constexpr std::uint32_t ButtonStyleVCenter = 0x00000C00;

inline ButtonLayoutRect ButtonPositionText(std::uint32_t style, const ButtonLayoutRect& outer, int width, int height,
                                           bool groupBox)
{
    const int margin = 1;
    ButtonLayoutRect inner;
    std::uint32_t horizontal = style & ButtonStyleCenter;
    if (horizontal == 0)
        horizontal = ButtonStyleLeft;
    std::uint32_t vertical = style & ButtonStyleVCenter;
    if (vertical == 0 && groupBox)
        vertical = ButtonStyleTop;
    switch (horizontal)
    {
    case ButtonStyleCenter:
        inner.left = outer.left + (outer.Width() - width + margin - margin) / 2;
        break;
    case ButtonStyleRight:
        inner.left = outer.right - margin - width;
        break;
    default:
        inner.left = outer.left + margin;
        break;
    }
    inner.right = inner.left + width;
    switch (vertical)
    {
    case ButtonStyleTop:
        inner.top = outer.top + margin;
        break;
    case ButtonStyleBottom:
        inner.top = outer.bottom - margin - height;
        break;
    default:
        inner.top = outer.top + (outer.Height() - height + margin - margin) / 2;
        break;
    }
    inner.bottom = inner.top + height;
    return inner;
}

struct ThemedCheckLayout
{
    ButtonLayoutRect box;
    ButtonLayoutRect text;
    ButtonLayoutRect focus;
};

inline ThemedCheckLayout ThemedCheckButtonLayout(std::uint32_t style, bool exRight, const ButtonLayoutRect& content,
                                                 int boxWidth, int boxHeight, int zeroWidth, int textWidth,
                                                 int textHeight)
{
    ThemedCheckLayout l;
    const int textOffset = zeroWidth / 2;
    const bool textLeft = (style & ButtonStyleLeftText) != 0 || exRight;
    ButtonLayoutRect label = content;
    if (textLeft)
        label.right -= boxWidth + textOffset;
    else
        label.left += boxWidth + textOffset;
    const ButtonLayoutRect oldLabel = label;
    std::uint32_t textStyle = style;
    if (exRight)
        textStyle |= ButtonStyleRight;
    l.text = ButtonPositionText(textStyle, label, textWidth, textHeight, false);
    label = l.text;
    ButtonLayoutRect box = content;
    if (textLeft)
        box.left = box.right - boxWidth;
    else
        box.right = box.left + boxWidth;
    box.top = label.top;
    box.bottom = label.bottom;
    const int delta = box.Height() - boxHeight;
    const std::uint32_t vertical = style & ButtonStyleVCenter;
    if (vertical == ButtonStyleTop)
    {
        if (delta <= 0)
            box.top -= -delta / 2 + 1;
        box.bottom = box.top + boxHeight;
    }
    else if (vertical == ButtonStyleBottom)
    {
        if (delta <= 0)
            box.bottom += -delta / 2 + 1;
        box.top = box.bottom - boxHeight;
    }
    else if (delta > 0)
    {
        box.bottom -= delta / 2 + 1;
        box.top = box.bottom - boxHeight;
    }
    else if (delta < 0)
    {
        box.top -= -delta / 2 + 1;
        box.bottom = box.top + boxHeight;
    }
    l.box = box;
    ButtonLayoutRect focus = label;
    focus.left--;
    focus.right++;
    focus.left = focus.left > oldLabel.left ? focus.left : oldLabel.left;
    focus.top = focus.top > oldLabel.top ? focus.top : oldLabel.top;
    focus.right = focus.right < oldLabel.right ? focus.right : oldLabel.right;
    focus.bottom = focus.bottom < oldLabel.bottom ? focus.bottom : oldLabel.bottom;
    l.focus = focus;
    return l;
}

struct ThemedGroupBoxLayout
{
    ButtonLayoutRect frame;
    ButtonLayoutRect text;
};

inline ThemedGroupBoxLayout ThemedGroupBoxLayoutFor(std::uint32_t style, const ButtonLayoutRect& client, int fontHeight,
                                                    int textWidth, int textHeight)
{
    ThemedGroupBoxLayout l;
    l.frame = client;
    l.frame.top += fontHeight / 2 - 1;
    ButtonLayoutRect label = client;
    label.left += 7;
    label.right -= 7;
    label.top -= 1;
    label.bottom += 1;
    l.text = ButtonPositionText(style, label, textWidth, textHeight, true);
    return l;
}
