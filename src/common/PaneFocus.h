// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Which pane is active and how its caret and caption show, toolkit-neutral: the decisions of
// native's ChangePanel (Tab, the directory line, Alt+F1/F2) and FocusPanel (a click in a panel),
// and the two rules the panels paint by - the caret row shows as the cursor while the list has the
// keyboard or, with the command line holding it, in the active panel; the caption is active for
// the active panel of the active window. Native's main window and the Qt frontend decide alike;
// each moves its own keyboard focus and repaints.

// The caret row drawn as the cursor (isItemFocusedOrEditMode)
inline bool PaneCaretShown(bool focusVisible, bool editMode, bool active)
{
    return focusVisible || (editMode && active);
}

// The directory line's active caption
inline bool PaneCaptionActive(bool active, bool windowActive)
{
    return active && windowActive;
}

// ChangePanel's decision
struct PaneChangeDecision
{
    bool change = false;
    // a zoomed layout gives the whole width to the other side first: the split's new position
    // (0 when the left pane was zoomed, 1 when the right one was), or -1 for no change
    double splitPosition = -1;
    // where the keyboard goes: the newly active panel's list, or (the command line holding it)
    // it stays in the command line and only the two caret rows repaint
    bool keyboardToPanel = true;
};

// 'force': switch even when the other panel cannot take the focus; 'otherCanBeFocused': its file
// area is usable (PanelCanBeFocused); 'leftZoomed'/'rightZoomed': IsPanelZoomed
inline PaneChangeDecision PaneChangeIntent(bool force, bool otherCanBeFocused, bool leftZoomed, bool rightZoomed,
                                           bool editMode)
{
    PaneChangeDecision d;
    if (force || otherCanBeFocused)
        d.change = true;
    else if (leftZoomed || rightZoomed)
    {
        d.splitPosition = leftZoomed ? 0.0 : 1.0;
        d.change = true;
    }
    d.keyboardToPanel = !editMode;
    return d;
}

// The caret of the panel that became active: at least the first row
inline int PaneCaretAfterActivation(int caret)
{
    return caret < 0 ? 0 : caret;
}

// FocusPanel: a panel that cannot take the focus (its file area too small) sends it to the other
// one, unless the window is minimized
inline bool PaneFocusGoesToOther(bool iconic, bool canBeFocused)
{
    return !iconic && !canBeFocused;
}
