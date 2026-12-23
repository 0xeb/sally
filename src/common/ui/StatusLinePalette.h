// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ColorHls.h"
#include "MainFramePalette.h"

struct StatusLineCaptionColors
{
    SalRgb ActiveBk;
    SalRgb ActiveText;
    SalRgb InactiveBk;
    SalRgb InactiveText;
};

constexpr StatusLineCaptionColors StatusLineDarkCaption = {
    {45, 45, 48},
    {235, 235, 235},
    {37, 37, 38},
    {180, 180, 180},
};

constexpr SalRgb StatusLineDarkInfoText = {232, 232, 232};

inline int StatusLineGray(SalRgb c)
{
    const int brightness = (55 * c.R + 183 * c.G + 19 * c.B) / 255;
    return brightness > 255 ? 255 : brightness;
}

inline SalRgb StatusLineInactiveCaptionText(SalRgb inactiveBk, SalRgb captionText, SalRgb inactiveCaptionText)
{
    const int bk = StatusLineGray(inactiveBk);
    const int active = StatusLineGray(captionText) - bk;
    const int inactive = StatusLineGray(inactiveCaptionText) - bk;
    return (active < 0 ? -active : active) >= (inactive < 0 ? -inactive : inactive) ? captionText : inactiveCaptionText;
}

inline StatusLineCaptionColors StatusLineLightCaption(SalRgb activeCaption, SalRgb captionText, SalRgb inactiveCaption,
                                                     SalRgb inactiveCaptionText)
{
    return {activeCaption, captionText, inactiveCaption,
            StatusLineInactiveCaptionText(inactiveCaption, captionText, inactiveCaptionText)};
}

inline SalRgb StatusLineHotText(const StatusLineCaptionColors& caption, bool active, bool dark)
{
    if (dark)
        return active ? SalRgb{170, 200, 255} : SalRgb{140, 170, 220};
    const SalRgb text = active ? caption.ActiveText : caption.InactiveText;
    const SalRgb bk = active ? caption.ActiveBk : caption.InactiveBk;
    const std::uint32_t hot = sally::ui::ColorHilight(sally::ui::ColorRgb(text.R, text.G, text.B), sally::ui::ColorRgb(bk.R, bk.G, bk.B));
    return {static_cast<std::uint8_t>(hot & 0xFF), static_cast<std::uint8_t>((hot >> 8) & 0xFF),
            static_cast<std::uint8_t>((hot >> 16) & 0xFF)};
}
