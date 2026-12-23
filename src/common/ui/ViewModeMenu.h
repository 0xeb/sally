// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "texts.rh2"
#include "MainToolBarButtons.h"

#include <string>

constexpr int ViewTemplateCount = 10;
constexpr int ViewTemplateDefault = 2;

constexpr int ViewTemplateDefaultNameIds[] = {IDS_BRIEF_VIEW, IDS_DETAILED_VIEW, IDS_ICONS_VIEW,
                                              IDS_THUMBNAILS_VIEW, IDS_TILES_VIEW, IDS_TYPES_VIEW};

inline std::wstring ViewModeMenuLabel(const std::wstring& name, int templateIndex)
{
    return name + L"\tAlt+" + std::to_wstring(templateIndex < ViewTemplateCount - 1 ? templateIndex + 1 : 0);
}

struct SortByMenuRow
{
    int textResId;
    int imageIndex;
};
constexpr SortByMenuRow SortByMenuRows[] = {{IDS_COLUMN_MENU_NAME, IDX_TB_SORTBYNAME},
                                            {IDS_COLUMN_MENU_EXT, IDX_TB_SORTBYEXT},
                                            {IDS_COLUMN_MENU_TIME, IDX_TB_SORTBYDATE},
                                            {IDS_COLUMN_MENU_SIZE, IDX_TB_SORTBYSIZE},
                                            {IDS_COLUMN_MENU_ATTR, -1}};
constexpr int SortByDefault = 0;
