// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A dialog template laid out in pixels, toolkit-neutral: the dialog base units from the dialog
// font, each template rectangle mapped field by field from dialog units (x and cx in quarters of
// the base width, y and cy in eighths of the base height, MulDiv's rounding) and the client size;
// where the dialog lands is CenterWindow.h. Windows and Wine lay out native's dialogs themselves;
// frontends that build dialogs from the language catalogs use this.

#include "../lang/LanguageCatalog.h"
#include "../lang/WindowStyleNames.h"
#include "CenterWindow.h"
#include "DialogKeys.h"

#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

struct DialogBaseUnits
{
    int x = 0; // the average character width
    int y = 0; // the font's height (tmHeight)
};

// GdiGetCharDimensions: half of the width of "A..Za..z" over 26, rounded; the height as is
inline DialogBaseUnits DialogBaseUnitsFromFont(int alphabetWidth, int textHeight)
{
    return {(alphabetWidth / 26 + 1) / 2, textHeight};
}

// MulDiv: number * numerator / denominator, rounding halves away from zero
inline int DialogMulDiv(int number, int numerator, int denominator)
{
    if (denominator == 0)
        return -1;
    const long long product = static_cast<long long>(number) * numerator;
    const long long half = std::llabs(static_cast<long long>(denominator)) / 2;
    const bool negative = (product < 0) != (denominator < 0);
    const long long magnitude = (std::llabs(product) + half) / std::llabs(static_cast<long long>(denominator));
    return static_cast<int>(negative ? -magnitude : magnitude);
}

struct DialogPixelRect
{
    int x = 0, y = 0, cx = 0, cy = 0;
};

inline DialogPixelRect DialogUnitsToPixels(const SalLangRect& r, DialogBaseUnits base)
{
    return {DialogMulDiv(r.X, base.x, 4), DialogMulDiv(r.Y, base.y, 8), DialogMulDiv(r.Cx, base.x, 4),
            DialogMulDiv(r.Cy, base.y, 8)};
}

struct DialogControlLayout
{
    const SalLangControl* control = nullptr;
    uint32_t style = 0;
    uint32_t exStyle = 0;
    DialogPixelRect rect; // in the client; a drop-down combo's visible part
    int dropHeight = 0;   // a combo box: the template's height, the list's room included; else 0
};

struct DialogLayout
{
    int clientWidth = 0;
    int clientHeight = 0;
    uint32_t style = 0;
    uint32_t exStyle = 0;
    std::vector<DialogControlLayout> controls; // the template's order (the tab and z order)
};

inline bool DialogIsComboBox(const SalLangControl& c)
{
    return c.Class == L"ComboBox" || c.Class == L"combobox";
}

// The template in pixels. 'comboHeight' is a drop-down combo box's visible height, which the combo
// takes from its font (the edit's text height plus its borders) rather than from the template.
inline DialogLayout DialogLayoutFromTemplate(const SalLangDialog& d, DialogBaseUnits base, int comboHeight)
{
    DialogLayout layout;
    layout.clientWidth = DialogMulDiv(d.Rect.Cx, base.x, 4);
    layout.clientHeight = DialogMulDiv(d.Rect.Cy, base.y, 8);
    SalWindowStyleValue(d.Style, layout.style);
    SalWindowStyleValue(d.ExStyle, layout.exStyle);
    layout.controls.reserve(d.Controls.size());
    for (const SalLangControl& c : d.Controls)
    {
        DialogControlLayout item;
        item.control = &c;
        SalWindowStyleValue(c.Style, item.style);
        SalWindowStyleValue(c.ExStyle, item.exStyle);
        item.rect = DialogUnitsToPixels(c.Rect, base);
        // the static's WM_NCCREATE: an etched line takes WS_EX_STATICEDGE and is sized to that edge
        // around an empty client (AdjustWindowRectEx): two pixels across, its length two longer
        const uint32_t staticType = item.style & 0x1F;
        if (c.Class == L"Static" && (staticType == 0x10 || staticType == 0x11)) // SS_ETCHEDHORZ, SS_ETCHEDVERT
        {
            item.exStyle |= 0x00020000; // WS_EX_STATICEDGE
            if (staticType == 0x10)
            {
                item.rect.cx += 2;
                item.rect.cy = 2;
            }
            else
            {
                item.rect.cx = 2;
                item.rect.cy += 2;
            }
        }
        const uint32_t comboType = item.style & 0x3; // CBS_SIMPLE 1, CBS_DROPDOWN 2, CBS_DROPDOWNLIST 3
        if (DialogIsComboBox(c) && comboType >= 2)
        {
            item.dropHeight = item.rect.cy;
            item.rect.cy = comboHeight;
        }
        layout.controls.push_back(item);
    }
    return layout;
}

