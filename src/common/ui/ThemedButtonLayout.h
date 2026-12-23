// SPDX-FileCopyrightText: 1993 Johannes Ruscheinski
// SPDX-FileCopyrightText: 1993 David Metcalfe
// SPDX-FileCopyrightText: 1994 Alexandre Julliard
// SPDX-FileCopyrightText: 2008 Reece H. Dunn
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

// The themed check box, radio button and group box as comctl32 v6 lays them out (Wine 11
// dlls/comctl32/button.c: CB_ThemedPaint, GB_ThemedPaint, get_box_rect, BUTTON_PositionRect,
// BUTTON_GetTextMargin) for a text-only button: where the visual style's glyph, the text and the
// focus rectangle go, and where a group box's frame and caption go. Toolkit-neutral: the caller
// measures the text and asks the style for its sizes, then draws.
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

constexpr std::uint32_t ButtonStyleLeftText = 0x00000020; // BS_LEFTTEXT
constexpr std::uint32_t ButtonStyleLeft = 0x00000100;     // BS_LEFT
constexpr std::uint32_t ButtonStyleRight = 0x00000200;    // BS_RIGHT
constexpr std::uint32_t ButtonStyleCenter = 0x00000300;   // BS_CENTER
constexpr std::uint32_t ButtonStyleTop = 0x00000400;      // BS_TOP
constexpr std::uint32_t ButtonStyleBottom = 0x00000800;   // BS_BOTTOM
constexpr std::uint32_t ButtonStyleVCenter = 0x00000C00;  // BS_VCENTER

// BUTTON_PositionRect for a check box's, radio button's or group box's text, with the one-pixel
// text margin a text-only button has; 'groupBox': top aligned unless the style says otherwise
inline ButtonLayoutRect ButtonPositionText(std::uint32_t style, const ButtonLayoutRect& outer, int width, int height,
                                           bool groupBox)
{
    const int margin = 1;
    ButtonLayoutRect inner;
    std::uint32_t horizontal = style & ButtonStyleCenter;
    if (horizontal == 0)
        horizontal = ButtonStyleLeft; // check boxes, radio buttons and group boxes do not centre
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
    ButtonLayoutRect box;   // the style's glyph (BP_CHECKBOX, BP_RADIOBUTTON)
    ButtonLayoutRect text;  // the text, drawn with DrawThemeText
    ButtonLayoutRect focus; // DrawFocusRect when focused
};

// CB_ThemedPaint: 'content' the part's content rectangle within the client, 'boxWidth' and
// 'boxHeight' the glyph's size (GetThemePartSize), 'zeroWidth' the font's width of '0'
// (GetCharWidth), the text's extent (DrawText DT_CALCRECT, single line)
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
    // the text alone (no image): positioned within the label rectangle
    l.text = ButtonPositionText(textStyle, label, textWidth, textHeight, false);
    label = l.text;
    // get_box_rect: beside the text, the box's own height centred on the label's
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
    // the focus around the text, a pixel wider each side, kept within the label rectangle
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
    ButtonLayoutRect frame; // BP_GROUPBOX drawn here (its content left alone)
    ButtonLayoutRect text;  // the caption: its background filled, the text drawn
};

// GB_ThemedPaint: the frame half a line below the top, the caption 7 pixels in (and the text margin)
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
