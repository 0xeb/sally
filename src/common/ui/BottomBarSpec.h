// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/MainToolBarButtons.h"

#include "MainFramePalette.h"

#include <string>
#include <vector>

inline int BottomBarCapFontHeight(int envFontHeight)
{
    return envFontHeight * 4 / 5;
}

struct BottomBarCapSize
{
    int cx;
    int cy;
};

inline BottomBarCapSize BottomBarKeyCapSize(int f12Width, int f12Height)
{
    BottomBarCapSize size = {17, 13};
    if (f12Width + 6 > size.cx)
        size.cx = f12Width + 6;
    if (f12Height + 2 > size.cy)
        size.cy = f12Height + 2;
    return size;
}

struct BottomBarCapRect
{
    int left;
    int top;
    int right;
    int bottom;
};

inline BottomBarCapRect BottomBarKeyCapRect(int index, BottomBarCapSize cap)
{
    return {index * cap.cx, 0, (index + 1) * cap.cx - 1, cap.cy};
}

struct BottomBarCapColors
{
    SalRgb Fill;
    SalRgb Text;
    SalRgb Edge;
};

inline BottomBarCapColors BottomBarKeyCapColors(bool dark, bool enabled)
{
    if (enabled)
        return dark ? BottomBarCapColors{{70, 70, 74}, {232, 232, 232}, {25, 25, 28}}
                    : BottomBarCapColors{{214, 214, 214}, {30, 30, 30}, {120, 120, 120}};
    return dark ? BottomBarCapColors{{58, 58, 61}, {132, 132, 132}, {30, 30, 33}}
                : BottomBarCapColors{{228, 228, 228}, {140, 140, 140}, {175, 175, 175}};
}

inline int BottomBarLabelGap(int fontHeight)
{
    return fontHeight / 4 > 3 ? fontHeight / 4 : 3;
}

inline int BottomBarItemWidth(int capWidth, int labelGap, int widestLabel)
{
    return 3 + capWidth + labelGap + widestLabel + 3;
}

constexpr int BottomBarLabelMax = 15;

constexpr int BottomBarIconLeft = 2;
constexpr int BottomBarTextRight = 2;

enum class BottomBarState
{
    Normal,
    Alt,
    Ctrl,
    Shift,
    CtrlShift,
    AltShift,
    Menu,
    Count
};

inline BottomBarState BottomBarStateFor(bool shift, bool alt, bool ctrl, bool captionActive, bool menuLoop)
{
    if (!captionActive)
        return BottomBarState::Normal;
    if (menuLoop)
        return BottomBarState::Menu;
    static const BottomBarState table[2][2][2] = {
        {{BottomBarState::Normal, BottomBarState::Ctrl}, {BottomBarState::Alt, BottomBarState::Count}},
        {{BottomBarState::Shift, BottomBarState::CtrlShift}, {BottomBarState::AltShift, BottomBarState::Count}},
    };
    return table[shift ? 1 : 0][alt ? 1 : 0][ctrl ? 1 : 0];
}

inline bool BottomBarLabels(const std::wstring& text, int maxChars, std::vector<std::wstring>& labels)
{
    labels.clear();
    size_t begin = 0;
    for (;;)
    {
        const size_t end = text.find(L',', begin);
        std::wstring label = text.substr(begin, end == std::wstring::npos ? std::wstring::npos : end - begin);
        if (static_cast<int>(label.size()) > maxChars)
            label.resize(static_cast<size_t>(maxChars));
        labels.push_back(label);
        if (end == std::wstring::npos)
            break;
        begin = end + 1;
    }
    return labels.size() == 12;
}

inline const int BottomBarKeyButtons[7][12] = {
    {TBBE_HELP_CONTENTS, TBBE_QUICK_RENAME, TBBE_VIEW, TBBE_EDIT, TBBE_COPY, TBBE_MOVE, TBBE_CREATE_DIR, TBBE_DELETE, TBBE_USER_MENU, TBBE_MENU, TBBE_CONNECT_NET, TBBE_DISCONNECT_NET},
    {TBBE_CHANGE_DRIVE_L, TBBE_CHANGE_DRIVE_R, TBBE_ALTVIEW, TBBE_EXIT, TBBE_PACK, TBBE_UNPACK, TBBE_FIND_FILE, TBBE_TERMINATOR, TBBE_UNPACK, TBBE_OCCUPIEDSPACE, TBBE_FILEHISTORY, TBBE_DIRHISTORY},
    {TBBE_DRIVE_INFO, TBBE_CHANGE_ATTR, TBBE_SORT_NAME, TBBE_SORT_EXT, TBBE_SORT_DATE, TBBE_SORT_SIZE, TBBE_CHANGE_CASE, TBBE_TERMINATOR, TBBE_REFRESH, TBBE_COMPARE_DIR, TBBE_ZOOM_PANEL, TBBE_FILTER},
    {TBBE_HELP_CONTEXT, TBBE_TERMINATOR, TBBE_OPEN_ACTIVE, TBBE_EDITNEW, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_CHANGEDIR, TBBE_DELETE, TBBE_HOTPATHS, TBBE_CONTEXTMENU, TBBE_TERMINATOR, TBBE_TERMINATOR},
    {TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_VIEWWITH, TBBE_EDITWITH, TBBE_SAVESELECTION, TBBE_LOADSELECTION, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_SHARES, TBBE_CALCDIRSIZES, TBBE_FULLSCREEN, TBBE_TERMINATOR},
    {TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_DIRMENU, TBBE_TERMINATOR, TBBE_TERMINATOR},
    {TBBE_HELP_CONTENTS, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_TERMINATOR, TBBE_MENU, TBBE_TERMINATOR, TBBE_TERMINATOR},
};
