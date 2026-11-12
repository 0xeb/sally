// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "command_actions.h"
#include "dialog_action_endpoint.h"
#include "pictview.rh2"
#include "lang/lang.rh"
#include <cstdint>
#include <cwchar>

#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif

namespace pictview
{
namespace
{
constexpr ViewerActionDefinition Actions[] = {
    {L"source.previous", CMD_FILE_PREV, CMD_FILE_PREV, IDS_MENU_FILE_PREV},
    {L"source.next", CMD_FILE_NEXT, CMD_FILE_NEXT, IDS_MENU_FILE_NEXT},
    {L"source.previous-selected", CMD_FILE_PREVSELFILE, CMD_FILE_PREVSELFILE, IDS_MENU_FILE_PREVSEL},
    {L"source.next-selected", CMD_FILE_NEXTSELFILE, CMD_FILE_NEXTSELFILE, IDS_MENU_FILE_NEXTSEL},
    {L"source.first", CMD_FILE_FIRST, CMD_FILE_FIRST, IDS_MENU_FILE_FIRST},
    {L"source.last", CMD_FILE_LAST, CMD_FILE_LAST, IDS_MENU_FILE_LAST},
    {L"source.toggle-selection", CMD_FILE_TOGGLESELECT, CMD_FILE_TOGGLESELECT, IDS_MENU_FILE_SELCRCFILE},
    {L"source.toggle-previous", CMD_FILE_TOGGLESELECT_PREV, CMD_FILE_TOGGLESELECT_PREV, IDS_MENU_FILE_SELPREV},
    {L"source.toggle-next", CMD_FILE_TOGGLESELECT_NEXT, CMD_FILE_TOGGLESELECT_NEXT, IDS_MENU_FILE_SELNEXT},
    {L"source.focus", CMD_IMG_FOCUS, CMD_IMG_FOCUS, IDS_MENU_FILE_FOCUS},
    {L"viewer.open", CMD_OPEN, CMD_OPEN, IDS_MENU_FILE_OPEN},
    {L"viewer.reload", CMD_RELOAD, CMD_RELOAD, IDS_MENU_FILE_REFRESH},
    {L"viewer.save-as", CMD_SAVEAS, CMD_SAVEAS, IDS_MENU_FILE_SAVEAS},
    {L"viewer.screen-capture", CMD_CAPTURE, CMD_CAPTURE, IDS_MENU_FILE_CAPTURE},
    {L"viewer.wallpaper-center", CMD_WALLPAPER_CENTER, CMD_WALLPAPER_CENTER, IDS_MENU_WALLPARER_CENTER},
    {L"viewer.wallpaper-tile", CMD_WALLPAPER_TILE, CMD_WALLPAPER_TILE, IDS_MENU_WALLPARER_TILE},
    {L"viewer.wallpaper-stretch", CMD_WALLPAPER_STRETCH, CMD_WALLPAPER_STRETCH, IDS_MENU_WALLPARER_STRETCH},
    {L"viewer.wallpaper-restore", CMD_WALLPAPER_RESTORE, CMD_WALLPAPER_RESTORE, IDS_MENU_WALLPARER_RESTORE},
    {L"viewer.wallpaper-none", CMD_WALLPAPER_NONE, CMD_WALLPAPER_NONE, IDS_MENU_WALLPARER_NONE},
    {L"viewer.properties", CMD_IMG_PROP, CMD_IMG_PROP, IDS_MENU_FILE_PROP},
    {L"viewer.metadata-details", CMD_IMG_EXIF, CMD_IMG_EXIF, IDS_MENU_FILE_EXIF},
    {L"viewer.histogram", CMD_IMG_HISTOGRAM, CMD_IMG_HISTOGRAM, IDS_MENU_FILE_HISTOGRAM},
    {L"viewer.rename-file", CMD_IMG_RENAME, CMD_IMG_RENAME, IDS_MENU_FILE_RENAME},
    {L"viewer.copy-file-to", CMD_IMG_COPYTO, CMD_IMG_COPYTO, IDS_MENU_FILE_COPYTO},
    {L"viewer.delete-file", CMD_IMG_DELETE, CMD_IMG_DELETE, IDS_MENU_FILE_DELETE},
    {L"viewer.print", CMD_PRINT, CMD_PRINT, IDS_MENU_FILE_PRINT},
    {L"viewer.close", CMD_EXIT, CMD_EXIT, IDS_MENU_FILE_EXIT},
    {L"viewer.copy", CMD_COPY, CMD_COPY, IDS_MENU_EDIT_COPY},
    {L"viewer.paste", CMD_PASTE, CMD_PASTE, IDS_MENU_EDIT_PASTE},
    {L"viewer.select-all", CMD_SELECTALL, CMD_SELECTALL, IDS_MENU_EDIT_SELECTALL},
    {L"viewer.deselect", CMD_DESELECT, CMD_DESELECT, IDS_MENU_EDIT_DESELECT},
    {L"viewer.crop", CMD_CROP, CMD_CROP, IDS_MENU_EDIT_CROP},
    {L"viewer.rotate-left", CMD_ROTATE_LEFT, CMD_ROTATE_LEFT, IDS_MENU_EDIT_LEFT},
    {L"viewer.rotate-right", CMD_ROTATE_RIGHT, CMD_ROTATE_RIGHT, IDS_MENU_EDIT_RIGHT},
    {L"viewer.rotate180", CMD_ROTATE180, CMD_ROTATE180, IDS_MENU_EDIT_180},
    {L"viewer.flip-horizontal", CMD_MIRROR_HOR, CMD_MIRROR_HOR, IDS_MENU_EDIT_FLIPH},
    {L"viewer.flip-vertical", CMD_MIRROR_VERT, CMD_MIRROR_VERT, IDS_MENU_EDIT_FLIPV},
    {L"viewer.zoom-in", CMD_ZOOM_IN, CMD_ZOOM_IN, IDS_MENU_VIEW_ZOOMIN},
    {L"viewer.zoom-out", CMD_ZOOM_OUT, CMD_ZOOM_OUT, IDS_MENU_VIEW_ZOOMOUT},
    {L"viewer.zoom-to", CMD_ZOOM_TO, CMD_ZOOM_TO, IDS_MENU_VIEW_ZOOM},
    {L"viewer.fit-whole", CMD_ZOOMWHOLE, CMD_ZOOMWHOLE, IDS_MENU_VIEW_WHOLE},
    {L"viewer.fit-width", CMD_ZOOMWIDTH, CMD_ZOOMWIDTH, IDS_MENU_VIEW_WIDTH},
    {L"viewer.actual-size", CMD_ZOOMACTUAL, CMD_ZOOMACTUAL, IDS_MENU_VIEW_ACTUAL},
    {L"viewer.resize-window-to-fit", CMD_ZOOMWINDOW, CMD_ZOOMWINDOW, IDS_MENU_VIEW_WINDOW},
    {L"viewer.toggle-toolbar", CMD_TOOLBAR, CMD_TOOLBAR, IDS_MENU_VIEW_TOOLBAR},
    {L"viewer.toggle-statusbar", CMD_STATUSBAR, CMD_STATUSBAR, IDS_MENU_VIEW_STATUSBAR},
    {L"viewer.full-screen", CMD_FULLSCREEN, CMD_FULLSCREEN, IDS_MENU_VIEW_FULLSCREEN},
    {L"viewer.prev-frame", CMD_PREVPAGE, CMD_PREVPAGE, IDS_MENU_PREVPAGE},
    {L"viewer.next-frame", CMD_NEXTPAGE, CMD_NEXTPAGE, IDS_MENU_NEXTPAGE},
    {L"viewer.first-frame", CMD_FIRSTPAGE, CMD_FIRSTPAGE, IDS_MENU_FIRSTPAGE},
    {L"viewer.last-frame", CMD_LASTPAGE, CMD_LASTPAGE, IDS_MENU_LASTPAGE},
    {L"viewer.go-to-frame", CMD_PAGE, CMD_PAGE, IDS_MENU_PAGE},
    {L"viewer.toggle-animation", CMD_ANIMATION, CMD_ANIMATION, IDS_MENU_ANIMATION},
    {L"viewer.tool-hand", CMD_TOOLS_HAND, CMD_TOOLS_HAND, IDS_MENU_TOOLS_HAND},
    {L"viewer.tool-zoom", CMD_TOOLS_ZOOM, CMD_TOOLS_ZOOM, IDS_MENU_TOOLS_ZOOM},
    {L"viewer.tool-select", CMD_TOOLS_SELECT, CMD_TOOLS_SELECT, IDS_MENU_TOOLS_SELECT},
    {L"viewer.toggle-pipette", CMD_TOOLS_PIPETTE, CMD_TOOLS_PIPETTE, IDS_MENU_TOOLS_PICK},
    {L"viewer.configuration", CMD_CFG, CMD_CFG, IDS_MENU_TOOLS_OPTIONS},
    {L"viewer.help-contents", CMD_HELP_CONTENTS, CMD_HELP_CONTENTS, IDS_MENU_HELP_CONTENTS},
    {L"viewer.help-index", CMD_HELP_INDEX, CMD_HELP_INDEX, IDS_MENU_HELP_INDEX},
    {L"viewer.help-search", CMD_HELP_SEARCH, CMD_HELP_SEARCH, IDS_MENU_HELP_SEARCH},
    {L"viewer.about", CMD_ABOUT, CMD_ABOUT, IDS_MENU_HELP_ABOUT},
    {L"viewer.zoom-max", CMD_ZOOM_INMAX, CMD_ZOOM_INMAX, IDS_MENU_VIEW_ZOOMIN},
    {L"viewer.page-up-preference", 60001, 60001, IDS_MENU_PREVPAGE},
    {L"viewer.page-down-preference", 60002, 60002, IDS_MENU_NEXTPAGE},
    {L"viewer.zoom.6", 62006, 62006, IDS_PV_ZOOM_6, 600},
    {L"viewer.zoom.12", 62012, 62012, IDS_PV_ZOOM_12, 1200},
    {L"viewer.zoom.25", 62025, 62025, IDS_PV_ZOOM_25, 2500},
    {L"viewer.zoom.50", 62050, 62050, IDS_PV_ZOOM_50, 5000},
    {L"viewer.zoom.75", 62075, 62075, IDS_PV_ZOOM_75, 7500},
    {L"viewer.zoom.100", 62100, 62100, IDS_PV_ZOOM_100, 10000},
    {L"viewer.zoom.125", 62125, 62125, IDS_PV_ZOOM_125, 12500},
    {L"viewer.zoom.150", 62150, 62150, IDS_PV_ZOOM_150, 15000},
    {L"viewer.zoom.200", 62200, 62200, IDS_PV_ZOOM_200, 20000},
    {L"viewer.zoom.400", 62400, 62400, IDS_PV_ZOOM_400, 40000},
    {L"viewer.zoom.600", 62600, 62600, IDS_PV_ZOOM_600, 60000},
    {L"viewer.zoom.800", 62800, 62800, IDS_PV_ZOOM_800, 80000},
    {L"viewer.zoom.1000", 63000, 63000, IDS_PV_ZOOM_1000, 100000},
    {L"viewer.zoom.1600", 63600, 63600, IDS_PV_ZOOM_1600, 160000},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CMD_COMMAND_PALETTE, IDS_PV_COMMAND_PALETTE},
};
constexpr ViewerActionDefinition HistogramActions[] = {
    {L"histogram.luminosity", 61001, HistogramFirstChannelCommand, IDS_HIST_MENU_LUMINOSITY},
    {L"histogram.red", 61002, HistogramFirstChannelCommand + 1, IDS_HIST_MENU_RED},
    {L"histogram.green", 61003, HistogramFirstChannelCommand + 2, IDS_HIST_MENU_GREEN},
    {L"histogram.blue", 61004, HistogramFirstChannelCommand + 3, IDS_HIST_MENU_BLUE},
    {L"histogram.rgb", 61005, HistogramFirstChannelCommand + 4, IDS_HIST_MENU_RGBSUM},
    {L"histogram.other-channels", 61006, HistogramOtherChannelsCommand, IDS_PV_HIST_OTHER_CHANNELS},
    {L"histogram.close", 61007, HistogramCloseCommand, IDS_MENU_FILE_EXIT},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CMD_COMMAND_PALETTE, IDS_PV_COMMAND_PALETTE},
};
constexpr ViewerActionDefinition MetadataActions[] = {
    {L"metadata.group-highlighted", IDC_IMGEXIF_GROUP, IDC_IMGEXIF_GROUP, IDS_PV_METADATA_GROUP},
    {L"metadata.highlight", IDC_IMGEXIF_HIGHLIGHT, IDC_IMGEXIF_HIGHLIGHT, IDS_PV_METADATA_HIGHLIGHT},
    {L"metadata.copy-value", IDC_IMGEXIF_COPY, IDC_IMGEXIF_COPY, IDS_PV_METADATA_COPY},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CMD_COMMAND_PALETTE, IDS_PV_COMMAND_PALETTE},
};
constexpr ViewerActionDefinition CopyToActions[] = {
    {L"copy-to.browse-1", IDC_COPYTO_BR_1, IDC_COPYTO_BR_1, IDS_PV_COPYTO_BROWSE_1},
    {L"copy-to.browse-2", IDC_COPYTO_BR_2, IDC_COPYTO_BR_2, IDS_PV_COPYTO_BROWSE_2},
    {L"copy-to.browse-3", IDC_COPYTO_BR_3, IDC_COPYTO_BR_3, IDS_PV_COPYTO_BROWSE_3},
    {L"copy-to.browse-4", IDC_COPYTO_BR_4, IDC_COPYTO_BR_4, IDS_PV_COPYTO_BROWSE_4},
    {L"copy-to.browse-5", IDC_COPYTO_BR_5, IDC_COPYTO_BR_5, IDS_PV_COPYTO_BROWSE_5},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CMD_COMMAND_PALETTE, IDS_PV_COMMAND_PALETTE},
};
constexpr ViewerActionDefinition SaveAsActions[] = {
    {L"save-as.options", 2302, 2302, IDS_PV_SAVE_OPTIONS},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CMD_COMMAND_PALETTE, IDS_PV_COMMAND_PALETTE},
};
constexpr ViewerActionDefinition PrintActions[] = {
    {L"print.setup", 2515, 2515, IDS_PV_PRINT_SETUP},
    {L"print.center", 2516, 2516, IDS_PV_PRINT_CENTER},
    {L"print.fit", 2506, 2506, IDS_PV_PRINT_FIT},
    {L"print.aspect", 2507, 2507, IDS_PV_PRINT_ASPECT},
    {L"print.bounding-box", 2512, 2512, IDS_PV_PRINT_BOX},
    {L"print.selection", 2513, 2513, IDS_PV_PRINT_SELECTION},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CMD_COMMAND_PALETTE, IDS_PV_COMMAND_PALETTE},
};
constexpr ViewerActionDefinition AboutActions[] = {
    {L"about.website", 2010, 2010, IDS_PV_ABOUT_WEBSITE},
    {L"about.support", 2009, 2009, IDS_PV_ABOUT_SUPPORT},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CMD_COMMAND_PALETTE, IDS_PV_COMMAND_PALETTE},
};
constexpr ViewerActionDefinition ColorActions[] = {
    {L"colors.window-background.menu", 2082, 2082, IDS_PV_COLOR_1_MENU},
    {L"colors.window-background.custom", 64000, 64000, IDS_PV_COLOR_1_CUSTOM},
    {L"colors.window-background.automatic", 64001, 64001, IDS_PV_COLOR_1_AUTOMATIC},
    {L"colors.window-transparent.menu", 2081, 2081, IDS_PV_COLOR_2_MENU},
    {L"colors.window-transparent.custom", 64002, 64002, IDS_PV_COLOR_2_CUSTOM},
    {L"colors.window-transparent.automatic", 64003, 64003, IDS_PV_COLOR_2_AUTOMATIC},
    {L"colors.fullscreen-background.menu", 2084, 2084, IDS_PV_COLOR_3_MENU},
    {L"colors.fullscreen-background.custom", 64004, 64004, IDS_PV_COLOR_3_CUSTOM},
    {L"colors.fullscreen-background.automatic", 64005, 64005, IDS_PV_COLOR_3_AUTOMATIC},
    {L"colors.fullscreen-transparent.menu", 2083, 2083, IDS_PV_COLOR_4_MENU},
    {L"colors.fullscreen-transparent.custom", 64006, 64006, IDS_PV_COLOR_4_CUSTOM},
    {L"colors.fullscreen-transparent.automatic", 64007, 64007, IDS_PV_COLOR_4_AUTOMATIC},
    {L"viewer.command-palette", SALLY_ACTION_ADAPTER_PALETTE, CMD_COMMAND_PALETTE, IDS_PV_COMMAND_PALETTE},
};
}
std::shared_ptr<const ActionConnection> GetActionConnection()
{
    return sally::plugin_actions::GetConnection();
}
const ViewerActionDefinition* ViewerActionForCommand(unsigned command)
{
    for (const auto& action : Actions) if (action.Command == command) return &action;
    return nullptr;
}
const ViewerActionDefinition* ViewerActionForAdapter(std::uint64_t adapter)
{
    for (const auto& action : Actions) if (action.Adapter == adapter) return &action;
    return nullptr;
}
const ViewerActionDefinition* HistogramActionForCommand(unsigned command)
{
    for (const auto& action : HistogramActions) if (action.Command == command) return &action;
    return nullptr;
}
const ViewerActionDefinition* HistogramActionForAdapter(std::uint64_t adapter)
{
    for (const auto& action : HistogramActions) if (action.Adapter == adapter) return &action;
    return nullptr;
}
const ViewerActionDefinition* MetadataActionForCommand(unsigned command)
{
    for (const auto& action : MetadataActions) if (action.Command == command) return &action;
    return nullptr;
}
const ViewerActionDefinition* MetadataActionForAdapter(std::uint64_t adapter)
{
    for (const auto& action : MetadataActions) if (action.Adapter == adapter) return &action;
    return nullptr;
}
const ViewerActionDefinition* CopyToActionForCommand(unsigned command)
{
    for (const auto& action : CopyToActions) if (action.Command == command) return &action;
    return nullptr;
}
const ViewerActionDefinition* CopyToActionForAdapter(std::uint64_t adapter)
{
    for (const auto& action : CopyToActions) if (action.Adapter == adapter) return &action;
    return nullptr;
}
const ViewerActionDefinition* DialogActionForCommand(const wchar_t* context, unsigned command)
{
    if (!context) return nullptr;
    if (!std::wcscmp(context, L"save-as")) { for (const auto& action : SaveAsActions) if (action.Command == command) return &action; }
    if (!std::wcscmp(context, L"print")) { for (const auto& action : PrintActions) if (action.Command == command) return &action; }
    if (!std::wcscmp(context, L"about")) { for (const auto& action : AboutActions) if (action.Command == command) return &action; }
    if (!std::wcscmp(context, L"colors")) { for (const auto& action : ColorActions) if (action.Command == command) return &action; }
    return nullptr;
}
const ViewerActionDefinition* DialogActionForAdapter(const wchar_t* context, std::uint64_t adapter)
{
    if (!context) return nullptr;
    if (!std::wcscmp(context, L"save-as")) { for (const auto& action : SaveAsActions) if (action.Adapter == adapter) return &action; }
    if (!std::wcscmp(context, L"print")) { for (const auto& action : PrintActions) if (action.Adapter == adapter) return &action; }
    if (!std::wcscmp(context, L"about")) { for (const auto& action : AboutActions) if (action.Adapter == adapter) return &action; }
    if (!std::wcscmp(context, L"colors")) { for (const auto& action : ColorActions) if (action.Adapter == adapter) return &action; }
    return nullptr;
}
SallyActionTextV1 ActionText(const wchar_t* text)
{
    return sally::plugin_actions::Text(text);
}
}

extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(
    const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
