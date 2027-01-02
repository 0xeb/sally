// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneInfoLine.h"
#include "artwork/IdentityStyle.h"
#include "configuration/ConfigurationFontSetting.h"

#include <string>

constexpr int ConfigThemeLight = 0, ConfigThemeDark = 1, ConfigThemeSystem = 2;

constexpr int ConfigThumbnailSizeDefault = 94, ConfigThumbnailSizeMin = 48, ConfigThumbnailSizeMax = 1000;

struct ConfigAppearanceValues
{
    int themeMode = ConfigThemeLight;
    bool singleClick = false;
    bool fullRowSelect = false;
    bool fullRowHighlight = true;
    bool iconTincture = true;
    bool panelCaption = true;
    bool panelZoom = true;
    sally::configuration::FontSetting panelFont;
    int thumbnailSize = ConfigThumbnailSizeDefault;
    std::wstring infoLineContent = PaneInfoLineDefaultContent;
    Sally::Artwork::IdentityStyle identity;
    bool customOverlays = true;
    std::wstring disabledOverlays;
};

inline int ConfigClampThumbnailSize(int size)
{
    return size < ConfigThumbnailSizeMin ? ConfigThumbnailSizeMin : size > ConfigThumbnailSizeMax ? ConfigThumbnailSizeMax : size;
}

inline int ConfigNormalizeThemeMode(int mode)
{
    return mode < ConfigThemeLight || mode > ConfigThemeSystem ? ConfigThemeLight : mode;
}

inline bool ConfigThemeIsDark(int mode, bool systemDark, bool highContrast)
{
    if (highContrast)
        return false;
    mode = ConfigNormalizeThemeMode(mode);
    return mode == ConfigThemeDark || (mode == ConfigThemeSystem && systemDark);
}
