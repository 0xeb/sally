// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainFramePalette.h"
#include "StatusLinePalette.h"

constexpr int ToolBarImageMargin = 3;
constexpr int ToolBarTextMargin = 3;

struct ToolBarPaddingSpec
{
    int iconLeft = 2;
    int iconRight = 2;
    int buttonIconText = 3;
    int textLeft = 4;
    int textRight = 4;
};

inline ToolBarPaddingSpec UserMenuBarPadding()
{
    ToolBarPaddingSpec padding;
    padding.iconLeft = 2;
    padding.iconRight = 3;
    padding.buttonIconText = 2;
    padding.textRight = 4;
    return padding;
}

inline ToolBarPaddingSpec HotPathsBarPadding()
{
    ToolBarPaddingSpec padding;
    padding.iconLeft = 2;
    padding.iconRight = 3;
    padding.buttonIconText = 2;
    padding.textRight = 4;
    return padding;
}

struct ToolBarItemSpec
{
    bool image = false;
    int imageWidth = 0;
    int imageHeight = 0;
    bool text = false;
    int textWidth = 0;
    int fontHeight = 0;
    bool innerDropDown = false;
    bool outerDropDown = false;
    bool fixedWidth = false;
    int dropDownWidth = 0;
};

struct ToolBarItemLayout
{
    int width = 0;
    int height = 0;
    int iconX = 0;
    int textX = 0;
    int innerX = 0;
    int outerX = 0;
};

inline ToolBarItemLayout ComputeToolBarItem(const ToolBarItemSpec& in, const ToolBarPaddingSpec& p)
{
    ToolBarItemLayout out;
    int width = 1;
    int height = 0;
    if (in.image)
    {
        width += p.iconLeft;
        out.iconX = width;
        width += in.imageWidth + p.iconRight;
        height = height > ToolBarImageMargin + in.imageHeight + ToolBarImageMargin
                     ? height
                     : ToolBarImageMargin + in.imageHeight + ToolBarImageMargin;
    }
    if (in.text)
    {
        if (in.image)
        {
            width -= p.iconRight;
            width += p.buttonIconText;
        }
        else
        {
            width += p.textLeft;
        }
        out.textX = width;
        width += in.textWidth;
        width += in.innerDropDown ? 3 : p.textRight;
        const int textHeight = ToolBarTextMargin + in.fontHeight + ToolBarTextMargin;
        height = height > textHeight ? height : textHeight;
    }
    if (in.innerDropDown)
    {
        out.innerX = width;
        width += in.dropDownWidth + p.textRight;
    }
    width++;
    if (in.outerDropDown)
    {
        if (!in.fixedWidth)
        {
            out.outerX = width + 2;
            width += 2 + in.dropDownWidth + 2;
        }
        else
        {
            out.outerX = width - (2 + in.dropDownWidth + 2);
        }
    }
    out.width = width;
    out.height = height;
    return out;
}

inline int ToolBarNeededHeight(bool text, int fontHeight, bool imageList, int imageHeight, bool icons, int iconSize,
                               int verticalPadding)
{
    int height = 0;
    if (text)
        height = ToolBarTextMargin + fontHeight + ToolBarTextMargin;
    if (imageList && ToolBarImageMargin + imageHeight + ToolBarImageMargin > height)
        height = ToolBarImageMargin + imageHeight + ToolBarImageMargin;
    if (icons && ToolBarImageMargin + iconSize + ToolBarImageMargin > height)
        height = ToolBarImageMargin + iconSize + ToolBarImageMargin;
    return height + 2 * verticalPadding;
}

inline int ToolBarItemTop(int barHeight, int itemHeight)
{
    return (barHeight - itemHeight) / 2;
}

struct ToolBarItemRectangle
{
    int left, top, right, bottom;
};

inline ToolBarItemRectangle ToolBarItemRect(bool vertical, int barWidth, int barHeight, int offset, int width,
                                            int height)
{
    if (vertical)
    {
        const int left = (barWidth - width) / 2;
        return {left, offset, left + width, offset + height};
    }
    const int top = ToolBarItemTop(barHeight, height);
    return {offset, top, offset + width, top + height};
}

inline bool ToolBarItemHit(bool vertical, int barWidth, int barHeight, int offset, int width, int height,
                           bool separator, int x, int y)
{
    if (x < 0 || x > barWidth || y < 0 || y >= barHeight)
        return false;
    if (vertical && separator)
        width = barWidth - 2;
    const ToolBarItemRectangle r = ToolBarItemRect(vertical, barWidth, barHeight, offset, width, height);
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

inline int ToolBarImageY(int itemTop, int itemHeight, int imageHeight, bool pressed)
{
    return itemTop + (itemHeight - imageHeight) / 2 + (pressed ? 1 : 0);
}

struct ToolBarColors
{
    SalRgb Face;
    SalRgb Text;
    SalRgb TextShadow;
    SalRgb TextHilight;
};

constexpr ToolBarColors ToolBarDarkColors = {
    {45, 45, 48},
    {232, 232, 232},
    {90, 90, 90},
    {120, 120, 120},
};

constexpr int ToolBarSeparatorWidth = 6;
constexpr SalRgb ToolBarDarkSeparator = {28, 28, 28};

inline int ToolBarSeparatorX(int separatorWidth)
{
    return separatorWidth / 2 - 1;
}

inline int ToolBarDropDownY(int itemTop, int itemHeight, int arrowHeight)
{
    return 1 + itemTop + (itemHeight - arrowHeight) / 2;
}

inline bool ToolBarImageTransparent(SalRgb pixel, SalRgb transparent, SalRgb face)
{
    auto same = [](SalRgb a, SalRgb b) { return a.R == b.R && a.G == b.G && a.B == b.B; };
    return same(pixel, transparent) || same(pixel, face);
}

inline unsigned char ToolBarGrayImagePixel(SalRgb pixel, SalRgb face)
{
    const unsigned char brightness = static_cast<unsigned char>(StatusLineGray(pixel));
    const float alpha = 0.5f;
    return static_cast<unsigned char>(static_cast<float>(face.R) * alpha + static_cast<float>(brightness) * (1 - alpha));
}

enum class ToolBarFrame
{
    None,
    Raised,
    Sunken,
};

struct ToolBarItemLook
{
    ToolBarFrame body = ToolBarFrame::None;
    ToolBarFrame dropDown = ToolBarFrame::None;
    bool bodyDown = false;
    bool dropDownDown = false;
    bool checked = false;
    bool dither = false;
};

inline ToolBarItemLook ToolBarItemLookFor(bool hot, bool checkedState, bool pressed, bool dropDownPressed, bool grayed,
                                          bool customizing, bool separateDropDown)
{
    ToolBarItemLook look;
    if (grayed || !(hot || checkedState || pressed))
        return look;
    look.bodyDown = !customizing && (pressed || checkedState);
    look.dropDownDown = !customizing && dropDownPressed;
    look.checked = look.bodyDown && checkedState;
    look.dither = look.checked && !hot;
    look.body = look.bodyDown ? ToolBarFrame::Sunken : ToolBarFrame::Raised;
    if (hot && separateDropDown)
        look.dropDown = look.dropDownDown ? ToolBarFrame::Sunken : ToolBarFrame::Raised;
    return look;
}

inline int ToolBarPointerHot(int hit, int down, bool& downPressed)
{
    downPressed = false;
    if (down == -1)
        return hit;
    downPressed = hit == down;
    return downPressed ? down : -1;
}

inline int ToolBarPointerClick(int hit, int down)
{
    return down != -1 && hit == down ? down : -1;
}
