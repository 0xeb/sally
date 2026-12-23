// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ConfigChangeDrive.h"
#include "common/ConfigAppearance.h"
#include "common/configuration/ConfigurationFontSetting.h"
#include "common/ConfigColors.h"
#include "common/ConfigMainWindow.h"
#include "QtMainClientSpec.h"
#include "QtMainToolBarSpec.h"
#include "common/PluginRecordsConfig.h"
#include "common/ui/IconPixels.h"
#include "common/ui/MainFramePalette.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
enum class QtMainFrameIconIdentity
{
    SallyDefault
};

enum class QtMainFrameShowState
{
    Normal,
    Minimized,
    Maximized
};

enum class QtMainFrameTheme
{
    Light,
    Dark,
    System
};

struct QtMainFrameRect
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;

    int Width() const
    {
        return right - left;
    }

    int Height() const
    {
        return bottom - top;
    }
};

struct QtMainFrameSize
{
    int width = 0;
    int height = 0;
};

struct QtMainFrameIdentityFacts
{
    std::wstring productName;
    std::wstring version;
    std::wstring platform;
    std::wstring administratorLabel;
    bool runningAsAdministrator = false;
};

constexpr int NativeDefaultTopRebarHeight96 = 75;

struct QtTopRebarSpec
{
    int height = 0;
};

struct QtConfigurationMemory
{
    int lastPage = 0;
    int height = 0;
    bool viewersExpanded = false;
    bool packersExpanded = false;
};

struct QtMenuFontSpec
{
    std::wstring face = L"Tahoma";
    int pixelSize = 11;
    int weight = 400;
    bool italic = false;
    bool fixedPitch = false;
    bool grayscale = false;
};

struct QtToolTipLook
{
    QtMenuFontSpec font;
    SalRgb border{0, 0, 0};
    SalRgb background{255, 255, 255};
    SalRgb text{0, 0, 0};
    int cursorHeight = 0;
    int doubleClickTime = 500;
};

struct QtMenuPopupRow
{
    std::wstring text;
    bool separator = false;
    bool submenu = false;
    int imageIndex = -1;
    bool unavailable = false;
    unsigned id = 0;
    bool radio = false;
    bool checked = false;
    std::vector<QtMenuPopupRow> children;
    SalIconPixels icon;
    bool iconViaList = false;
    bool isDefault = false;
    std::function<std::vector<QtMenuPopupRow>()> fill;
    std::vector<std::uint32_t> bitmap;
    int bitmapWidth = 0;
    int bitmapHeight = 0;
    bool ownerDrawn = false;
    bool callbackIcon = false;
    std::function<void(int& width, int& height)> measure;
    struct DrawRequest
    {
        int x = 0, width = 0, height = 0;
        bool selected = false;
        SalRgb text{0, 0, 0}, background{255, 255, 255};
        QtMenuFontSpec font;
    };
    std::function<void(std::vector<std::uint32_t>& pixels, int pixelsWidth, const DrawRequest& request)> draw;
};

struct LiveDriveMenuTexts
{
    std::wstring documents;
    std::wstring network;
    std::wstring otherPanel;
};

struct QtMenuBarSpec
{
    std::vector<std::wstring> labels;
    std::vector<std::vector<QtMenuPopupRow>> popups;
    std::vector<unsigned> popupIds;
    std::function<std::vector<std::vector<QtMenuPopupRow>>(unsigned char skill)> popupsForSkill;
    std::wstring executeAction;
    std::string arrowFile;
};

