// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>

namespace sally::find
{
struct FindColumnTexts
{
    int nameWidthSetting = -1;
    int name = 0, size = 0, date = 0, time = 0, attributes = 0;
};

inline std::array<int, 6> FindColumnWidths(const FindColumnTexts& t, int clientWidth, int hScrollHeight)
{
    std::array<int, 6> w{};
    w[5] = t.attributes + 20;
    w[4] = t.time + 20;
    w[3] = t.date + 20;
    w[2] = t.size + 20;
    w[0] = t.nameWidthSetting != -1 ? t.nameWidthSetting : 20 + t.name + 20;
    w[1] = (clientWidth - 1) - (w[0] + w[2] + w[3] + w[4] + w[5] + hScrollHeight - 1);
    return w;
}
}
