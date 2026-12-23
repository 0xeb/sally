// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <vector>

namespace Sally::Update
{

struct ControlBox
{
    int Left = 0;
    int Top = 0;
    int Right = 0;
    int Bottom = 0;
};

inline int FitMessageHeight(std::vector<ControlBox>& controls, std::size_t message, int neededHeight)
{
    if (message >= controls.size())
        return 0;
    ControlBox& text = controls[message];
    const int missing = neededHeight - (text.Bottom - text.Top);
    if (missing <= 0)
        return 0;
    const int below = text.Bottom;
    text.Bottom += missing;
    for (std::size_t i = 0; i < controls.size(); ++i)
    {
        if (i != message && controls[i].Top >= below)
        {
            controls[i].Top += missing;
            controls[i].Bottom += missing;
        }
    }
    return missing;
}

}
