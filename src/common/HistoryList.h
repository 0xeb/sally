// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A history list's update, toolkit-neutral: a value used again moves to the front, a new one is
// inserted there and the last entry drops off (AddValueToWideHistory, which native's histories call;
// the Qt dialogs keep their histories with the same rule).

#include <string>
#include <vector>

// The slot the update takes the value from: the matching entry's index, else the last slot (its
// entry drops off); -1 when the value already is first (nothing changes) or the list holds no slot.
// 'matches(i)' says whether entry i is the value.
template <class Matches>
int HistoryFrontSlot(int capacity, Matches matches)
{
    if (capacity <= 0)
        return -1;
    for (int i = 0; i < capacity; i++)
        if (matches(i))
            return i == 0 ? -1 : i;
    return capacity - 1;
}

// The update on a list of strings ('history' holds at most 'capacity' entries); 'equal' compares
// two values (native's histories compare without case)
template <class Equal>
void HistoryAddToFront(std::vector<std::wstring>& history, int capacity, const std::wstring& value, Equal equal)
{
    if (capacity <= 0 || value.empty()) // nothing typed takes no one's place
        return;
    if (static_cast<int>(history.size()) > capacity)
        history.resize(static_cast<size_t>(capacity));
    const int count = static_cast<int>(history.size());
    int slot = HistoryFrontSlot(capacity, [&](int i) { return i < count && equal(history[static_cast<size_t>(i)], value); });
    if (slot == -1)
        return;
    if (slot >= count) // a free slot: the list grows
    {
        history.insert(history.begin(), value);
        return;
    }
    history.erase(history.begin() + slot);
    history.insert(history.begin(), value);
}
