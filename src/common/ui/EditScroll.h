// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <functional>

inline int EditScrollFirstChar(int length, int caret, int firstChar, int room, const std::function<int(int)>& before)
{
    const bool past = firstChar > length;
    firstChar = std::clamp(firstChar, 0, length);
    int x = before(caret) - before(firstChar);
    if (x < 0 || (past && x == 0 && firstChar > 0))
    {
        const int goal = room / 3;
        do
        {
            firstChar--;
            x = before(caret) - before(firstChar);
        } while (x < goal && firstChar > 0);
    }
    else if (x > room)
    {
        const int goal = room - room / 3;
        int last = 0;
        do
        {
            firstChar++;
            x = before(caret) - before(firstChar);
            last = before(length) - before(firstChar);
        } while (x > goal && last > room && firstChar < length);
    }
    return firstChar;
}
