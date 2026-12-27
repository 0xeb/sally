// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../../mainwindow/QtMenuBar.h"
#include "../../mainwindow/QtPluginToolBar.h"
#include "../QtPluginHost.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
class QtToolTip;

using QtPluginMenuBarMaker = std::function<QtMenuBar*(const std::vector<std::wstring>& labels,
                                                      const std::vector<std::vector<QtMenuPopupRow>>& rows, QWidget* parent)>;
void SetPluginWindowMenuBar(QtPluginMenuBarMaker maker, const QtMenuFontSpec& font);
const QtPluginMenuBarMaker& PluginWindowMenuBar();
QtMenuFontSpec PluginMenuBarFont();
QtPluginToolBarStyle PluginToolBarStyle();
void SetPluginToolBarStyle(const QtPluginToolBarStyle& style);
void SetPluginToolTip(std::function<QtToolTip*()> source);
QtToolTip* PluginToolTip();

std::vector<QtMenuPopupRow> PluginMenuRows(const std::vector<QtPluginMenuRow>& rows);
QtMenuBar* MakePluginMenuBar(const std::vector<QtPluginMenuRow>& rows, QWidget* parent);
}
