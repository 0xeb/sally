// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

enum class TrayIconAction
{
    None,
    Show,
    Foreground,
    Hide,
};

enum class TrayIconClick
{
    LeftDown,
    LeftDouble,
};

inline bool TrayMinimizeHides(bool statusArea, bool iconShown)
{
    return statusArea && iconShown;
}

inline TrayIconAction TrayIconClicked(TrayIconClick click, bool windowVisible, bool windowActive)
{
    switch (click)
    {
    case TrayIconClick::LeftDown: return windowVisible ? TrayIconAction::Foreground : TrayIconAction::Show;
    case TrayIconClick::LeftDouble: return windowActive ? TrayIconAction::Hide : TrayIconAction::None;
    }
    return TrayIconAction::None;
}
