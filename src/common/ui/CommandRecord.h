// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "BottomBarSpec.h"
#include "ToolBarCustomize.h"
#include "ToolBarEnablers.h"

struct CommandRecord
{
    unsigned short id = 0;
    MainMenuEnabler enabler = MainMenuEnabler::None;
    bool Exists() const { return id != 0; }
};

struct ToolBarButtonRecord
{
    CommandRecord active, left, right;
};

inline MainMenuEnabler ToolBarButtonPanelEnabler(int tbbe, bool left)
{
    switch (tbbe)
    {
    case TBBE_PARENT_DIR: return left ? MainMenuEnabler::LeftUpDir : MainMenuEnabler::RightUpDir;
    case TBBE_ROOT_DIR: return left ? MainMenuEnabler::LeftRootDir : MainMenuEnabler::RightRootDir;
    case TBBE_BACK: return left ? MainMenuEnabler::LeftBackward : MainMenuEnabler::RightBackward;
    case TBBE_FORWARD: return left ? MainMenuEnabler::LeftForward : MainMenuEnabler::RightForward;
    default: return MainMenuEnabler::None;
    }
}

inline ToolBarButtonRecord ToolBarButtonRecordOf(int tbbe)
{
    ToolBarButtonRecord r;
    if (tbbe < 0 || tbbe >= TBBE_TERMINATOR)
        return r;
    const MainToolBarButtonCommand& c = MainToolBarButtonCommands[tbbe];
    r.active = {c.id, c.id != 0 ? ToolBarButtonEnabler(tbbe) : MainMenuEnabler::None};
    r.left = {c.leftId, c.leftId != 0 ? ToolBarButtonPanelEnabler(tbbe, true) : MainMenuEnabler::None};
    r.right = {c.rightId, c.rightId != 0 ? ToolBarButtonPanelEnabler(tbbe, false) : MainMenuEnabler::None};
    return r;
}

inline CommandRecord BottomBarKeyRecord(BottomBarState state, int key)
{
    const int row = static_cast<int>(state);
    if (row < 0 || row >= static_cast<int>(BottomBarState::Count) || key < 0 || key >= 12)
        return {};
    const int tbbe = BottomBarKeyButtons[row][key];
    return tbbe == TBBE_TERMINATOR ? CommandRecord{} : ToolBarButtonRecordOf(tbbe).active;
}
