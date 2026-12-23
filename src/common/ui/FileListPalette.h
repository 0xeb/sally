// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ColorHls.h"
#include "MainFramePalette.h"
#include "PanelDarkColors.h"

struct FileListColors
{
    SalRgb NormalText;
    SalRgb NormalBk;
    SalRgb FocusedText;
    SalRgb FocusedBk;
    SalRgb HighlightText;
    SalRgb HighlightBk;
    SalRgb FocusFrame;
    SalRgb IconFocused;
    SalRgb SelectedText;
    SalRgb SelectedBk;
    SalRgb FocSelText;
    SalRgb FocSelBk;
    SalRgb FocusFrameSelected;
    SalRgb IconSelected;
    SalRgb IconFocSel;
    SalRgb FocusInactiveFrame;
    SalRgb FocusInactiveBk;
    SalRgb FocusInactiveFrameSelected;
    SalRgb FocusInactiveBkSelected;
    SalRgb ThumbnailNormal;
    SalRgb ThumbnailFocused;
    SalRgb ThumbnailSelected;
    SalRgb ThumbnailFocSel;
    SalRgb HotPanel;
};

constexpr SalRgb FileListDarkRgb(int colorIndex)
{
    const std::uint32_t c = *sally::ui::PanelDarkColor(colorIndex);
    return {static_cast<unsigned char>(c & 0xFF), static_cast<unsigned char>((c >> 8) & 0xFF),
            static_cast<unsigned char>((c >> 16) & 0xFF)};
}

constexpr FileListColors FileListDarkColors = {
    FileListDarkRgb(ITEM_FG_NORMAL),        FileListDarkRgb(ITEM_BK_NORMAL),
    FileListDarkRgb(ITEM_FG_FOCUSED),       FileListDarkRgb(ITEM_BK_FOCUSED),
    FileListDarkRgb(ITEM_FG_HIGHLIGHT),     FileListDarkRgb(ITEM_BK_HIGHLIGHT),
    FileListDarkRgb(FOCUS_ACTIVE_NORMAL),   FileListDarkRgb(ICON_BLEND_FOCUSED),
    FileListDarkRgb(ITEM_FG_SELECTED),      FileListDarkRgb(ITEM_BK_SELECTED),
    FileListDarkRgb(ITEM_FG_FOCSEL),        FileListDarkRgb(ITEM_BK_FOCSEL),
    FileListDarkRgb(FOCUS_ACTIVE_SELECTED), FileListDarkRgb(ICON_BLEND_SELECTED),
    FileListDarkRgb(ICON_BLEND_FOCSEL),
    FileListDarkRgb(FOCUS_FG_INACTIVE_NORMAL), FileListDarkRgb(FOCUS_BK_INACTIVE_NORMAL),
    FileListDarkRgb(FOCUS_FG_INACTIVE_SELECTED), FileListDarkRgb(FOCUS_BK_INACTIVE_SELECTED),
    {192, 192, 192}, {0, 0, 0}, FileListDarkRgb(THUMBNAIL_FRAME_SELECTED), FileListDarkRgb(THUMBNAIL_FRAME_FOCSEL),
    FileListDarkRgb(HOT_PANEL),
};

inline FileListColors FileListSchemeColors(const std::uint32_t* scheme, bool customScheme, bool dark,
                                           const FileListColors& base)
{
    FileListColors out = base;
    struct Field
    {
        SalRgb FileListColors::*member;
        int index;
    };
    static constexpr Field fields[] = {
        {&FileListColors::NormalText, ITEM_FG_NORMAL},
        {&FileListColors::NormalBk, ITEM_BK_NORMAL},
        {&FileListColors::FocusedText, ITEM_FG_FOCUSED},
        {&FileListColors::FocusedBk, ITEM_BK_FOCUSED},
        {&FileListColors::HighlightText, ITEM_FG_HIGHLIGHT},
        {&FileListColors::HighlightBk, ITEM_BK_HIGHLIGHT},
        {&FileListColors::FocusFrame, FOCUS_ACTIVE_NORMAL},
        {&FileListColors::IconFocused, ICON_BLEND_FOCUSED},
        {&FileListColors::SelectedText, ITEM_FG_SELECTED},
        {&FileListColors::SelectedBk, ITEM_BK_SELECTED},
        {&FileListColors::FocSelText, ITEM_FG_FOCSEL},
        {&FileListColors::FocSelBk, ITEM_BK_FOCSEL},
        {&FileListColors::FocusFrameSelected, FOCUS_ACTIVE_SELECTED},
        {&FileListColors::IconSelected, ICON_BLEND_SELECTED},
        {&FileListColors::IconFocSel, ICON_BLEND_FOCSEL},
        {&FileListColors::FocusInactiveFrame, FOCUS_FG_INACTIVE_NORMAL},
        {&FileListColors::FocusInactiveBk, FOCUS_BK_INACTIVE_NORMAL},
        {&FileListColors::FocusInactiveFrameSelected, FOCUS_FG_INACTIVE_SELECTED},
        {&FileListColors::FocusInactiveBkSelected, FOCUS_BK_INACTIVE_SELECTED},
        {&FileListColors::ThumbnailNormal, THUMBNAIL_FRAME_NORMAL},
        {&FileListColors::ThumbnailFocused, THUMBNAIL_FRAME_FOCUSED},
        {&FileListColors::ThumbnailSelected, THUMBNAIL_FRAME_SELECTED},
        {&FileListColors::ThumbnailFocSel, THUMBNAIL_FRAME_FOCSEL},
        {&FileListColors::HotPanel, HOT_PANEL},
    };
    for (const Field& f : fields)
    {
        const std::uint32_t stored = scheme[f.index];
        const bool flaggedDefault = (stored & 0x01000000u) != 0;
        bool useBase;
        if (dark)
            useBase = (!customScheme || flaggedDefault) && sally::ui::PanelDarkColor(f.index).has_value();
        else
            useBase = flaggedDefault;
        if (!useBase)
            out.*f.member = {static_cast<unsigned char>(stored & 0xFF), static_cast<unsigned char>((stored >> 8) & 0xFF),
                             static_cast<unsigned char>((stored >> 16) & 0xFF)};
    }
    return out;
}

inline FileListColors FileListLightColors(SalRgb window, SalRgb windowText, SalRgb hot = {0, 102, 204})
{
    const std::uint32_t h = sally::ui::ColorFullRowHighlight(sally::ui::ColorRgb(window.R, window.G, window.B));
    const SalRgb highlight = {static_cast<unsigned char>(h & 0xFF), static_cast<unsigned char>((h >> 8) & 0xFF),
                              static_cast<unsigned char>((h >> 16) & 0xFF)};
    return {windowText, window,     windowText, {232, 232, 232}, windowText, highlight,       windowText, {128, 128, 128},
            {255, 0, 0}, window,    {255, 0, 0}, {232, 232, 232}, windowText, {255, 128, 128}, {255, 0, 0},
            {128, 128, 128}, window, {128, 128, 128}, window,
            {192, 192, 192}, {0, 0, 0}, {255, 0, 0}, {128, 0, 0},
            hot};
}
