// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/PanelDarkColors.h"

#include <cstdint>

namespace sally::ui
{

constexpr std::uint32_t SchemeDefaultFlag = 0x01000000;

constexpr std::uint32_t ResolveSchemeColor(int colorIndex, std::uint32_t stored, bool dark, bool customScheme)
{
    const std::uint32_t rgb = stored & 0x00ffffff;
    if (!dark || (customScheme && (stored & SchemeDefaultFlag) == 0))
        return rgb;
    if (const auto defaultColor = PanelDarkColor(colorIndex))
        return *defaultColor;
    return rgb;
}

}
