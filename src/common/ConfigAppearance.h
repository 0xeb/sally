// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Appearance page of the configuration (CCfgPageAppearance, IDD_CFGPAGE_APPEARANCE), toolkit-neutral: the
// settings the Qt build runs from it, with native's defaults and the profile's names.

#include "PaneInfoLine.h" // PaneInfoLineDefaultContent
#include "artwork/IdentityStyle.h"
#include "configuration/ConfigurationFontSetting.h"

#include <string>

// Configuration.ThemeMode, "Theme mode": THEME_MODE_LIGHT 0 (the default), THEME_MODE_DARK 1, THEME_MODE_SYSTEM 2
constexpr int ConfigThemeLight = 0, ConfigThemeDark = 1, ConfigThemeSystem = 2;

// THUMBNAIL_SIZE_DEFAULT, _MIN, _MAX (consts.h:1542-1544)
constexpr int ConfigThumbnailSizeDefault = 94, ConfigThumbnailSizeMin = 48, ConfigThumbnailSizeMax = 1000;

struct ConfigAppearanceValues
{
    int themeMode = ConfigThemeLight;
    bool singleClick = false; // Configuration.SingleClick, "Single Click": off by default
    // Configuration.FullRowSelect "Full Row Select" (off) and FullRowHighlight "Full Row Highlight" (on); the page
    // keeps them exclusive (dialogs_highlight_registry.cpp:386-387, dialogs_plugins_manager.cpp:2979-2990)
    bool fullRowSelect = false;
    bool fullRowHighlight = true;
    bool iconTincture = true; // Configuration.UseIconTincture, "Use Icon Tincture": the caret's, the selected and hidden rows' icons tinted
    bool panelCaption = true; // Configuration.ShowPanelCaption, "Show Panel Caption": the directory line as a caption
    bool panelZoom = true;    // Configuration.ShowPanelZoom, "Show Panel Zoom": its maximize/restore button
    sally::configuration::FontSetting panelFont; // UseCustomPanelFont "Use Custom Panel Font", LogFont "Panel Font"
    int thumbnailSize = ConfigThumbnailSizeDefault; // Configuration.ThumbnailSize, "Thumbnail Size"
    // Configuration.InfoLineContent, "Information Line Content" (CONFIG_INFOLINECONTENT_REG; the page checks it:
    // ValidateInfoLineItems)
    std::wstring infoLineContent = PaneInfoLineDefaultContent;
    Sally::Artwork::IdentityStyle identity;
    // the Icon Overlays page: EnableCustomIconOverlays "Enable Custom Icon Overlays", DisabledCustomIconOverlays "Disabled
    // Custom Icon Overlays" (configuration/OverlayChoices.h); both take effect at the next start
    bool customOverlays = true;
    std::wstring disabledOverlays;
};

// the page's ttDataFromWindow (dialogs_plugins_manager.cpp:2882): the size kept within THUMBNAIL_SIZE_MIN..MAX
inline int ConfigClampThumbnailSize(int size)
{
    return size < ConfigThumbnailSizeMin ? ConfigThumbnailSizeMin : size > ConfigThumbnailSizeMax ? ConfigThumbnailSizeMax : size;
}

// NormalizeThemeMode: an unknown stored value is Light
inline int ConfigNormalizeThemeMode(int mode)
{
    return mode < ConfigThemeLight || mode > ConfigThemeSystem ? ConfigThemeLight : mode;
}

// DarkMode_ShouldUseDark: Dark is dark, System follows the system's own mode, Light (or high contrast) is light
inline bool ConfigThemeIsDark(int mode, bool systemDark, bool highContrast)
{
    if (highContrast)
        return false;
    mode = ConfigNormalizeThemeMode(mode);
    return mode == ConfigThemeDark || (mode == ConfigThemeSystem && systemDark);
}
