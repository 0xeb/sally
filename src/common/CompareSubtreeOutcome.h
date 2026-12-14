// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

struct CompareSubtreeOutcome
{
    bool Abort;
    bool Select;
    bool CacheSize;
    bool ConsumeCachedSize;
    bool SettleCachedSize;
};

// Only successful/equal sizing results enter the cache. Every subtree admitted
// to the comparison pass consumes that one slot, even if reading it now fails.
inline CompareSubtreeOutcome ResolveCompareSubtreeOutcome(bool sizing, bool succeeded,
                                                          bool different, bool canceled)
{
    if (!succeeded && canceled)
        return {true, false, false, false, false};
    const bool selected = !succeeded || different;
    return {false, selected, sizing && succeeded && !different, !sizing, !sizing && selected};
}
