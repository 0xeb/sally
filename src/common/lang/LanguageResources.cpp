// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LanguageResources.h"
#include "WindowStyleNames.h"

#include <cctype>
#include <string>

namespace
{
struct Writer
{
    std::vector<uint8_t>& Out;

    void U16(uint32_t v)
    {
        Out.push_back(static_cast<uint8_t>(v));
        Out.push_back(static_cast<uint8_t>(v >> 8));
    }
    void U32(uint32_t v)
    {
        U16(v & 0xFFFF);
        U16(v >> 16);
    }
    void U8(uint32_t v) { Out.push_back(static_cast<uint8_t>(v)); }
    void Align4()
    {
        while (Out.size() % 4 != 0)
            Out.push_back(0);
    }
    void Text(const std::wstring& s)
    {
        for (wchar_t wc : s)
        {
            const uint32_t c = static_cast<uint32_t>(wc);
            if (c >= 0x10000 && c <= 0x10FFFF)
            {
                U16(0xD800 + ((c - 0x10000) >> 10));
                U16(0xDC00 + ((c - 0x10000) & 0x3FF));
            }
            else
                U16(c);
        }
        U16(0);
    }
    void Ordinal(uint32_t id)
    {
        U16(0xFFFF);
        U16(id);
    }
};

uint32_t PredefinedClassAtom(const std::wstring& name)
{
    static const struct
    {
        const wchar_t* Name;
        uint32_t Atom;
    } classes[] = {{L"button", 0x80}, {L"edit", 0x81}, {L"static", 0x82},
                   {L"listbox", 0x83}, {L"scrollbar", 0x84}, {L"combobox", 0x85}};
    std::wstring lower = name;
    for (wchar_t& c : lower)
        if (c >= L'A' && c <= L'Z')
            c = static_cast<wchar_t>(c - L'A' + L'a');
    for (const auto& c : classes)
        if (lower == c.Name)
            return c.Atom;
    return 0;
}

struct FlagName
{
    const char* Name;
    uint32_t Value;
};

const FlagName MenuFlags[] = {{"GRAYED", 0x1}, {"INACTIVE", 0x2}, {"BITMAP", 0x4}, {"CHECKED", 0x8},
                              {"MENUBARBREAK", 0x20}, {"MENUBREAK", 0x40}, {"OWNERDRAW", 0x100}, {"HELP", 0x4000}};
const FlagName AcceleratorFlags[] = {{"VIRTKEY", 0x1}, {"NOINVERT", 0x2}, {"SHIFT", 0x4}, {"CONTROL", 0x8}, {"ALT", 0x10}};

template <size_t N>
bool Flags(const std::vector<std::string>& names, const FlagName (&table)[N], uint32_t& value)
{
    value = 0;
    for (const std::string& name : names)
    {
        if (name.size() > 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X'))
        {
            value |= static_cast<uint32_t>(std::stoul(name, nullptr, 16));
            continue;
        }
        bool found = false;
        for (const FlagName& f : table)
            if (name == f.Name)
            {
                value |= f.Value;
                found = true;
                break;
            }
        if (!found)
            return false;
    }
    return true;
}

const uint32_t MF_POPUP = 0x10, MF_END = 0x80;

bool MenuItems(Writer& w, const std::vector<SalLangMenuItem>& items)
{
    for (size_t i = 0; i < items.size(); i++)
    {
        const SalLangMenuItem& m = items[i];
        const uint32_t end = i + 1 == items.size() ? MF_END : 0;
        uint32_t flags = 0;
        if (!Flags(m.Flags, MenuFlags, flags))
            return false;
        switch (m.Type)
        {
        case SalLangMenuItem::Kind::Popup:
            w.U16(flags | MF_POPUP | end);
            w.Text(m.Text);
            if (m.Items.empty() || !MenuItems(w, m.Items))
                return false;
            break;
        case SalLangMenuItem::Kind::Separator:
            w.U16(end);
            w.U16(0);
            w.Text(std::wstring());
            break;
        case SalLangMenuItem::Kind::Item:
            w.U16(flags | end);
            w.U16(m.Id);
            w.Text(m.Text);
            break;
        }
    }
    return true;
}
}

bool SalBuildDialogTemplate(const CLanguageCatalog& catalog, const SalLangDialog& d, std::vector<uint8_t>& out)
{
    out.clear();
    uint32_t style, exstyle;
    if (!SalWindowStyleValue(d.Style, style) || !SalWindowStyleValue(d.ExStyle, exstyle))
        return false;
    Writer w{out};
    w.U16(1);
    w.U16(0xFFFF);
    w.U32(d.HelpId);
    w.U32(exstyle);
    w.U32(style);
    w.U16(static_cast<uint32_t>(d.Controls.size()));
    w.U16(static_cast<uint16_t>(d.Rect.X));
    w.U16(static_cast<uint16_t>(d.Rect.Y));
    w.U16(static_cast<uint16_t>(d.Rect.Cx));
    w.U16(static_cast<uint16_t>(d.Rect.Cy));
    if (d.Menu.empty())
        w.U16(0);
    else if (const SalLangMenu* menu = catalog.FindMenu(d.Menu))
        w.Ordinal(menu->Id);
    else
        w.Text(std::wstring(d.Menu.begin(), d.Menu.end()));
    if (d.Class.empty())
        w.U16(0);
    else
        w.Text(d.Class);
    w.Text(d.Caption);
    if (style & 0x48)
    {
        w.U16(static_cast<uint32_t>(d.Font.Size));
        w.U16(static_cast<uint32_t>(d.Font.Weight));
        w.U8(d.Font.Italic ? 1 : 0);
        w.U8(static_cast<uint32_t>(d.Font.Charset));
        w.Text(d.Font.Face);
    }
    for (const SalLangControl& c : d.Controls)
    {
        uint32_t cstyle, cexstyle;
        if (!SalWindowStyleValue(c.Style, cstyle) || !SalWindowStyleValue(c.ExStyle, cexstyle))
        {
            out.clear();
            return false;
        }
        w.Align4();
        w.U32(c.HelpId);
        w.U32(cexstyle);
        w.U32(cstyle);
        w.U16(static_cast<uint16_t>(c.Rect.X));
        w.U16(static_cast<uint16_t>(c.Rect.Y));
        w.U16(static_cast<uint16_t>(c.Rect.Cx));
        w.U16(static_cast<uint16_t>(c.Rect.Cy));
        w.U32(c.Id);
        const uint32_t atom = c.ClassAtom ? PredefinedClassAtom(c.Class) : 0;
        if (atom != 0)
            w.Ordinal(atom);
        else
            w.Text(c.Class);
        if (c.TextResource >= 0)
            w.Ordinal(static_cast<uint32_t>(c.TextResource));
        else
            w.Text(c.Text);
        w.U16(static_cast<uint32_t>(c.Data.size()));
        out.insert(out.end(), c.Data.begin(), c.Data.end());
    }
    return true;
}

bool SalBuildMenuTemplate(const SalLangMenu& menu, std::vector<uint8_t>& out)
{
    out.clear();
    Writer w{out};
    w.U16(0);
    w.U16(0);
    if (menu.Items.empty() || !MenuItems(w, menu.Items))
    {
        out.clear();
        return false;
    }
    return true;
}

bool SalBuildAcceleratorTable(const SalLangAcceleratorTable& table, std::vector<uint8_t>& out)
{
    out.clear();
    Writer w{out};
    for (size_t i = 0; i < table.Entries.size(); i++)
    {
        const SalLangAccelerator& a = table.Entries[i];
        uint32_t flags;
        if (!Flags(a.Flags, AcceleratorFlags, flags))
        {
            out.clear();
            return false;
        }
        w.U16(flags | (i + 1 == table.Entries.size() ? 0x80 : 0));
        w.U16(a.KeyCode);
        w.U16(a.Id);
        w.U16(0);
    }
    return !out.empty();
}
