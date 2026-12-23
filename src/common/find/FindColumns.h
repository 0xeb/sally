// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The found items' columns (CFoundFilesListView::InitColumns), toolkit-neutral: Name, Path, Size,
// Date, Time, Attr - their widths from the texts the list measures (LVM_GETSTRINGWIDTH) and the
// list's client width; Path takes what the others leave (which may be less than nothing: the list
// view decides then).

#include <array>

namespace sally::find
{
// the measured widths: "XXXXXXXX.XXX" (Name, unless the configuration keeps one), "000 000 000 000"
// (Size), the longest short date, the longer of a morning's and an evening's time, "ARH" (Attr)
struct FindColumnTexts
{
    int nameWidthSetting = -1; // Configuration.FindColNameWidth (-1: none)
    int name = 0, size = 0, date = 0, time = 0, attributes = 0;
};

inline std::array<int, 6> FindColumnWidths(const FindColumnTexts& t, int clientWidth, int hScrollHeight)
{
    std::array<int, 6> w{};
    w[5] = t.attributes + 20;
    w[4] = t.time + 20;
    w[3] = t.date + 20;
    w[2] = t.size + 20; // up to 1 TB fits
    w[0] = t.nameWidthSetting != -1 ? t.nameWidthSetting : 20 + t.name + 20;
    // cx: the client less a pixel, less the others and SM_CXHSCROLL less a pixel
    w[1] = (clientWidth - 1) - (w[0] + w[2] + w[3] + w[4] + w[5] + hScrollHeight - 1);
    return w;
}
}
