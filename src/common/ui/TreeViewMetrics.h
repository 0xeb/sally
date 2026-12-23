// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>

namespace sally::ui
{
    inline constexpr int TreeMinimumIndent = 19;
    inline int TreeRowHeight(int fontHeight, int imageHeight)
    {
        return (std::max)({16, fontHeight + 3, imageHeight}) & ~1;
    }
}
