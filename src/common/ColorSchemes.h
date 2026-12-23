// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// The predefined colour schemes (Sally, Windows Explorer, Norton Commander, DOS Navigator), moved from native's
// sally_entry_lifecycle.cpp so that native and the Qt frontend share one table: each colour an RGBF (the colour with
// its flag byte; SCF_DEFAULT: the system's or the dark palette's colour is used instead), indexed as sal_color_ids.h.

#include "IRegistry.h"
#include "../sal_color_ids.h"

#include <array>

namespace sally::colors
{

constexpr DWORD SchemeDefault = 0x01; // SCF_DEFAULT

constexpr DWORD Rgbf(unsigned r, unsigned g, unsigned b, unsigned f)
{
    return static_cast<DWORD>((r & 0xff) | ((g & 0xff) << 8) | ((b & 0xff) << 16) | ((f & 0xff) << 24));
}

using SchemeTable = std::array<DWORD, NUMBER_OF_COLORS>;

constexpr SchemeTable SallyScheme = {
    // pen colors for frame around item
    Rgbf(0, 0, 0, SchemeDefault),       // FOCUS_ACTIVE_NORMAL
    Rgbf(0, 0, 0, SchemeDefault),       // FOCUS_ACTIVE_SELECTED
    Rgbf(128, 128, 128, 0),             // FOCUS_FG_INACTIVE_NORMAL
    Rgbf(128, 128, 128, 0),             // FOCUS_FG_INACTIVE_SELECTED
    Rgbf(255, 255, 255, SchemeDefault), // FOCUS_BK_INACTIVE_NORMAL
    Rgbf(255, 255, 255, SchemeDefault), // FOCUS_BK_INACTIVE_SELECTED
    // text colors of items in panel
    Rgbf(0, 0, 0, SchemeDefault), // ITEM_FG_NORMAL
    Rgbf(255, 0, 0, 0),           // ITEM_FG_SELECTED
    Rgbf(0, 0, 0, SchemeDefault), // ITEM_FG_FOCUSED
    Rgbf(255, 0, 0, 0),           // ITEM_FG_FOCSEL
    Rgbf(0, 0, 0, SchemeDefault), // ITEM_FG_HIGHLIGHT
    // background colors of items in panel
    Rgbf(255, 255, 255, SchemeDefault), // ITEM_BK_NORMAL
    Rgbf(255, 255, 255, SchemeDefault), // ITEM_BK_SELECTED
    Rgbf(232, 232, 232, 0),             // ITEM_BK_FOCUSED
    Rgbf(232, 232, 232, 0),             // ITEM_BK_FOCSEL
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_BK_HIGHLIGHT
    // colors for icon blend
    Rgbf(255, 128, 128, SchemeDefault), // ICON_BLEND_SELECTED
    Rgbf(128, 128, 128, 0),             // ICON_BLEND_FOCUSED
    Rgbf(255, 0, 0, 0),                 // ICON_BLEND_FOCSEL
    // progress bar colors
    Rgbf(0, 0, 192, SchemeDefault),     // PROGRESS_FG_NORMAL
    Rgbf(255, 255, 255, SchemeDefault), // PROGRESS_FG_SELECTED
    Rgbf(255, 255, 255, SchemeDefault), // PROGRESS_BK_NORMAL
    Rgbf(0, 0, 192, SchemeDefault),     // PROGRESS_BK_SELECTED
    // hot item colors
    Rgbf(0, 0, 255, SchemeDefault),     // HOT_PANEL
    Rgbf(128, 128, 128, SchemeDefault), // HOT_ACTIVE
    Rgbf(128, 128, 128, SchemeDefault), // HOT_INACTIVE
    // panel caption colors
    Rgbf(255, 255, 255, SchemeDefault), // ACTIVE_CAPTION_FG
    Rgbf(0, 0, 128, SchemeDefault),     // ACTIVE_CAPTION_BK
    Rgbf(255, 255, 255, SchemeDefault), // INACTIVE_CAPTION_FG
    Rgbf(128, 128, 128, SchemeDefault), // INACTIVE_CAPTION_BK
    // pen colors for frame around thumbnails
    Rgbf(192, 192, 192, 0), // THUMBNAIL_FRAME_NORMAL
    Rgbf(0, 0, 0, 0),       // THUMBNAIL_FRAME_FOCUSED
    Rgbf(255, 0, 0, 0),     // THUMBNAIL_FRAME_SELECTED
    Rgbf(128, 0, 0, 0),     // THUMBNAIL_FRAME_FOCSEL
};

constexpr SchemeTable ExplorerScheme = {
    Rgbf(0, 0, 0, SchemeDefault),       // FOCUS_ACTIVE_NORMAL
    Rgbf(255, 255, 0, 0),               // FOCUS_ACTIVE_SELECTED
    Rgbf(128, 128, 128, 0),             // FOCUS_FG_INACTIVE_NORMAL
    Rgbf(0, 0, 128, 0),                 // FOCUS_FG_INACTIVE_SELECTED
    Rgbf(255, 255, 255, SchemeDefault), // FOCUS_BK_INACTIVE_NORMAL
    Rgbf(255, 255, 0, 0),               // FOCUS_BK_INACTIVE_SELECTED
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_FG_NORMAL
    Rgbf(255, 255, 255, 0),             // ITEM_FG_SELECTED
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_FG_FOCUSED
    Rgbf(255, 255, 255, 0),             // ITEM_FG_FOCSEL
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_FG_HIGHLIGHT
    Rgbf(255, 255, 255, SchemeDefault), // ITEM_BK_NORMAL
    Rgbf(0, 0, 128, 0),                 // ITEM_BK_SELECTED
    Rgbf(232, 232, 232, 0),             // ITEM_BK_FOCUSED
    Rgbf(0, 0, 128, 0),                 // ITEM_BK_FOCSEL
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_BK_HIGHLIGHT
    Rgbf(0, 0, 128, SchemeDefault),     // ICON_BLEND_SELECTED
    Rgbf(128, 128, 128, 0),             // ICON_BLEND_FOCUSED
    Rgbf(0, 0, 128, 0),                 // ICON_BLEND_FOCSEL
    Rgbf(0, 0, 192, SchemeDefault),     // PROGRESS_FG_NORMAL
    Rgbf(255, 255, 255, SchemeDefault), // PROGRESS_FG_SELECTED
    Rgbf(255, 255, 255, SchemeDefault), // PROGRESS_BK_NORMAL
    Rgbf(0, 0, 192, SchemeDefault),     // PROGRESS_BK_SELECTED
    Rgbf(0, 0, 255, SchemeDefault),     // HOT_PANEL
    Rgbf(128, 128, 128, SchemeDefault), // HOT_ACTIVE
    Rgbf(128, 128, 128, SchemeDefault), // HOT_INACTIVE
    Rgbf(255, 255, 255, SchemeDefault), // ACTIVE_CAPTION_FG
    Rgbf(0, 0, 128, SchemeDefault),     // ACTIVE_CAPTION_BK
    Rgbf(255, 255, 255, SchemeDefault), // INACTIVE_CAPTION_FG
    Rgbf(128, 128, 128, SchemeDefault), // INACTIVE_CAPTION_BK
    Rgbf(192, 192, 192, 0),             // THUMBNAIL_FRAME_NORMAL
    Rgbf(0, 0, 128, 0),                 // THUMBNAIL_FRAME_FOCUSED
    Rgbf(0, 0, 128, 0),                 // THUMBNAIL_FRAME_SELECTED
    Rgbf(0, 0, 128, 0),                 // THUMBNAIL_FRAME_FOCSEL
};

constexpr SchemeTable NortonScheme = {
    Rgbf(0, 128, 128, 0),               // FOCUS_ACTIVE_NORMAL
    Rgbf(0, 128, 128, 0),               // FOCUS_ACTIVE_SELECTED
    Rgbf(0, 128, 128, 0),               // FOCUS_FG_INACTIVE_NORMAL
    Rgbf(0, 128, 128, 0),               // FOCUS_FG_INACTIVE_SELECTED
    Rgbf(0, 0, 128, 0),                 // FOCUS_BK_INACTIVE_NORMAL
    Rgbf(0, 0, 128, 0),                 // FOCUS_BK_INACTIVE_SELECTED
    Rgbf(0, 255, 255, 0),               // ITEM_FG_NORMAL
    Rgbf(255, 255, 0, 0),               // ITEM_FG_SELECTED
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_FG_FOCUSED
    Rgbf(255, 255, 0, 0),               // ITEM_FG_FOCSEL
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_FG_HIGHLIGHT
    Rgbf(0, 0, 128, 0),                 // ITEM_BK_NORMAL
    Rgbf(0, 0, 128, 0),                 // ITEM_BK_SELECTED
    Rgbf(0, 128, 128, 0),               // ITEM_BK_FOCUSED
    Rgbf(0, 128, 128, 0),               // ITEM_BK_FOCSEL
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_BK_HIGHLIGHT
    Rgbf(255, 255, 0, SchemeDefault),   // ICON_BLEND_SELECTED
    Rgbf(128, 128, 128, 0),             // ICON_BLEND_FOCUSED
    Rgbf(255, 255, 0, 0),               // ICON_BLEND_FOCSEL
    Rgbf(0, 0, 192, SchemeDefault),     // PROGRESS_FG_NORMAL
    Rgbf(255, 255, 255, SchemeDefault), // PROGRESS_FG_SELECTED
    Rgbf(255, 255, 255, SchemeDefault), // PROGRESS_BK_NORMAL
    Rgbf(0, 0, 192, SchemeDefault),     // PROGRESS_BK_SELECTED
    Rgbf(0, 0, 255, SchemeDefault),     // HOT_PANEL
    Rgbf(128, 128, 128, SchemeDefault), // HOT_ACTIVE
    Rgbf(128, 128, 128, SchemeDefault), // HOT_INACTIVE
    Rgbf(255, 255, 255, SchemeDefault), // ACTIVE_CAPTION_FG
    Rgbf(0, 0, 128, SchemeDefault),     // ACTIVE_CAPTION_BK
    Rgbf(255, 255, 255, SchemeDefault), // INACTIVE_CAPTION_FG
    Rgbf(128, 128, 128, SchemeDefault), // INACTIVE_CAPTION_BK
    Rgbf(192, 192, 192, 0),             // THUMBNAIL_FRAME_NORMAL
    Rgbf(0, 128, 128, 0),               // THUMBNAIL_FRAME_FOCUSED
    Rgbf(255, 255, 0, 0),               // THUMBNAIL_FRAME_SELECTED
    Rgbf(255, 255, 0, 0),               // THUMBNAIL_FRAME_FOCSEL
};

constexpr SchemeTable NavigatorScheme = {
    Rgbf(0, 128, 128, 0),               // FOCUS_ACTIVE_NORMAL
    Rgbf(0, 128, 128, 0),               // FOCUS_ACTIVE_SELECTED
    Rgbf(0, 128, 128, 0),               // FOCUS_FG_INACTIVE_NORMAL
    Rgbf(0, 128, 128, 0),               // FOCUS_FG_INACTIVE_SELECTED
    Rgbf(0, 0, 128, 0),                 // FOCUS_BK_INACTIVE_NORMAL
    Rgbf(0, 0, 128, 0),                 // FOCUS_BK_INACTIVE_SELECTED
    Rgbf(255, 255, 255, 0),             // ITEM_FG_NORMAL
    Rgbf(255, 255, 0, 0),               // ITEM_FG_SELECTED
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_FG_FOCUSED
    Rgbf(255, 255, 0, 0),               // ITEM_FG_FOCSEL
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_FG_HIGHLIGHT
    Rgbf(80, 80, 80, 0),                // ITEM_BK_NORMAL
    Rgbf(80, 80, 80, 0),                // ITEM_BK_SELECTED
    Rgbf(0, 128, 128, 0),               // ITEM_BK_FOCUSED
    Rgbf(0, 128, 128, 0),               // ITEM_BK_FOCSEL
    Rgbf(0, 0, 0, SchemeDefault),       // ITEM_BK_HIGHLIGHT
    Rgbf(255, 255, 0, SchemeDefault),   // ICON_BLEND_SELECTED
    Rgbf(128, 128, 128, 0),             // ICON_BLEND_FOCUSED
    Rgbf(255, 255, 0, 0),               // ICON_BLEND_FOCSEL
    Rgbf(0, 0, 192, SchemeDefault),     // PROGRESS_FG_NORMAL
    Rgbf(255, 255, 255, SchemeDefault), // PROGRESS_FG_SELECTED
    Rgbf(255, 255, 255, SchemeDefault), // PROGRESS_BK_NORMAL
    Rgbf(0, 0, 192, SchemeDefault),     // PROGRESS_BK_SELECTED
    Rgbf(0, 0, 255, SchemeDefault),     // HOT_PANEL
    Rgbf(173, 182, 205, SchemeDefault), // HOT_ACTIVE
    Rgbf(212, 212, 212, SchemeDefault), // HOT_INACTIVE
    Rgbf(255, 255, 255, SchemeDefault), // ACTIVE_CAPTION_FG
    Rgbf(0, 0, 128, SchemeDefault),     // ACTIVE_CAPTION_BK
    Rgbf(255, 255, 255, SchemeDefault), // INACTIVE_CAPTION_FG
    Rgbf(128, 128, 128, SchemeDefault), // INACTIVE_CAPTION_BK
    Rgbf(192, 192, 192, 0),             // THUMBNAIL_FRAME_NORMAL
    Rgbf(0, 128, 128, 0),               // THUMBNAIL_FRAME_FOCUSED
    Rgbf(255, 255, 0, 0),               // THUMBNAIL_FRAME_SELECTED
    Rgbf(255, 255, 0, 0),               // THUMBNAIL_FRAME_FOCSEL
};

// a predefined scheme's table by its "Color Scheme" number (0-3); nullptr for Custom (4) and anything else
constexpr const SchemeTable* PredefinedScheme(DWORD number)
{
    switch (number)
    {
    case 0: return &SallyScheme;
    case 1: return &ExplorerScheme;
    case 2: return &NortonScheme;
    case 3: return &NavigatorScheme;
    default: return nullptr;
    }
}

} // namespace sally::colors