// What the dialog manager takes a template control for
inline DialogControlKind DialogKindOf(const SalLangControl& c, uint32_t style)
{
    if (c.Class == L"Static")
        return DialogControlKind::Static;
    if (c.Class == L"Button")
    {
        switch (style & 0xF)
        {
        case 0x0: // BS_PUSHBUTTON
        case 0x1: // BS_DEFPUSHBUTTON
            return DialogControlKind::PushButton;
        case 0x7: // BS_GROUPBOX
            return DialogControlKind::GroupBox;
        case 0x2: // BS_CHECKBOX
        case 0x3: // BS_AUTOCHECKBOX
        case 0x4: // BS_RADIOBUTTON
        case 0x5: // BS_3STATE
        case 0x6: // BS_AUTO3STATE
        case 0x9: // BS_AUTORADIOBUTTON
            return DialogControlKind::CheckButton;
        default:
            return DialogControlKind::Other;
        }
    }
    if (c.Class == L"Edit" || DialogIsComboBox(c) || c.Class == L"ListBox" || c.Class == L"SysListView32" ||
        c.Class == L"SysTreeView32" || c.Class == L"SysDateTimePick32" || c.Class == L"msctls_hotkey32")
        return DialogControlKind::Input;
    return DialogControlKind::Other;
}

// The keyboard's view of a laid-out template, before the controls report their own wishes
// (an input takes the arrows and characters; the frontend adjusts the rest, such as a link in its
// hint mode or a combo box with its list open)
inline std::vector<DialogKeyControl> DialogKeyControlsFrom(const DialogLayout& layout)
{
    std::vector<DialogKeyControl> keys;
    keys.reserve(layout.controls.size());
    for (const DialogControlLayout& item : layout.controls)
    {
        DialogKeyControl k;
        k.id = item.control->Id;
        k.style = item.style;
        k.kind = DialogKindOf(*item.control, item.style);
        k.text = item.control->Text.c_str();
        k.visible = (item.style & 0x10000000) != 0; // WS_VISIBLE
        k.enabled = (item.style & 0x08000000) == 0; // WS_DISABLED
        k.wantsArrows = k.wantsChars = k.kind == DialogControlKind::Input;
        keys.push_back(k);
    }
    return keys;
}

// DrawText's lines (DT_WORDBREAK): a CR, an LF or CR LF ends one; a break at the end opens none.
// The words' own wrap at the control's width comes later.
inline std::vector<std::wstring> DialogTextLines(const std::wstring& text)
{
    std::vector<std::wstring> lines(1);
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == L'\r' || text[i] == L'\n')
        {
            if (text[i] == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n')
                i++;
            if (i + 1 < text.size())
                lines.emplace_back();
            continue;
        }
        lines.back() += text[i];
    }
    return lines;
}

