// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <string>

namespace sally::ui
{
    struct SyncErrorRect
    {
        int x, y, width, height;
    };

    struct SyncErrorLayout
    {
        SyncErrorRect heading, path, reason, retry, back;
        bool shortCaption;
    };

    template <class TextWidth, class WrappedHeight>
    SyncErrorLayout LayoutSyncError(int panelWidth, int panelHeight, int fontHeight,
                                    const std::wstring& heading, const std::wstring& reason, const std::wstring& retry,
                                    const std::wstring& back, const std::wstring& shortBack, TextWidth measure, WrappedHeight wrapped)
    {
        const int gap = (std::max)(8, fontHeight / 2);
        const int width = (std::max)(0, (std::min)(panelWidth - 4 * gap, fontHeight * 32));
        const int x = (panelWidth - width) / 2;
        const int h1 = wrapped(heading, width) + 4, hp = fontHeight + 6, h2 = wrapped(reason, width) + 4;
        const int retryWidth = measure(retry) + 2 * gap, backWidth = measure(back) + 2 * gap;
        const bool stacked = retryWidth + gap + backWidth > width, shortened = stacked && backWidth > width;
        const int hb = 14 + (stacked ? (std::max)(fontHeight, wrapped(shortened ? shortBack : back, (std::max)(1, width - 2 * gap)))
                                     : fontHeight);
        const int total = h1 + hp + h2 + 4 * gap + (stacked ? 2 * hb + gap : hb);
        const int start = (std::max)(0, (panelHeight - total) / 2), buttons = start + h1 + hp + h2 + 4 * gap;
        return {{x, start, width, h1}, {x, start + h1 + gap, width, hp}, {x, start + h1 + hp + 2 * gap, width, h2}, {x, buttons, stacked ? width : retryWidth, hb}, {stacked ? x : x + retryWidth + gap, stacked ? buttons + hb + gap : buttons, stacked ? width : backWidth, hb}, shortened};
    }
}
