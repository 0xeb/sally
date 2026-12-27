// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/MenuItemColumns.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

enum class SalAccessibleRole : int
{
    MenuBar = 0x02,
    ScrollBar = 0x03,
    Grip = 0x04,
    MenuPopup = 0x0B,
    Client = 0x0A,
    MenuItem = 0x0C,
    Pane = 0x10,
    Separator = 0x15,
    StatusBar = 0x17,
    ToolBar = 0x16,
    ColumnHeader = 0x19,
    ListItem = 0x22,
    PushButton = 0x2B,
    List = 0x21,
    Text = 0x2A,
    Dialog = 0x12,
    Link = 0x1E,
    StaticText = 0x29,
    ComboBox = 0x2E,
    RadioButton = 0x2D,
    CheckButton = 0x2C,
    Grouping = 0x14,
    ProgressBar = 0x30,
    HotKeyField = 0x32,
    Slider = 0x33,
    SpinButton = 0x34,
    Outline = 0x23,
    OutlineItem = 0x24,
    PageTab = 0x25,
    PageTabList = 0x3C,
};

struct SalAccessibleState
{
    bool hotTracked = false;
    bool pressed = false;
    bool focused = false;
    bool selected = false;
    bool unavailable = false;
    bool checked = false;
    bool defaultButton = false;
    bool focusable = false;
    bool mixed = false;
    bool invisible = false;
    bool expandable = false;
    bool expanded = false;
    bool offscreen = false;
};

struct SalAccessibleRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

struct SalAccessibleNode
{
    SalAccessibleRole role = SalAccessibleRole::Client;
    std::wstring name;
    std::wstring value;
    std::wstring description;
    std::wstring defaultAction;
    std::wstring keyboardShortcut;
    SalAccessibleState state;
    SalAccessibleRect rect;
};

class SalAccessibleProvider
{
public:
    virtual ~SalAccessibleProvider() = default;
    virtual SalAccessibleNode AccessibleSelf() const = 0;
    virtual int AccessibleChildCount() const
    {
        return 0;
    }
    virtual SalAccessibleNode AccessibleChild(int index) const
    {
        (void)index;
        return SalAccessibleNode();
    }
    virtual bool AccessibleDoDefaultAction(int index)
    {
        (void)index;
        return false;
    }
    virtual bool AccessibleTextCaret(int index, std::wstring& text, int& offset, SalAccessibleRect& caret) const
    {
        (void)index;
        (void)text;
        (void)offset;
        (void)caret;
        return false;
    }
};

inline std::wstring AccessibleLabelText(const std::wstring& label)
{
    std::wstring text;
    for (size_t i = 0; i < label.size(); i++)
    {
        if (label[i] == L'&' && i + 1 < label.size())
            i++;
        text += label[i];
    }
    return text;
}

inline std::wstring AccessibleLabelShortcut(const std::wstring& label)
{
    for (size_t i = 0; i + 1 < label.size(); i++)
    {
        if (label[i] == L'&')
        {
            if (label[i + 1] == L'&')
            {
                i++;
                continue;
            }
            wchar_t key = label[i + 1];
            if (key >= L'a' && key <= L'z')
                key = static_cast<wchar_t>(key - L'a' + L'A');
            return std::wstring(L"Alt+") + key;
        }
    }
    return std::wstring();
}

inline std::wstring AccessibleSplitValue(double splitPosition)
{
    wchar_t text[32];
    std::swprintf(text, 32, L"%.1f %%", splitPosition * 100.0);
    return text;
}

inline SalAccessibleNode AccessibleMenuBar(const std::wstring& name, SalAccessibleRect client)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::MenuBar;
    node.name = name;
    node.rect = client;
    return node;
}

inline SalAccessibleNode AccessibleMenuItem(const std::wstring& label, const std::wstring& openAction,
                                            SalAccessibleRect rect, bool hot, bool open)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::MenuItem;
    node.name = AccessibleLabelText(label);
    node.keyboardShortcut = AccessibleLabelShortcut(label);
    node.defaultAction = openAction;
    node.rect = rect;
    node.state.hotTracked = hot;
    node.state.pressed = open;
    return node;
}

