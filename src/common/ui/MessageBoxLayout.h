// SPDX-FileCopyrightText: Wine Project Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

// A message box laid out as Wine's MessageBox lays one out (dlls/user32/msgbox.c, MSGBOX_OnInit),
// toolkit-neutral and in client pixels: the icon at the template's left, the text beside it
// (wrapped at the template's width), the buttons in one row below, each as wide as the widest
// caption doubled. Where native Sally runs under Wine its message boxes look like this; the Qt
// frontend lays its own out the same way.

#include <algorithm>

struct MessageBoxRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

struct MessageBoxInput
{
    int iconLeft = 0;   // the template's icon position (MSGBOX_IDICON's left), in pixels
    int iconWidth = 0;  // the icon's size; 0 x 0 without an icon
    int iconHeight = 0;
    int buttons = 1;          // how many buttons show
    int buttonTextWidth = 1;  // the widest caption's DT_CALCRECT width (at least 1)
    int buttonTextHeight = 1; // the tallest caption's height (at least 1)
    int textWidth = 0;        // the message's DT_CALCRECT | DT_WORDBREAK size at the text
    int textHeight = 0;       // control's width
    int borderWidth = 0;      // the window's width less the client's (the frame's two sides)
};

struct MessageBoxLayout
{
    int clientWidth = 0;
    int clientHeight = 0;
    MessageBoxRect icon;
    MessageBoxRect text;
    int buttonWidth = 0, buttonHeight = 0, buttonSpace = 0;
    int buttonsLeft = 0; // the first button's left; each next one buttonWidth + buttonSpace on
    int buttonsTop = 0;
};

inline MessageBoxLayout LayoutMessageBox(const MessageBoxInput& in)
{
    MessageBoxLayout out;
    int bw = std::max(in.buttonTextWidth, 1), bh = std::max(in.buttonTextHeight, 1);
    bw = std::max(bw, bh * 2);
    bh = bh * 2; // the buttons' white space
    bw = bw * 2;
    const int bspace = bw / 3;
    int tleft = in.iconLeft;
    if (in.iconWidth != 0)
        tleft += in.iconLeft + in.iconWidth;
    const int twidth = std::max((bw + bspace) * in.buttons + bspace - tleft, in.textWidth);
    const int theight = in.textHeight;
    const int tiheight = 16 + std::max(in.iconHeight, theight);
    out.clientWidth = tleft + twidth + in.iconLeft;
    out.clientHeight = 8 + tiheight + bh;
    const int iconTop = (tiheight - in.iconHeight) / 2;
    out.icon = {in.iconLeft, iconTop, in.iconLeft + in.iconWidth, iconTop + in.iconHeight};
    const int textTop = (tiheight - theight) / 2;
    out.text = {tleft, textTop, tleft + twidth, textTop + theight};
    out.buttonWidth = bw;
    out.buttonHeight = bh;
    out.buttonSpace = bspace;
    // Wine centres the row in the window's width (the client's and the frame's), then places it
    // in the client: the row sits half the frame's width right of the client's centre
    out.buttonsLeft = (out.clientWidth + in.borderWidth - (bw + bspace) * in.buttons + bspace) / 2;
    out.buttonsTop = tiheight;
    return out;
}
