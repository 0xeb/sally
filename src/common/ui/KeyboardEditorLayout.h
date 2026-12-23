// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <algorithm>

namespace sally::ui::keyboard
{
    enum ControlId
    {
        QueryLabel = 14700,
        Query,
        Commands,
        BindingLabel,
        Bindings,
        ContextLabel,
        Context,
        Record,
        Recorded,
        Add,
        Replace,
        Remove,
        Reset,
        Swap,
        Apply,
        Status
    };

    template <class Scale, class Move>
    int PlaceControls(int width, int height, Scale scale, Move move)
    {
        const int pad = scale(16), gap = scale(8), right = width / 2 + gap, pane = width - right - pad;
        const int bottom = height - pad;
        int status = bottom - scale(100), top = scale(88), statusHeight = scale(58);
        const bool compact = top + scale(324) + gap > status;
        if (compact)
        {
            top = scale(76);
            statusHeight = scale(36);
            status = bottom - scale(28) - gap - statusHeight;
        }
        move(QueryLabel, pad, pad, width - 2 * pad, scale(20));
        move(Query, pad, scale(42), width - 2 * pad, scale(30));
        move(Commands, pad, top, right - 2 * pad, status - top - gap);
        const int label = scale(compact ? 18 : 20), row = scale(compact ? 26 : 28);
        const int aliases = compact ? (std::max)(scale(28), (std::min)(scale(112), status - gap - top - scale(180))) : scale(112);
        const int bindingsY = compact ? top + label + scale(4) : top + scale(24);
        const int contextLabelY = compact ? bindingsY + aliases + gap : top + scale(146);
        const int contextY = compact ? contextLabelY + label + scale(4) : top + scale(170);
        const int recordY = compact ? contextY + row + gap : top + scale(212);
        const int editY = compact ? recordY + row + gap : top + scale(254);
        move(BindingLabel, right, top, pane, label);
        move(Bindings, right, bindingsY, pane, aliases);
        move(ContextLabel, right, contextLabelY, pane, label);
        move(Context, right, contextY, pane, scale(180));
        move(Record, right, recordY, scale(132), row);
        move(Recorded, right + scale(140), recordY, pane - scale(140), row);
        const int button = (pane - 3 * gap) / 4;
        const int edits[] = {Add, Replace, Remove, Reset};
        for (int i = 0; i < 4; ++i)
            move(edits[i], right + i * (button + gap), editY, button, row);
        move(Swap, right, compact ? editY + row + gap : top + scale(296), pane, row);
        move(Status, pad, status, width - 2 * pad, statusHeight);
        const int wide = scale(110);
        move(Apply, width - pad - 3 * wide - 2 * gap, bottom - scale(28), wide, scale(28));
        move(1, width - pad - 2 * wide - gap, bottom - scale(28), wide, scale(28));
        move(2, width - pad - wide, bottom - scale(28), wide, scale(28));
        return right - 2 * pad - scale(26);
    }
}