// ArrangeHorizontalLines (CCommonDialog::NotifDlgJustCreated, every Sally dialog): an etched
// horizontal line with a label before it on its row - a left-aligned static (or a check box or radio
// button) beginning before the line and ending before its end - gets the label's width cut to its
// text and a space, the line moved to start two spaces after the text; a label ending more than five
// spaces before the line is left alone. 'textWidth' is DrawText(DT_CALCRECT | DT_SINGLELINE) of a
// label (its prefixes processed unless 'noPrefix'), 'spaceWidth' a space's extent, 'boxSize' a check
// box's symbol (16 below 125 % DPI).
inline void DialogArrangeHorizontalLines(DialogLayout& layout, const std::function<int(const std::wstring&, bool)>& textWidth,
                                         int spaceWidth, int boxSize = 16)
{
    for (DialogControlLayout& line : layout.controls)
    {
        if (line.control == nullptr || line.control->Class != L"Static" || (line.style & 0x1F) != 0x10) // SS_ETCHEDHORZ
            continue;
        const DialogPixelRect lr = line.rect;
        DialogControlLayout* label = nullptr;
        bool checkOrRadio = false, noPrefix = false, more = false;
        for (DialogControlLayout& c : layout.controls)
        {
            if (&c == &line || c.control == nullptr)
                continue;
            const DialogPixelRect r = c.rect;
            if (!(r.y <= lr.y && r.y + r.cy >= lr.y + lr.cy && r.x < lr.x && r.x + r.cx < lr.x + lr.cx))
                continue;
            const uint32_t type = c.style & 0x1F;
            bool candidate = false, isButton = false;
            if (c.control->Class == L"Static")
                candidate = type == 0x0 || type == 0xB || type == 0xC; // SS_LEFT, SS_SIMPLE, SS_LEFTNOWORDWRAP
            else if (c.control->Class == L"Button")
            {
                const uint32_t bs = c.style & 0xF;
                candidate = (bs == 2 || bs == 3 || bs == 5 || bs == 6 || bs == 4 || bs == 9) && (c.style & 0x1000) == 0; // check, radio; not BS_PUSHLIKE
                isButton = true;
            }
            if (!candidate)
                continue;
            if (label != nullptr)
                more = true;
            else
            {
                label = &c;
                checkOrRadio = isButton;
                noPrefix = !isButton && (c.style & 0x80) != 0; // SS_NOPREFIX
            }
        }
        if (label == nullptr || more)
            continue;
        std::wstring text = label->control->Text;
        if (!text.empty() && text.back() == L' ')
            text.pop_back();
        const int txt = textWidth(text, noPrefix);
        DialogPixelRect& r = label->rect;
        if (r.x + r.cx + 5 * spaceWidth < lr.x)
            continue; // the line begins more than five spaces behind its label
        const int box = checkOrRadio ? boxSize : 0;
        const int start = r.x + box + txt + 2 * spaceWidth;
        if (lr.x + lr.cx > start)
        {
            r.cx = box + txt + spaceWidth;
            line.rect.x = start;
            line.rect.cx = lr.x + lr.cx - start;
        }
    }
    // the check boxes and radio buttons used as labels on group boxes: each one alone on its group
    // box's top line, as wide as its box, its text and two spaces
    for (DialogControlLayout& group : layout.controls)
    {
        if (group.control == nullptr || group.control->Class != L"Button" || (group.style & 0xF) != 0x7) // BS_GROUPBOX
            continue;
        const DialogPixelRect gr = group.rect;
        DialogControlLayout* label = nullptr;
        bool more = false;
        for (DialogControlLayout& c : layout.controls)
        {
            if (&c == &group || c.control == nullptr || c.control->Class != L"Button")
                continue;
            const DialogPixelRect r = c.rect;
            if (!(r.y <= gr.y && r.y + r.cy >= gr.y && r.x >= gr.x && r.x + r.cx <= gr.x + gr.cx))
                continue;
            const uint32_t bs = c.style & 0xF;
            if (!((bs == 2 || bs == 3 || bs == 5 || bs == 6 || bs == 4 || bs == 9) && (c.style & 0x1000) == 0))
                continue;
            if (label != nullptr)
                more = true;
            else
                label = &c;
        }
        if (label == nullptr || more)
            continue;
        std::wstring text = label->control->Text;
        if (!text.empty() && text.back() == L' ')
            text.pop_back();
        label->rect.cx = boxSize + textWidth(text, false) + 2 * spaceWidth;
    }
}
