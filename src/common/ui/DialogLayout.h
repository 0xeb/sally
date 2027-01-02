// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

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
    int x = 0;
    int y = 0;
};

inline DialogBaseUnits DialogBaseUnitsFromFont(int alphabetWidth, int textHeight)
{
    return {(alphabetWidth / 26 + 1) / 2, textHeight};
}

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
    DialogPixelRect rect;
    int dropHeight = 0;
};

struct DialogLayout
{
    int clientWidth = 0;
    int clientHeight = 0;
    uint32_t style = 0;
    uint32_t exStyle = 0;
    std::vector<DialogControlLayout> controls;
};

inline bool DialogIsComboBox(const SalLangControl& c)
{
    return c.Class == L"ComboBox" || c.Class == L"combobox";
}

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
        const uint32_t staticType = item.style & 0x1F;
        if (c.Class == L"Static" && (staticType == 0x10 || staticType == 0x11))
        {
            item.exStyle |= 0x00020000;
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
        const uint32_t comboType = item.style & 0x3;
        if (DialogIsComboBox(c) && comboType >= 2)
        {
            item.dropHeight = item.rect.cy;
            item.rect.cy = comboHeight;
        }
        layout.controls.push_back(item);
    }
    return layout;
}

inline DialogControlKind DialogKindOf(const SalLangControl& c, uint32_t style)
{
    if (c.Class == L"Static")
        return DialogControlKind::Static;
    if (c.Class == L"Button")
    {
        switch (style & 0xF)
        {
        case 0x0:
        case 0x1:
            return DialogControlKind::PushButton;
        case 0x7:
            return DialogControlKind::GroupBox;
        case 0x2:
        case 0x3:
        case 0x4:
        case 0x5:
        case 0x6:
        case 0x9:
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
        k.visible = (item.style & 0x10000000) != 0;
        k.enabled = (item.style & 0x08000000) == 0;
        k.wantsArrows = k.wantsChars = k.kind == DialogControlKind::Input;
        keys.push_back(k);
    }
    return keys;
}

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

inline void DialogArrangeHorizontalLines(DialogLayout& layout, const std::function<int(const std::wstring&, bool)>& textWidth,
                                         int spaceWidth, int boxSize = 16)
{
    for (DialogControlLayout& line : layout.controls)
    {
        if (line.control == nullptr || line.control->Class != L"Static" || (line.style & 0x1F) != 0x10)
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
                candidate = type == 0x0 || type == 0xB || type == 0xC;
            else if (c.control->Class == L"Button")
            {
                const uint32_t bs = c.style & 0xF;
                candidate = (bs == 2 || bs == 3 || bs == 5 || bs == 6 || bs == 4 || bs == 9) && (c.style & 0x1000) == 0;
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
                noPrefix = !isButton && (c.style & 0x80) != 0;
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
            continue;
        const int box = checkOrRadio ? boxSize : 0;
        const int start = r.x + box + txt + 2 * spaceWidth;
        if (lr.x + lr.cx > start)
        {
            r.cx = box + txt + spaceWidth;
            line.rect.x = start;
            line.rect.cx = lr.x + lr.cx - start;
        }
    }
    for (DialogControlLayout& group : layout.controls)
    {
        if (group.control == nullptr || group.control->Class != L"Button" || (group.style & 0xF) != 0x7)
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
