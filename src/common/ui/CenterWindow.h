// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Where a window lands centred on another, toolkit-neutral: native's MultiMonCenterWindowByRect
// arithmetic (integer halves, then kept inside the work area), which native and the Qt dialogs
// share.

struct CenterRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

// Where a window of this size lands centred on 'by', kept inside 'clip' (the work area): a window
// larger than the work area shows its left and top part (MultiMonCenterWindowByRect)
inline CenterRect CenterRectInClip(int width, int height, const CenterRect& clip,
                                   const CenterRect& by)
{
    CenterRect r;
    r.left = by.left + (by.right - by.left - width) / 2;
    r.top = by.top + (by.bottom - by.top - height) / 2;
    if (r.left < clip.left)
        r.left = clip.left;
    if (r.top < clip.top)
        r.top = clip.top;
    if (width <= clip.right - clip.left)
    {
        if (r.left + width >= clip.right)
            r.left = clip.right - width;
    }
    else if (r.left > clip.left)
        r.left = clip.left;
    if (height <= clip.bottom - clip.top)
    {
        if (r.top + height >= clip.bottom)
            r.top = clip.bottom - height;
    }
    else if (r.top > clip.top)
        r.top = clip.top;
    r.right = r.left + width;
    r.bottom = r.top + height;
    return r;
}
