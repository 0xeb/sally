// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <algorithm>

namespace sally::ui
{
    enum PaletteControl { PaletteSearchLabel = 14520, PaletteSearch, PaletteResults, PaletteAvailable, PaletteStatus, PaletteEdit };

    template <class Scale, class Move>
    void PlacePaletteControls(int clientWidth, int clientHeight, Scale scale, Move move)
    {
        const int pad = scale(16), width = clientWidth - 2 * pad, bottom = clientHeight - pad;
        const int button = scale(102), row = scale(28), top = pad + scale(96), listBottom = bottom - scale(128);
        move(PaletteSearchLabel, pad, pad, width, scale(20));
        move(PaletteSearch, pad, pad + scale(24), width, scale(30));
        move(PaletteAvailable, pad, pad + scale(62), width, scale(25));
        move(PaletteResults, pad, top, width, listBottom - top);
        move(PaletteStatus, pad, listBottom + scale(10), width, scale(80));
        move(PaletteEdit, pad, bottom - row, (std::min)(scale(240), width - 2 * button - scale(24)), row);
        move(1, clientWidth - pad - 2 * button - scale(8), bottom - row, button, row);
        move(2, clientWidth - pad - button, bottom - row, button, row);
    }

    template <class Scale, class SetColumn>
    void PlacePaletteColumns(int listWidth, int providerWidth, Scale scale, SetColumn set)
    {
        const int usable = (std::max)(1, listWidth - scale(20));
        const int provider = (std::min)(providerWidth, usable / 3), shortcut = (std::min)(scale(210), usable / 3);
        set(0, (std::max)(1, usable - shortcut - provider));
        set(1, shortcut);
        set(2, provider);
    }
}
