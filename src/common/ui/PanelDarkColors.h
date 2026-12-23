// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../../sal_color_ids.h"

#include <cstdint>
#include <optional>

namespace sally::ui
{
constexpr std::uint32_t PanelRgb(std::uint32_t r, std::uint32_t g, std::uint32_t b)
{
    return r | (g << 8) | (b << 16);
}

constexpr std::optional<std::uint32_t> PanelDarkColor(int colorIndex)
{
    switch (colorIndex)
    {
    case ITEM_FG_SELECTED:
    case ITEM_FG_FOCSEL:
    case FOCUS_ACTIVE_SELECTED:
    case FOCUS_FG_INACTIVE_SELECTED:
    case ICON_BLEND_SELECTED:
    case ICON_BLEND_FOCSEL:
    case THUMBNAIL_FRAME_SELECTED:
    case THUMBNAIL_FRAME_FOCSEL:
        return PanelRgb(255, 209, 102);
    case ITEM_BK_SELECTED:
    case FOCUS_BK_INACTIVE_SELECTED:
        return PanelRgb(43, 62, 82);
    case ITEM_BK_FOCSEL:
        return PanelRgb(36, 75, 112);
    case ITEM_BK_FOCUSED:
    case PROGRESS_BK_SELECTED:
        return PanelRgb(62, 125, 231);
    case ITEM_FG_NORMAL:
    case PROGRESS_FG_NORMAL:
        return PanelRgb(232, 232, 232);
    case ITEM_FG_FOCUSED:
    case ITEM_FG_HIGHLIGHT:
    case PROGRESS_FG_SELECTED:
        return PanelRgb(255, 255, 255);
    case ITEM_BK_NORMAL:
    case FOCUS_BK_INACTIVE_NORMAL:
    case PROGRESS_BK_NORMAL:
        return PanelRgb(30, 30, 30);
    case ITEM_BK_HIGHLIGHT:
    case ACTIVE_CAPTION_BK:
        return PanelRgb(45, 45, 48);
    case FOCUS_ACTIVE_NORMAL:
        return PanelRgb(145, 145, 145);
    case FOCUS_FG_INACTIVE_NORMAL:
        return PanelRgb(120, 120, 120);
    case ICON_BLEND_FOCUSED:
        return PanelRgb(150, 150, 150);
    case HOT_PANEL:
        return PanelRgb(120, 170, 255);
    case HOT_ACTIVE:
        return PanelRgb(170, 200, 255);
    case HOT_INACTIVE:
        return PanelRgb(140, 170, 220);
    case ACTIVE_CAPTION_FG:
        return PanelRgb(235, 235, 235);
    case INACTIVE_CAPTION_FG:
        return PanelRgb(180, 180, 180);
    case INACTIVE_CAPTION_BK:
        return PanelRgb(37, 37, 38);
    default:
        return std::nullopt;
    }
}
}
