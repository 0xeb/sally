// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Refine (RefineData), toolkit-neutral: Intersect keeps the earlier results that pass the current
// search's checks, Subtract the ones that fail; an earlier result is checked as the walk checks an entry -
// the type, the criteria (attributes, size, time as recorded at the first search), the masks, the
// content (a folder has none) - but no folder is walked again. The checks are the caller's (native's
// CMaskGroup and CFilterCriteria, the Qt frontend's own); native's Find thread and the Qt frontend
// refine alike.

namespace sally::find
{
enum FindRefineMode
{
    FindRefineNone = 0,     // a new search
    FindRefineIntersect = 1, // CM_FIND_INTERSECT
    FindRefineSubtract = 2,  // CM_FIND_SUBTRACT
};

// RefineData's check of one earlier result: 'fileTypeMode' (fftmAll, fftmFiles, fftmFolders), then
// 'criteria()', 'masks()' and, with 'grep', 'content()' (a folder cannot be grepped)
template <class Criteria, class Masks, class Content>
bool FindRefineAccepts(int fileTypeMode, bool isDir, const Criteria& criteria, const Masks& masks, bool grep,
                       const Content& content)
{
    bool ok = true;
    if (ok && fileTypeMode == 1 && isDir)
        ok = false;
    if (ok && fileTypeMode == 2 && !isDir)
        ok = false;
    // attributes, size, date, time
    if (ok && !criteria())
        ok = false;
    // the name
    if (ok && !masks())
        ok = false;
    // the content
    if (ok && grep)
    {
        if (isDir)
            ok = false; // a directory cannot be grepped
        else
            ok = content();
    }
    return ok;
}

// whether an earlier result stays: Intersect the ones that pass, Subtract the ones that fail
inline bool FindRefineKeeps(int refine, bool accepted)
{
    return (refine == FindRefineIntersect && accepted) || (refine == FindRefineSubtract && !accepted);
}
} // namespace sally::find
