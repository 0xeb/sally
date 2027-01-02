// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

inline bool PaneCaretShown(bool focusVisible, bool editMode, bool active)
{
    return focusVisible || (editMode && active);
}

inline bool PaneCaptionActive(bool active, bool windowActive)
{
    return active && windowActive;
}

struct PaneChangeDecision
{
    bool change = false;
    double splitPosition = -1;
    bool keyboardToPanel = true;
};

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

inline int PaneCaretAfterActivation(int caret)
{
    return caret < 0 ? 0 : caret;
}

inline bool PaneFocusGoesToOther(bool iconic, bool canBeFocused)
{
    return !iconic && !canBeFocused;
}
