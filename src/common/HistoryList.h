// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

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

template <class Equal>
void HistoryAddToFront(std::vector<std::wstring>& history, int capacity, const std::wstring& value, Equal equal)
{
    if (capacity <= 0 || value.empty())
        return;
    if (static_cast<int>(history.size()) > capacity)
        history.resize(static_cast<size_t>(capacity));
    const int count = static_cast<int>(history.size());
    int slot = HistoryFrontSlot(capacity, [&](int i) { return i < count && equal(history[static_cast<size_t>(i)], value); });
    if (slot == -1)
        return;
    if (slot >= count)
    {
        history.insert(history.begin(), value);
        return;
    }
    history.erase(history.begin() + slot);
    history.insert(history.begin(), value);
}
