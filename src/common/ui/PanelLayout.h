// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

constexpr int HiddenDirectoryLineStrip = 3;

struct PanelRow
{
    int y = 0;
    int height = 0;
};

struct PanelLayout
{
    PanelRow directoryLine;
    PanelRow items;
    PanelRow statusLine;
};

inline PanelLayout ComputePanelLayout(int panelHeight, int directoryLineHeight, int statusLineHeight)
{
    PanelLayout layout;
    const int top = directoryLineHeight > 0 ? directoryLineHeight : HiddenDirectoryLineStrip;
    layout.directoryLine = {0, directoryLineHeight};
    layout.items = {top, panelHeight - statusLineHeight - top};
    layout.statusLine = {panelHeight - statusLineHeight, statusLineHeight};
    return layout;
}

constexpr int MinFocusablePanelWidth = 5;

inline bool PanelCanBeFocused(int filesWidth)
{
    return filesWidth >= MinFocusablePanelWidth;
}
