// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace sally::find
{
enum FindRefineMode
{
    FindRefineNone = 0,
    FindRefineIntersect = 1,
    FindRefineSubtract = 2,
};

template <class Criteria, class Masks, class Content>
bool FindRefineAccepts(int fileTypeMode, bool isDir, const Criteria& criteria, const Masks& masks, bool grep,
                       const Content& content)
{
    bool ok = true;
    if (ok && fileTypeMode == 1 && isDir)
        ok = false;
    if (ok && fileTypeMode == 2 && !isDir)
        ok = false;
    if (ok && !criteria())
        ok = false;
    if (ok && !masks())
        ok = false;
    if (ok && grep)
    {
        if (isDir)
            ok = false;
        else
            ok = content();
    }
    return ok;
}

inline bool FindRefineKeeps(int refine, bool accepted)
{
    return (refine == FindRefineIntersect && accepted) || (refine == FindRefineSubtract && !accepted);
}
}