struct QtMainFrameSpec
{
    class QtProfileCatalog* profiles = nullptr;
    configuration::FontSetting dialogFont;
    int keyboardCues = -1;
    std::wstring versionText;
    std::wstring title;
    std::wstring pluginsDirectory;
    sally::plugins::PluginsConfigValues plugins;
    sally::plugins::ConfigurationStore pluginStore;
    bool useTitlePrefixForced = false;
    std::wstring titlePrefixForced;
    int mainWindowIconIndex = 0;
    int mainWindowIconIndexForced = -1;
    int EffectiveMainWindowIconIndex() const
    {
        const int idx = mainWindowIconIndexForced >= 0 ? mainWindowIconIndexForced : mainWindowIconIndex;
        return (idx >= 0 && idx <= 5) ? idx : 0;
    }
    QtMainFrameIconIdentity iconIdentity = QtMainFrameIconIdentity::SallyDefault;
    QtMainFrameRect normalRect;
    QtMainFrameSize defaultSize;
    QtMainFrameSize minimumSize;
    QtMainFrameShowState showState = QtMainFrameShowState::Normal;
    QtMainFrameTheme theme = QtMainFrameTheme::Light;
    bool usePhysicalNormalRect = false;
    bool topmost = false;
    QtTopRebarSpec topRebar;
    QtMenuBarSpec menuBar;
    QtDropDownSpec dropDowns;
    bool hotPathsStored = false;
    std::vector<QtDriveBarSpec::Item> driveMenu;
    LiveDriveMenuTexts liveDriveMenu;
    std::vector<QtDriveBarSpec::Item> driveVolumes;
    QtDriveBarSpec::Item driveBarDocuments;
    ConfigChangeDriveValues changeDrive;
    QtTopToolBarSpec topToolBar;
    QtTopToolBarSpec middleToolBar = [] {
        QtTopToolBarSpec bar;
        bar.visible = false;
        bar.vertical = true;
        bar.kind = MainToolBarKind::Middle;
        return bar;
    }();
    std::wstring leftToolBar = MainToolBarDefaultLeft;
    std::wstring rightToolBar = MainToolBarDefaultRight;
    bool alwaysOnTop = false;
    bool confirmAlwaysOnTop = true;
    ConfigMainWindowValues mainWindow;
    ConfigAppearanceValues appearance;
    sally::colors::ColorsValues colors;
    bool hotPathAutoConfig = true;
    int skillLevel = 2;
    std::wstring language;
    std::wstring languageLoaded;
    std::wstring configurationFile;
    std::wstring exportFolder;
    QtConfigurationMemory configuration;
    QtPluginBarSpec pluginBar;
    QtIconTextBarSpec userMenuBar;
    QtIconTextBarSpec hotPathsBar = [] {
        QtIconTextBarSpec bar;
        bar.kind = QtIconTextBarSpec::Kind::HotPaths;
        return bar;
    }();
    QtDriveBarSpec driveBar;
    QtDriveBarSpec driveBar2 = [] {
        QtDriveBarSpec hidden;
        hidden.visible = false;
        return hidden;
    }();
    QtMainClientSpec client;
    MainBars bars;
    bool barsStored = false;
};

inline std::wstring BuildQtMainFrameTitle(const QtMainFrameIdentityFacts& facts)
{
    std::wstring title = facts.productName;
    title += L" ";
    title += facts.version;
    title += L" (";
    title += facts.platform;
    title += L")";
    if (facts.runningAsAdministrator)
    {
        title += L" (";
        title += facts.administratorLabel;
        title += L")";
    }
    return title;
}

inline QtMainFrameSpec MakeQtMainFrameSpec(const QtMainFrameIdentityFacts& facts,
                                           QtMainFrameTheme theme = QtMainFrameTheme::Light)
{
    QtMainFrameSpec spec;
    spec.title = BuildQtMainFrameTitle(facts);
    spec.versionText = facts.productName + L" " + facts.version + (facts.platform.empty() ? L"" : L" (" + facts.platform + L")");
    spec.defaultSize = {1024, 720};
    spec.minimumSize = {320, 240};
    spec.showState = QtMainFrameShowState::Normal;
    spec.theme = theme;
    spec.topmost = false;
    spec.topRebar.height = NativeDefaultTopRebarHeight96;
    return spec;
}
}
