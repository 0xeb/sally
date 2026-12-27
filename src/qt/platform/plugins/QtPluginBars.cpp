// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginBars.h"

#include <mutex>

namespace sally::qt
{
namespace
{
struct Bars
{
    std::mutex lock;
    QtPluginToolBarStyle toolBar;
    QtMenuFontSpec menuFont;
    QtPluginMenuBarMaker menuBar;
    std::function<QtToolTip*()> toolTip;
};
Bars& Given()
{
    static Bars bars;
    return bars;
}
}

void SetPluginWindowMenuBar(QtPluginMenuBarMaker maker, const QtMenuFontSpec& font)
{
    Given().menuBar = std::move(maker);
    const std::lock_guard<std::mutex> guard(Given().lock);
    Given().menuFont = font;
}
const QtPluginMenuBarMaker& PluginWindowMenuBar() { return Given().menuBar; }
QtMenuFontSpec PluginMenuBarFont()
{
    const std::lock_guard<std::mutex> guard(Given().lock);
    return Given().menuFont;
}

QtPluginToolBarStyle PluginToolBarStyle()
{
    const std::lock_guard<std::mutex> guard(Given().lock);
    return Given().toolBar;
}
void SetPluginToolBarStyle(const QtPluginToolBarStyle& style)
{
    const std::lock_guard<std::mutex> guard(Given().lock);
    Given().toolBar = style;
}

void SetPluginToolTip(std::function<QtToolTip*()> source) { Given().toolTip = std::move(source); }
QtToolTip* PluginToolTip() { return Given().toolTip ? Given().toolTip() : nullptr; }

std::vector<QtMenuPopupRow> PluginMenuRows(const std::vector<QtPluginMenuRow>& rows)
{
    std::vector<QtMenuPopupRow> to;
    for (const QtPluginMenuRow& p : rows)
    {
        QtMenuPopupRow& r = to.emplace_back();
        r.text = p.text;
        r.separator = p.separator;
        r.submenu = p.submenu;
        r.unavailable = p.unavailable;
        r.checked = p.checked;
        r.radio = p.radio;
        r.isDefault = p.isDefault;
        r.id = p.id;
        r.icon = p.icon;
        r.children = PluginMenuRows(p.children);
    }
    return to;
}

QtMenuBar* MakePluginMenuBar(const std::vector<QtPluginMenuRow>& rows, QWidget* parent)
{
    if (!PluginWindowMenuBar())
        return nullptr;
    std::vector<std::wstring> labels;
    std::vector<std::vector<QtMenuPopupRow>> popups;
    for (const QtPluginMenuRow& row : rows)
        if (!row.separator)
        {
            labels.push_back(row.text);
            popups.push_back(PluginMenuRows(row.children));
        }
    return PluginWindowMenuBar()(labels, popups, parent);
}
}