inline SalAccessibleNode AccessibleMenuPopup(const std::wstring& openerLabel, SalAccessibleRect client)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::MenuPopup;
    node.name = AccessibleLabelText(openerLabel.substr(0, openerLabel.find(L'\t')));
    node.rect = client;
    return node;
}

inline SalAccessibleNode AccessiblePopupMenuItem(const std::wstring& text, bool separator, bool submenu,
                                                 const std::wstring& openAction, const std::wstring& executeAction,
                                                 SalAccessibleRect rect, bool selected, bool grayed, bool checked,
                                                 bool threeColumns = false)
{
    SalAccessibleNode node;
    node.rect = rect;
    if (separator)
    {
        node.role = SalAccessibleRole::Separator;
        return node;
    }
    node.role = SalAccessibleRole::MenuItem;
    if (threeColumns)
    {
        const MenuItemColumns columns = SplitMenuItemColumns(text.c_str(), true);
        auto part = [&](const MenuItemColumnSpan& span) {
            return span.present ? text.substr(span.begin, span.length) : std::wstring();
        };
        const std::wstring key = AccessibleLabelText(part(columns.l1));
        const std::wstring name = AccessibleLabelText(part(columns.l2));
        node.name = name.empty() ? key : name;
        if (!name.empty())
            node.keyboardShortcut = key;
        node.description = part(columns.r);
    }
    else
    {
        const size_t tab = text.find(L'\t');
        node.name = AccessibleLabelText(text.substr(0, tab));
        if (tab != std::wstring::npos)
            node.keyboardShortcut = text.substr(text.find_last_of(L'\t') + 1);
    }
    node.defaultAction = submenu ? openAction : executeAction;
    node.state.hotTracked = selected;
    node.state.unavailable = grayed;
    node.state.checked = checked;
    return node;
}

inline SalAccessibleNode AccessibleSplitBar(const std::wstring& name, SalAccessibleRect rect, double splitPosition)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::Grip;
    node.name = name;
    node.value = AccessibleSplitValue(splitPosition);
    node.rect = rect;
    return node;
}

inline SalAccessibleNode AccessibleSurface(SalAccessibleRole role, const std::wstring& name, SalAccessibleRect client)
{
    SalAccessibleNode node;
    node.role = role;
    node.name = name;
    node.rect = client;
    return node;
}

inline std::wstring ToolTipFromResource(const std::wstring& text, bool stripHotKey)
{
    const size_t tab = text.find(L'\t');
    if (tab == std::wstring::npos)
        return text;
    if (stripHotKey || tab + 1 == text.size())
        return text.substr(0, tab);
    return text.substr(0, tab) + L" (" + text.substr(tab + 1) + L")";
}

inline std::wstring AccessibleTooltipShortcut(const std::wstring& tooltip)
{
    const size_t close = tooltip.rfind(L')');
    const size_t open = close == std::wstring::npos ? std::wstring::npos : tooltip.rfind(L'(', close);
    if (open == std::wstring::npos || close + 1 != tooltip.size())
        return std::wstring();
    return tooltip.substr(open + 1, close - open - 1);
}

inline std::wstring AccessibleTooltipStripShortcut(std::wstring line, const std::wstring& shortcut)
{
    const std::wstring suffix = L" (" + shortcut + L")";
    if (!shortcut.empty() && line.size() >= suffix.size() && line.compare(line.size() - suffix.size(), suffix.size(), suffix) == 0)
        line.resize(line.size() - suffix.size());
    return line;
}

inline std::wstring AccessibleTooltipName(const std::wstring& tooltip)
{
    const std::wstring shortcut = AccessibleTooltipShortcut(tooltip);
    return AccessibleTooltipStripShortcut(tooltip.substr(0, tooltip.find(L'\n')), shortcut);
}

