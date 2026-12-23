// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// The Colors page's scheme colours, UI-free (native CCfgPageColors, dialogs_highlight_registry.cpp): the Item combo's
// groups with their up to five colour buttons (Page7Data, moved here), what a button's menu shows checked, rule
// to-custom (a predefined scheme copied into the working colours and Custom selected) and the menu's commands.

#include "../../texts.rh2"
#include "../../sal_color_ids.h"
#include "../ColorSchemes.h"

#include <array>

namespace sally::colors
{

// CFG7F_*: one colour only (the foreground); the foreground / background may be automatic (SCF_DEFAULT)
constexpr unsigned SingleColor = 0x01;
constexpr unsigned AutomaticFgAllowed = 0x02;
constexpr unsigned AutomaticBkAllowed = 0x04;

struct ColorButtonSpec
{
    int label; // the string before the button; 0: no button
    int fg;    // the foreground colour's index (sal_color_ids.h)
    int bk;    // the background colour's index (unused with SingleColor)
    unsigned flags;
};

struct ColorGroupSpec
{
    int label; // the Item combo's string
    std::array<ColorButtonSpec, 5> buttons;
};

constexpr std::array<int, 5> SchemeLabels = {IDS_COLORSCHEME_SALAMANDER, IDS_COLORSCHEME_EXPLORER, IDS_COLORSCHEME_NORTON,
                                              IDS_COLORSCHEME_NAVIGATOR, IDS_COLORSCHEME_CUSTOM};

// Page7Data (dialogs_highlight_registry.cpp:3217-3276)
constexpr std::array<ColorGroupSpec, 7> ColorGroups = {{
    // panel item colors
    {IDS_COLORITEM_PANELITEM,
     {{{IDS_COLORLABEL_NORMAL, ITEM_FG_NORMAL, ITEM_BK_NORMAL, AutomaticFgAllowed | AutomaticBkAllowed},
       {IDS_COLORLABEL_FOCUSED, ITEM_FG_FOCUSED, ITEM_BK_FOCUSED, AutomaticFgAllowed},
       {IDS_COLORLABEL_SELECTED, ITEM_FG_SELECTED, ITEM_BK_SELECTED, AutomaticBkAllowed},
       {IDS_COLORLABEL_FOCUSEDSELECTED, ITEM_FG_FOCSEL, ITEM_BK_FOCSEL, 0},
       {IDS_COLORLABEL_HIGHLIGHTED, ITEM_FG_HIGHLIGHT, ITEM_BK_HIGHLIGHT, AutomaticFgAllowed | AutomaticBkAllowed}}}},
    // pen colors for the frame around an item
    {IDS_COLORITEM_FOCUSEDFRAME,
     {{{IDS_COLORLABEL_ACTIVENORMAL, FOCUS_ACTIVE_NORMAL, 0, SingleColor | AutomaticFgAllowed},
       {IDS_COLORLABEL_ACTIVESELECTED, FOCUS_ACTIVE_SELECTED, 0, SingleColor | AutomaticFgAllowed},
       {IDS_COLORLABEL_INACTIVENORMAL, FOCUS_FG_INACTIVE_NORMAL, FOCUS_BK_INACTIVE_NORMAL, AutomaticBkAllowed},
       {IDS_COLORLABEL_INACTIVESELECTED, FOCUS_FG_INACTIVE_SELECTED, FOCUS_BK_INACTIVE_SELECTED, AutomaticBkAllowed},
       {0, 0, 0, 0}}}},
    // pen colors for the frame around thumbnails
    {IDS_COLORITEM_THUMBNAILFRAME,
     {{{IDS_COLORLABEL_NORMAL, THUMBNAIL_FRAME_NORMAL, 0, SingleColor | AutomaticFgAllowed},
       {IDS_COLORLABEL_FOCUSED, THUMBNAIL_FRAME_FOCUSED, 0, SingleColor | AutomaticFgAllowed},
       {IDS_COLORLABEL_SELECTED, THUMBNAIL_FRAME_SELECTED, 0, SingleColor},
       {IDS_COLORLABEL_FOCUSEDSELECTED, THUMBNAIL_FRAME_FOCSEL, 0, SingleColor},
       {0, 0, 0, 0}}}},
    // colors for icon blending
    {IDS_COLORITEM_BLENDEDICONS,
     {{{IDS_COLORLABEL_SELECTED, ICON_BLEND_SELECTED, 0, SingleColor | AutomaticFgAllowed},
       {IDS_COLORLABEL_FOCUSED, ICON_BLEND_FOCUSED, 0, SingleColor},
       {IDS_COLORLABEL_FOCUSEDSELECTED, ICON_BLEND_FOCSEL, 0, SingleColor},
       {0, 0, 0, 0},
       {0, 0, 0, 0}}}},
    // progress bar colors
    {IDS_COLORITEM_PROGRESS,
     {{{IDS_COLORLABEL_LEFTPART, PROGRESS_FG_SELECTED, PROGRESS_BK_SELECTED, AutomaticFgAllowed | AutomaticBkAllowed},
       {IDS_COLORLABEL_RIGHTPART, PROGRESS_FG_NORMAL, PROGRESS_BK_NORMAL, AutomaticFgAllowed | AutomaticBkAllowed},
       {0, 0, 0, 0},
       {0, 0, 0, 0},
       {0, 0, 0, 0}}}},
    // panel caption colors
    {IDS_COLORITEM_CAPTION,
     {{{IDS_COLORLABEL_ACTIVE, ACTIVE_CAPTION_FG, ACTIVE_CAPTION_BK, AutomaticFgAllowed | AutomaticBkAllowed},
       {IDS_COLORLABEL_INACTIVE, INACTIVE_CAPTION_FG, INACTIVE_CAPTION_BK, AutomaticFgAllowed | AutomaticBkAllowed},
       {0, 0, 0, 0},
       {0, 0, 0, 0},
       {0, 0, 0, 0}}}},
    // hot item colors
    {IDS_COLORITEM_HOT,
     {{{IDS_COLORLABEL_HOTPANEL, HOT_PANEL, 0, SingleColor | AutomaticFgAllowed},
       {IDS_COLORLABEL_HOTACTIVE, HOT_ACTIVE, 0, SingleColor | AutomaticFgAllowed},
       {IDS_COLORLABEL_HOTINACTIVE, HOT_INACTIVE, 0, SingleColor | AutomaticFgAllowed},
       {0, 0, 0, 0},
       {0, 0, 0, 0}}}},
}};

constexpr DWORD AutomaticFlag = 0x01000000; // SCF_DEFAULT in the flag byte

// a scheme colour button's menu (dialogs_highlight_registry.cpp:3689-3700, 3762-3801): a single colour's menu has
// Custom / Automatic; a pair's the same for the text and for the background. The checked one is the colour's
// current kind; "Automatic" is greyed where the item has no automatic colour (CFG7F_DEFFG / CFG7F_DEFBK), also when
// it is the checked one
struct ButtonMenu
{
    bool single;
    bool automaticFg; // "Automatic color (of text)" checked, else "Custom color..."
    bool automaticBk;
    bool automaticFgEnabled; // "Automatic color (of text)" not greyed
    bool automaticBkEnabled;
};

inline ButtonMenu MenuFor(const ColorButtonSpec& button, const DWORD* colors)
{
    ButtonMenu menu{};
    menu.single = (button.flags & SingleColor) != 0;
    menu.automaticFg = (colors[button.fg] & AutomaticFlag) != 0;
    menu.automaticBk = !menu.single && (colors[button.bk] & AutomaticFlag) != 0;
    menu.automaticFgEnabled = (button.flags & AutomaticFgAllowed) != 0;
    menu.automaticBkEnabled = (button.flags & AutomaticBkAllowed) != 0;
    return menu;
}

// rule to-custom: a changed colour under a predefined scheme first copies that scheme into the working colours
// (replacing the custom colours set before) and selects Custom
inline void ToCustom(DWORD& scheme, DWORD* working)
{
    if (const SchemeTable* predefined = PredefinedScheme(scheme))
    {
        for (int i = 0; i < NUMBER_OF_COLORS; i++)
            working[i] = (*predefined)[static_cast<size_t>(i)];
        scheme = 4;
    }
}

enum class ColorCommand
{
    CustomFg = 1,    // "Custom color (of text)...": the colour dialog's RGB, not automatic
    AutomaticFg = 2, // "Automatic color (of text)": the flag set, the RGB kept
    CustomBk = 3,
    AutomaticBk = 4,
};

// the command on the working colours (:3849-3875); 'rgb' the colour dialog's result for the Custom commands
inline void Apply(DWORD* working, const ColorButtonSpec& button, ColorCommand command, DWORD rgb = 0)
{
    const bool fg = command == ColorCommand::CustomFg || command == ColorCommand::AutomaticFg;
    DWORD& color = working[fg ? button.fg : button.bk];
    if (command == ColorCommand::CustomFg || command == ColorCommand::CustomBk)
        color = (rgb & 0x00ffffff) | (color & 0xff000000 & ~AutomaticFlag);
    else
        color |= AutomaticFlag;
}

// A confirmed command on the panel's colours under 'scheme': only a colour that really changes makes the scheme
// Custom, so a cancelled colour dialog or the colour it already has leaves the custom colours as they were. True
// when something changed
inline bool ApplyToScheme(DWORD& scheme, DWORD* working, const ColorButtonSpec& button, ColorCommand command, DWORD rgb = 0)
{
    const SchemeTable* predefined = PredefinedScheme(scheme);
    const bool fg = command == ColorCommand::CustomFg || command == ColorCommand::AutomaticFg;
    const int slot = fg ? button.fg : button.bk;
    const DWORD before = predefined != nullptr ? (*predefined)[static_cast<size_t>(slot)] : working[slot];
    DWORD after = before;
    if (command == ColorCommand::CustomFg || command == ColorCommand::CustomBk)
        after = (rgb & 0x00ffffff) | (before & 0xff000000 & ~AutomaticFlag);
    else
        after |= AutomaticFlag;
    if (after == before)
        return false;
    ToCustom(scheme, working);
    working[slot] = after;
    return true;
}

} // namespace sally::colors
