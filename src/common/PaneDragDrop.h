// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

enum : unsigned
{
    PaneDropNone = 0,
    PaneDropCopy = 1,
    PaneDropMove = 2,
    PaneDropLink = 4,
};

struct PaneDropRow
{
    int index = -1;
    bool directory = false;
    bool upDir = false;
    bool selected = false;
};

enum class PaneDropFolder
{
    Refused,
    Current,
    Child,
    Parent,
};

struct PaneDropPlace
{
    PaneDropFolder folder = PaneDropFolder::Refused;
    int marker = -1;
    unsigned allowed = 0;
};

inline PaneDropPlace PaneDropPlaceAt(const PaneDropRow& row, bool sourcePanel, int selectedCount, int caret, bool rightButton,
                                     bool anyKey, unsigned allowed)
{
    PaneDropPlace place;
    place.allowed = allowed;
    const bool dragged = sourcePanel && row.index >= 0 && ((selectedCount == 0 && row.index == caret) || row.selected);
    if (row.index >= 0 && row.directory && !dragged)
    {
        place.folder = row.upDir ? PaneDropFolder::Parent : PaneDropFolder::Child;
        place.marker = row.index;
        return place;
    }
    if (sourcePanel)
    {
        if (!rightButton && !anyKey)
        {
            place.allowed = PaneDropNone;
            return place;
        }
        place.allowed &= ~static_cast<unsigned>(PaneDropMove);
    }
    place.folder = PaneDropFolder::Current;
    return place;
}

inline unsigned PaneDropEffect(unsigned allowed, bool ctrl, bool shift, bool alt, bool sameVolume)
{
    if (alt || (ctrl && shift))
        return (allowed & PaneDropLink) != 0 ? PaneDropLink : PaneDropNone;
    if (shift && (allowed & PaneDropMove) != 0)
        return PaneDropMove;
    if (ctrl && (allowed & PaneDropCopy) != 0)
        return PaneDropCopy;
    if (sameVolume && (allowed & PaneDropMove) != 0)
        return PaneDropMove;
    if ((allowed & PaneDropCopy) != 0)
        return PaneDropCopy;
    if ((allowed & PaneDropMove) != 0)
        return PaneDropMove;
    return PaneDropNone;
}

enum class PaneDropChoice
{
    Move,
    Copy,
    Link,
    Finish,
    Separator,
    Cancel,
};

struct PaneDropMenuRow
{
    PaneDropChoice choice = PaneDropChoice::Cancel;
    bool isDefault = false;
};

inline std::vector<PaneDropMenuRow> PaneDropMenuRows(unsigned allowed, unsigned defaultEffect)
{
    std::vector<PaneDropMenuRow> rows;
    const bool any = (allowed & (PaneDropMove | PaneDropCopy | PaneDropLink)) != 0;
    if ((allowed & PaneDropMove) != 0)
        rows.push_back({PaneDropChoice::Move, defaultEffect == PaneDropMove});
    if ((allowed & PaneDropCopy) != 0)
        rows.push_back({PaneDropChoice::Copy, defaultEffect == PaneDropCopy});
    if ((allowed & PaneDropLink) != 0)
        rows.push_back({PaneDropChoice::Link, defaultEffect == PaneDropLink});
    if (!any)
        rows.push_back({PaneDropChoice::Finish, true});
    rows.push_back({PaneDropChoice::Separator, false});
    bool marked = false;
    for (const PaneDropMenuRow& row : rows)
        marked = marked || row.isDefault;
    rows.push_back({PaneDropChoice::Cancel, !marked});
    return rows;
}

inline bool PaneDragMayStart(bool useMinTime, int minTimeMs, int elapsedMs, bool outsideMainWindow)
{
    return !useMinTime || outsideMainWindow || elapsedMs > minTimeMs;
}

inline int PaneDragRetryDelay(int minTimeMs, int elapsedMs)
{
    const int left = minTimeMs - elapsedMs + 10;
    return left > 0 ? left : 10;
}