inline std::wstring AccessibleTooltipDescription(const std::wstring& tooltip)
{
    const size_t newline = tooltip.find(L'\n');
    if (newline == std::wstring::npos)
        return std::wstring();
    return AccessibleTooltipStripShortcut(tooltip.substr(newline + 1), AccessibleTooltipShortcut(tooltip));
}

inline SalAccessibleNode AccessibleTooltipButton(const std::wstring& tooltip, const std::wstring& value,
                                                 const std::wstring& pressAction, SalAccessibleRect rect)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::PushButton;
    node.name = AccessibleTooltipName(tooltip);
    node.description = AccessibleTooltipDescription(tooltip);
    node.keyboardShortcut = AccessibleTooltipShortcut(tooltip);
    node.value = value;
    node.defaultAction = pressAction;
    node.rect = rect;
    return node;
}

inline SalAccessibleNode AccessibleDirectoryLine(const std::wstring& name, const std::wstring& path,
                                                 SalAccessibleRect client)
{
    SalAccessibleNode node = AccessibleSurface(SalAccessibleRole::StatusBar, name, client);
    node.value = path;
    return node;
}

inline SalAccessibleNode AccessibleToolBarButton(const std::wstring& label, const std::wstring& tooltip,
                                                 const std::wstring& pressAction, bool unavailable,
                                                 SalAccessibleRect rect)
{
    SalAccessibleNode node = AccessibleTooltipButton(tooltip, std::wstring(), pressAction, rect);
    node.name = label;
    node.state.unavailable = unavailable;
    return node;
}

inline SalAccessibleNode AccessibleUserMenuButton(const std::wstring& name, const std::wstring& command,
                                                  const std::wstring& pressAction, bool unavailable,
                                                  SalAccessibleRect rect)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::PushButton;
    node.name = name;
    node.description = command;
    node.defaultAction = pressAction;
    node.state.unavailable = unavailable;
    node.rect = rect;
    return node;
}

inline SalAccessibleNode AccessibleHotPathButton(const std::wstring& name, const std::wstring& path,
                                                 const std::wstring& pressAction, SalAccessibleRect rect)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::PushButton;
    node.name = name;
    node.description = path;
    node.defaultAction = pressAction;
    node.rect = rect;
    return node;
}

inline SalAccessibleNode AccessibleDriveBarButton(const std::wstring& text, const std::wstring& tooltip,
                                                  const std::wstring& pressAction, bool checked,
                                                  SalAccessibleRect rect)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::PushButton;
    if (!text.empty())
    {
        node.name = text + L":";
        node.description = tooltip;
    }
    else
    {
        node.name = tooltip;
    }
    node.defaultAction = pressAction;
    node.state.checked = checked;
    node.rect = rect;
    return node;
}

inline SalAccessibleNode AccessibleInformationLine(const std::wstring& name, const std::wstring& text,
                                                   SalAccessibleRect client)
{
    SalAccessibleNode node = AccessibleSurface(SalAccessibleRole::StatusBar, name, client);
    node.value = text;
    return node;
}

inline SalAccessibleNode AccessibleColumnHeader(const std::wstring& label, const std::wstring& sortState,
                                                const std::wstring& pressAction, SalAccessibleRect rect)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::ColumnHeader;
    node.name = label;
    node.value = sortState;
    node.defaultAction = pressAction;
    node.rect = rect;
    return node;
}

inline std::wstring AccessibleRowDescription(const std::vector<std::pair<std::wstring, std::wstring>>& cells)
{
    std::wstring text;
    for (const auto& cell : cells)
    {
        if (cell.second.empty())
            continue;
        if (!text.empty())
            text += L"; ";
        text += cell.first + L": " + cell.second;
    }
    return text;
}

inline SalAccessibleNode AccessibleFileRow(const std::wstring& name,
                                           const std::vector<std::pair<std::wstring, std::wstring>>& cells, bool focused,
                                           bool selected, SalAccessibleRect rect)
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::ListItem;
    node.name = name;
    node.description = AccessibleRowDescription(cells);
    node.state.focused = focused;
    node.state.selected = selected;
    node.rect = rect;
    return node;
}
