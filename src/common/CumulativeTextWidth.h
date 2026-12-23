// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

namespace sally
{
namespace text
{

inline int CumulativeWidthBefore(const std::vector<int>& widths, int characters)
{
    if (characters <= 0)
        return 0;
    if (static_cast<size_t>(characters) > widths.size())
        return widths.empty() ? 0 : widths.back();
    return widths[static_cast<size_t>(characters) - 1];
}

}
}
