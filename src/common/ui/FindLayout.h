// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Find window's layout (CFindDialog::GetLayoutParams, LayoutControls, SetContentVisible),
// toolkit-neutral: what the template's laid-out controls give (in the client's coordinates), and
// where each control goes for a client size - the menu bar and the line under it, the combos and
// lines stretched, Find Now and Add at the right, Advanced, the found items' header and list, the
// status bar at the bottom; the content search's part shown or not moves what is under it.

namespace sally::find
{
struct FindLayoutRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
    int Width() const { return right - left; }
    int Height() const { return bottom - top; }
};

// GetLayoutParams, from the window as WM_INITDIALOG left it
struct FindLayoutParams
{
    int minWindowWidth = 0, minWindowHeight = 0; // MinDlgW, MinDlgH
    int hMargin = 0, vMargin = 0;
    int resultsY = 0;
    int buttonW = 0, buttonH = 0, findNowY = 0;
    int regExpButtonW = 0, regExpButtonY = 0;
    int menuBarHeight = 0, statusHeight = 0;
    int combosX = 0, browseY = 0, line2X = 0, spacerH = 0;
    int advancedY = 0, advancedTextY = 0, advancedTextX = 0;
    int findTextH = 0, findTextY = 0;
};

// the controls' rectangles in the client's coordinates; the window's size with its frame; the
// menu bar's, the status bar's and the found items' header's needed heights
struct FindLayoutSource
{
    int windowWidth = 0, windowHeight = 0;
    FindLayoutRect results, findNow, regExpBrowse, named, lookInBrowse, line2, spacer, advanced, advancedText;
    int menuBarHeight = 0, statusHeight = 0, headerHeight = 0;
};

inline FindLayoutParams FindGetLayoutParams(const FindLayoutSource& s)
{
    FindLayoutParams p;
    p.minWindowWidth = s.windowWidth;
    p.minWindowHeight = s.windowHeight;
    p.hMargin = s.results.left;
    p.vMargin = p.hMargin;
    p.resultsY = s.results.top;
    p.buttonW = s.findNow.Width();
    p.buttonH = s.findNow.Height();
    p.findNowY = s.findNow.top;
    p.regExpButtonW = s.regExpBrowse.Width();
    p.regExpButtonY = s.regExpBrowse.top;
    p.menuBarHeight = s.menuBarHeight;
    p.statusHeight = s.statusHeight;
    p.combosX = s.named.left;
    p.browseY = s.lookInBrowse.top;
    p.line2X = s.line2.left;
    p.spacerH = s.spacer.Height();
    p.advancedY = s.advanced.top;
    p.advancedTextY = s.advancedText.top;
    p.advancedTextX = s.advancedText.left;
    p.findTextH = s.headerHeight;
    p.findTextY = p.resultsY - p.findTextH;
    return p;
}

// LayoutControls: each control's place for the client 'clientWidth' x 'clientHeight'; a control
// moved only keeps its size, one sized only keeps its place ('combosH' the combos' height)
struct FindLayoutPlacement
{
    FindLayoutRect menuBar, statusBar, header, results, line1, advancedText;
    int advancedX = 0, advancedY = 0;                  // moved only
    int findNowX = 0, findNowY = 0;                    // moved only
    int browseX = 0, browseY = 0;                      // moved only
    int regExpBrowseX = 0, regExpBrowseY = 0;          // moved only
    int namedWidth = 0, lookInWidth = 0, containingWidth = 0, combosHeight = 0; // sized only
    int line2Width = 0;                                // sized only (2 high)
};

inline FindLayoutPlacement FindLayoutControls(const FindLayoutParams& p, int clientWidth, int clientHeight, int combosH)
{
    FindLayoutPlacement l;
    const int right = clientWidth;
    const int bottom = clientHeight - p.statusHeight;
    l.menuBar = {0, -1, right, -1 + p.menuBarHeight};
    l.statusBar = {0, bottom, right, bottom + p.statusHeight};
    l.advancedX = p.hMargin;
    l.advancedY = p.advancedY;
    l.advancedText = {p.advancedTextX, p.advancedTextY, right - p.hMargin, p.advancedTextY + combosH};
    l.header = {p.hMargin, p.findTextY, right - p.hMargin, p.findTextY + p.findTextH};
    l.results = {p.hMargin, p.resultsY, right - p.hMargin, bottom};
    l.line1 = {0, p.menuBarHeight - 1, right, p.menuBarHeight + 1};
    const int buttonMargin = p.buttonH / 3; // the spacing between the buttons
    l.namedWidth = right - p.combosX - p.hMargin - p.buttonW - buttonMargin;
    l.combosHeight = combosH;
    l.findNowX = right - p.hMargin - p.buttonW;
    l.findNowY = p.findNowY;
    l.lookInWidth = right - p.combosX - p.hMargin - p.buttonW - buttonMargin;
    l.browseX = right - p.hMargin - p.buttonW;
    l.browseY = p.browseY;
    l.containingWidth = right - p.combosX - p.hMargin - p.regExpButtonW - buttonMargin;
    l.regExpBrowseX = right - p.hMargin - p.regExpButtonW;
    l.regExpBrowseY = p.regExpButtonY;
    l.line2Width = right - p.line2X - p.hMargin;
    return l;
}

// SetContentVisible's move: the content search's part shown pushes Advanced and the found items
// down by the spacer and makes the window's minimum taller; hidden again, they move back up
// (nothing when 'wasExpanded' is 'expanded')
inline void FindSetContentVisible(FindLayoutParams& p, bool wasExpanded, bool expanded)
{
    if (wasExpanded == expanded)
        return;
    const int by = expanded ? p.spacerH : -p.spacerH;
    p.resultsY += by;
    p.advancedY += by;
    p.advancedTextY += by;
    p.findTextY += by;
    p.minWindowHeight += by;
}
}
