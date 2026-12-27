// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CoreActionCatalog.h"
#include "CoreFindCatalog.h"
#include "CoreViewerCatalog.h"
#include "CatalogCodes.h"
#include "../../resource.rh2"
#include "../../texts.rh2"

namespace sally::commands
{
std::vector<CoreDefault> CoreDefaults()
{
    return {
        {IDA_MAINACCELS1, CM_LCHANGEDRIVE, L"core.lchangedrive", {L"core.main", {VK_F1, Alt}}},
        {IDA_MAINACCELS1, CM_DRIVEINFO, L"core.driveinfo", {L"core.main", {VK_F1, Control}}},
        {IDA_MAINACCELS1, CM_HELP_CONTEXT, L"core.help-context", {L"core.main", {VK_F1, Shift}}},
        {IDA_MAINACCELS1, CM_RCHANGEDRIVE, L"core.rchangedrive", {L"core.main", {VK_F2, Alt}}},
        {IDA_MAINACCELS1, CM_RENAMEFILE, L"core.files.rename", {L"core.main", {VK_F2, 0}}},
        {IDA_MAINACCELS1, CM_CHANGEATTR, L"core.changeattr", {L"core.main", {VK_F2, Control}}},
        {IDA_MAINACCELS1, CM_ACTIVENAME, L"core.activename", {L"core.main", {VK_F3, Control}}},
        {IDA_MAINACCELS1, CM_VIEW, L"core.files.view", {L"core.main", {VK_F3, 0}}},
        {IDA_MAINACCELS1, CM_ALTVIEW, L"core.altview", {L"core.main", {VK_F3, Alt}}},
        {IDA_MAINACCELS1, CM_VIEW_WITH, L"core.view-with", {L"core.main", {VK_F3, Control | Shift}}},
        {IDA_MAINACCELS1, CM_OPENACTUALFOLDER, L"core.openactualfolder", {L"core.main", {VK_F3, Shift}}},
        {IDA_MAINACCELS1, CM_ACTIVEEXT, L"core.activeext", {L"core.main", {VK_F4, Control}}},
        {IDA_MAINACCELS1, CM_EDIT, L"core.files.edit", {L"core.main", {VK_F4, 0}}},
        {IDA_MAINACCELS1, CM_EDITNEW, L"core.editnew", {L"core.main", {VK_F4, Shift}}},
        {IDA_MAINACCELS1, CM_EDIT_WITH, L"core.edit-with", {L"core.main", {VK_F4, Control | Shift}}},
        {IDA_MAINACCELS1, CM_COPYFILES, L"core.files.copy", {L"core.main", {VK_F5, 0}}},
        {IDA_MAINACCELS1, CM_ACTIVETIME, L"core.activetime", {L"core.main", {VK_F5, Control}}},
        {IDA_MAINACCELS1, CM_PACK, L"core.pack", {L"core.main", {VK_F5, Alt}}},
        {IDA_MAINACCELS1, CM_MOVEFILES, L"core.files.move", {L"core.main", {VK_F6, 0}}},
        {IDA_MAINACCELS1, CM_ACTIVESIZE, L"core.activesize", {L"core.main", {VK_F6, Control}}},
        {IDA_MAINACCELS1, CM_UNPACK, L"core.unpack", {L"core.main", {VK_F6, Alt}}},
        {IDA_MAINACCELS1, CM_CREATEDIR, L"core.files.create-directory", {L"core.main", {VK_F7, 0}}},
        {IDA_MAINACCELS1, CM_FINDFILE, L"core.findfile", {L"core.main", {VK_F7, Alt}}},
        {IDA_MAINACCELS1, CM_CHANGECASE, L"core.changecase", {L"core.main", {VK_F7, Control}}},
        {IDA_MAINACCELS1, CM_ACTIVE_CHANGEDIR, L"core.active-changedir", {L"core.main", {VK_F7, Shift}}},
        {IDA_MAINACCELS1, CM_DELETEFILES, L"core.files.delete", {L"core.main", {VK_F8, 0}}},
        {IDA_MAINACCELS1, CM_DELETEFILES, L"core.files.delete", {L"core.main", {VK_F8, Shift}}},
        {IDA_MAINACCELS1, CM_USERMENU, L"core.usermenu", {L"core.main", {VK_F9, 0}}},
        {IDA_MAINACCELS1, CM_OPENHOTPATHS, L"core.openhotpaths", {L"core.main", {VK_F9, Shift}}},
        {IDA_MAINACCELS1, CM_ACTIVEREFRESH, L"core.panel.refresh", {L"core.main", {VK_F9, Control}}},
        {IDA_MAINACCELS1, CM_UNPACK, L"core.unpack", {L"core.main", {VK_F9, Alt}}},
        {IDA_MAINACCELS1, CM_SHARES, L"core.shares", {L"core.main", {VK_F9, Control | Shift}}},
        {IDA_MAINACCELS1, CM_OCCUPIEDSPACE, L"core.occupiedspace", {L"core.main", {VK_F10, Alt}}},
        {IDA_MAINACCELS1, CM_COMPAREDIRS, L"core.comparedirs", {L"core.main", {VK_F10, Control}}},
        {IDA_MAINACCELS1, CM_CALCDIRSIZES, L"core.calcdirsizes", {L"core.main", {VK_F10, Control | Shift}}},
        {IDA_MAINACCELS1, CM_DIRMENU, L"core.dirmenu", {L"core.main", {VK_F10, Shift | Alt}}},
        {IDA_MAINACCELS1, CM_CONNECTNET, L"core.connectnet", {L"core.main", {VK_F11, 0}}},
        {IDA_MAINACCELS1, CM_FILEHISTORY, L"core.filehistory", {L"core.main", {VK_F11, Alt}}},
        {IDA_MAINACCELS1, CM_ACTIVEZOOMPANEL, L"core.activezoompanel", {L"core.main", {VK_F11, Control}}},
        {IDA_MAINACCELS1, CM_FULLSCREEN, L"core.fullscreen", {L"core.main", {VK_F11, Control | Shift}}},
        {IDA_MAINACCELS1, CM_DISCONNECTNET, L"core.disconnectnet", {L"core.main", {VK_F12, 0}}},
        {IDA_MAINACCELS1, CM_CHANGEFILTER, L"core.changefilter", {L"core.main", {VK_F12, Control}}},
        {IDA_MAINACCELS1, CM_DIRHISTORY, L"core.dirhistory", {L"core.main", {VK_F12, Alt}}},
        {IDA_MAINACCELS1, CM_MINIMIZE, L"core.minimize", {L"core.main", {VK_ESCAPE, Shift}}},
        {IDA_MAINACCELS1, CM_ACTIVEBACK, L"core.activeback", {L"core.main", {VK_LEFT, Alt}}},
        {IDA_MAINACCELS1, CM_ACTIVEFORWARD, L"core.activeforward", {L"core.main", {VK_RIGHT, Alt}}},
        {IDA_MAINACCELS1, CM_ACTIVESELECTALL, L"core.activeselectall", {L"core.main", {VK_ADD, Control}}},
        {IDA_MAINACCELS1, CM_ACTIVEUNSELECTALL, L"core.activeunselectall", {L"core.main", {VK_SUBTRACT, Control}}},
        {IDA_MAINACCELS1, CM_ACTIVEINVERTSELALL, L"core.activeinvertselall", {L"core.main", {VK_MULTIPLY, Control}}},
        {IDA_MAINACCELS1, CM_SELECTBYFOCUSEDEXT, L"core.selectbyfocusedext", {L"core.main", {VK_ADD, Shift}}},
        {IDA_MAINACCELS1, CM_UNSELECTBYFOCUSEDEXT, L"core.unselectbyfocusedext", {L"core.main", {VK_SUBTRACT, Shift}}},
        {IDA_MAINACCELS1, CM_SELECTBYFOCUSEDNAME, L"core.selectbyfocusedname", {L"core.main", {VK_ADD, Control | Shift}}},
        {IDA_MAINACCELS1, CM_UNSELECTBYFOCUSEDNAME, L"core.unselectbyfocusedname", {L"core.main", {VK_SUBTRACT, Control | Shift}}},
        {IDA_MAINACCELS1, CM_STORESEL, L"core.storesel", {L"core.main", {VK_F5, Control | Shift}}},
        {IDA_MAINACCELS1, CM_RESTORESEL, L"core.restoresel", {L"core.main", {VK_F6, Control | Shift}}},
        {IDA_MAINACCELS2, CM_ACTIVESELECT, L"core.activeselect", {L"core.main.panel", {VK_ADD, 0}}},
        {IDA_MAINACCELS2, CM_ACTIVEUNSELECT, L"core.activeunselect", {L"core.main.panel", {VK_SUBTRACT, 0}}},
        {IDA_MAINACCELS2, CM_ACTIVEINVERTSEL, L"core.activeinvertsel", {L"core.main.panel", {VK_MULTIPLY, 0}}},
        {IDA_MAINACCELS2, CM_DOSSHELL, L"core.dosshell", {L"core.main.panel", {VK_DIVIDE, 0}}},
        {IDA_MAINACCELS2, CM_DELETEFILES, L"core.files.delete", {L"core.main.panel", {VK_DELETE, 0}}},
        {IDA_MAINACCELS2, CM_DELETEFILES, L"core.files.delete", {L"core.main.panel", {VK_DELETE, Shift}}},
        {IDA_MAINACCELS2, CM_EDITLINE, L"core.editline", {L"core.main.panel", {VK_DOWN, Control | Shift}}},
        {IDA_MAINACCELS2, CM_TAB_TREE, L"core.tabs.tree", {L"core.main.panel", {'E', Control | Shift}}},
        {IDA_MAINACCELS2, CM_TAB_NEW, L"core.tabs.new", {L"core.main.panel", {'T', Control | Shift}}},
        {IDA_MAINACCELS2, CM_TAB_CLOSE, L"core.tabs.close", {L"core.main.panel", {'W', Control | Shift}}},
        {IDA_MAINACCELS2, CM_TAB_NEXT, L"core.tabs.next", {L"core.main.panel", {VK_TAB, Control}}},
        {IDA_MAINACCELS2, CM_TAB_PREV, L"core.tabs.previous", {L"core.main.panel", {VK_TAB, Control | Shift}}},
        {IDA_MAINACCELS2, CM_TAB_NEXT, L"core.tabs.next", {L"core.main.panel", {VK_RIGHT, Shift | Alt}}},
        {IDA_MAINACCELS2, CM_TAB_PREV, L"core.tabs.previous", {L"core.main.panel", {VK_LEFT, Shift | Alt}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_DUPLICATES, L"core.find.duplicates", {L"core.find", {'D', Control}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_INTERSECT, L"core.find.intersect", {L"core.find", {'I', Control}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_MESSAGES, L"core.find.messages", {L"core.find", {'L', Control}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_NOW, L"core.find.now", {L"core.find", {'F', Control}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_HIDE_DUP, L"core.find.hide-dup", {L"core.find", {'H', Control | Shift}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_IGNORE, L"core.find.ignore", {L"core.find", {'G', Control}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_MANAGE, L"core.find.manage", {L"core.find", {'M', Control}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_ADD_CURRENT, L"core.find.add-current", {L"core.find", {'N', Control}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_SUBTRACT, L"core.find.subtract", {L"core.find", {'S', Control}}},
        {IDA_FINDDIALOGACCELS, CM_FIND_APPEND, L"core.find.append", {L"core.find", {'W', Control}}},
        {IDA_VIEWERACCELS, CM_VIEWERHLP_INTRO, L"core.viewer.viewerhlp-intro", {L"core.viewer", {VK_F1, 0}}},
        {IDA_VIEWERACCELS, CM_WRAPED, L"core.viewer.wraped", {L"core.viewer", {VK_F2, 0}}},
        {IDA_VIEWERACCELS, CM_FINDNEXT, L"core.viewer.findnext", {L"core.viewer", {VK_F3, 0}}},
        {IDA_VIEWERACCELS, CM_FINDPREV, L"core.viewer.findprev", {L"core.viewer", {VK_F3, Shift}}},
        {IDA_VIEWERACCELS, CM_FINDSET, L"core.viewer.findset", {L"core.viewer", {VK_F3, Control}}},
        {IDA_VIEWERACCELS, CM_TO_HEX, L"core.viewer.to-hex", {L"core.viewer", {VK_F4, 0}}},
        {IDA_VIEWERACCELS, CM_TO_TEXT, L"core.viewer.to-text", {L"core.viewer", {VK_F5, 0}}},
        {IDA_VIEWERACCELS, CM_FINDSET, L"core.viewer.findset", {L"core.viewer", {VK_F7, 0}}},
        {IDA_VIEWERACCELS, CM_FINDNEXT, L"core.viewer.findnext", {L"core.viewer", {VK_F6, 0}}},
        {IDA_VIEWERACCELS, CM_FINDPREV, L"core.viewer.findprev", {L"core.viewer", {VK_F6, Shift}}},
        {IDA_VIEWERACCELS, CM_NEXTCODING, L"core.viewer.nextcoding", {L"core.viewer", {VK_F8, 0}}},
        {IDA_VIEWERACCELS, CM_PREVCODING, L"core.viewer.prevcoding", {L"core.viewer", {VK_F8, Shift}}},
        {IDA_VIEWERACCELS, CM_VIEW_FULLSCREEN, L"core.viewer.view-fullscreen", {L"core.viewer", {VK_F11, 0}}},
        {IDA_VIEWERACCELS, CM_COPYTOCLIP, L"core.viewer.copytoclip", {L"core.viewer", {VK_INSERT, Control}}},
    };
}

std::vector<CoreDefault> CorePanelDefaults()
{
    std::vector<CoreDefault> defaults = {
        {0, CM_OPEN, L"core.open", {L"core.main.panel", {VK_RETURN, 0}}},
        {0, CM_PROPERTIES, L"core.properties", {L"core.main.panel", {VK_RETURN, Alt}}},
        {0, CM_ACTIVEROOTDIR, L"core.panel.root", {L"core.main.panel", {VK_OEM_5, Control}}},
        {0, CM_PANEL_TREE_EXPAND, L"core.tree.expand", {L"core.main.panel.tree.browse", {VK_RIGHT, 0}}},
        {0, CM_PANEL_TREE_COLLAPSE, L"core.tree.collapse", {L"core.main.panel.tree.browse", {VK_LEFT, 0}}},
        {0, CM_PANEL_TREE_SCROLL_UP, L"core.tree.scroll-up", {L"core.main.panel.tree", {VK_UP, Control}}},
        {0, CM_PANEL_TREE_SCROLL_DOWN, L"core.tree.scroll-down", {L"core.main.panel.tree", {VK_DOWN, Control}}},
        {0, CM_UNDO, L"core.undo", {L"core.main.panel", {'Z', Control}}},
        {0, CM_ACTIVESELECTALL, L"core.activeselectall", {L"core.main.panel", {'A', Control}}},
        {0, CM_CLIPCOPY, L"core.clipcopy", {L"core.main.panel", {'C', Control}}},
        {0, CM_CLIPCUT, L"core.clipcut", {L"core.main.panel", {'X', Control}}},
        {0, CM_ACTIVEUNSELECTALL, L"core.activeunselectall", {L"core.main.panel", {'D', Control}}},
        {0, CM_EMAILFILES, L"core.emailfiles", {L"core.main.panel", {'E', Control}}},
        {0, CM_FINDFILE, L"core.findfile", {L"core.main.panel", {'F', Control}}},
        {0, CM_ACTIVE_CHANGEDIR, L"core.active-changedir", {L"core.main.panel", {'G', Control}}},
        {0, CM_TOGGLEHIDDENFILES, L"core.togglehiddenfiles", {L"core.main.panel", {'H', Control}}},
        {0, CM_LAST_PLUGIN_CMD, L"core.last-plugin-cmd", {L"core.main.panel", {'I', Control}}},
        {0, CM_CONVERTFILES, L"core.convertfiles", {L"core.main.panel", {'K', Control}}},
        {0, CM_DRIVEINFO, L"core.driveinfo", {L"core.main.panel", {'L', Control}}},
        {0, CM_FILELIST, L"core.filelist", {L"core.main.panel", {'M', Control}}},
        {0, CM_TOGGLEELASTICSMART, L"core.panel.smart-columns", {L"core.main.panel", {'N', Control}}},
        {0, CM_SEC_PERMISSIONS, L"core.sec-permissions", {L"core.main.panel", {'P', Control}}},
        {0, CM_OCCUPIEDSPACE, L"core.occupiedspace", {L"core.main.panel", {'Q', Control}}},
        {0, CM_ACTIVEREFRESH, L"core.panel.refresh", {L"core.main.panel", {'R', Control}}},
        {0, CM_CLIPPASTELINKS, L"core.clippastelinks", {L"core.main.panel", {'S', Control}}},
        {0, CM_AFOCUSSHORTCUT, L"core.afocusshortcut", {L"core.main.panel", {'T', Control}}},
        {0, CM_SWAPPANELS, L"core.swappanels", {L"core.main.panel", {'U', Control}}},
        {0, CM_CLIPPASTE, L"core.clippaste", {L"core.main.panel", {'V', Control}}},
        {0, CM_RESELECT, L"core.reselect", {L"core.main.panel", {'W', Control}}},
        {0, CM_EDITLINE, L"core.editline", {L"core.main.command-line", {VK_DOWN, Control | Shift}}},
    };
    const CoreDefault aliases[] = {
        {0, CM_CLIPCOPY, L"core.clipcopy", {L"core.main.panel", {VK_INSERT, Control}}},
        {0, CM_CLIPPASTE, L"core.clippaste", {L"core.main.panel", {VK_INSERT, Shift}}},
        {0, CM_CLIPCOPYFULLNAME, L"core.clipcopyfullname", {L"core.main.panel", {VK_INSERT, Alt}}},
        {0, CM_CLIPCOPYNAME, L"core.clipcopyname", {L"core.main.panel", {VK_INSERT, Alt | Shift}}},
        {0, CM_CLIPCOPYFULLPATH, L"core.clipcopyfullpath", {L"core.main.panel", {VK_INSERT, Control | Alt}}},
        {0, CM_CLIPCOPYUNCNAME, L"core.clipcopyuncname", {L"core.main.panel", {VK_INSERT, Control | Shift}}},
        {0, CM_PROPERTIES, L"core.properties", {L"core.main.panel", {VK_RETURN, Control | Alt}}},
        {0, CM_ACTIVEROOTDIR, L"core.panel.root", {L"core.main.panel", {VK_BACK, Control}}},
        {0, CM_ACTIVEROOTDIR, L"core.panel.root", {L"core.main.panel", {VK_BACK, Shift}}},
        {0, CM_ACTIVEPARENTDIR, L"core.panel.parent", {L"core.main.panel.browse", {VK_BACK, 0}}},
        {0, CM_ACTIVEPARENTDIR, L"core.panel.parent", {L"core.main.panel.tree.browse", {VK_BACK, 0}}},
        {0, CM_ACTIVEPARENTDIR, L"core.panel.parent", {L"core.main.panel", {VK_PRIOR, Control}}},
        {0, CM_PANEL_ENTER, L"core.panel.enter", {L"core.main.panel", {VK_NEXT, Control}}},
        {0, CM_OPEN, L"core.open", {L"core.main.panel", {VK_RETURN, Shift}}},
        {0, CM_CONTEXTMENU, L"core.panel.context-menu", {L"core.main.panel", {VK_F10, Shift}}},
        {0, CM_CONTEXTMENU, L"core.panel.context-menu", {L"core.main.panel", {VK_APPS, 0}}},
        {0, CM_ACTIVE_AS_OTHER, L"core.panel.as-other", {L"core.main.panel", {VK_OEM_PERIOD, Control}}},
        {0, CM_ACTIVE_AS_OTHER, L"core.panel.as-other", {L"core.main.panel", {VK_OEM_3, Control | Shift}}},
        {0, CM_PANEL_DOCUMENTS, L"core.panel.documents", {L"core.main.panel", {VK_OEM_1, Control}}},
        {0, CM_PANEL_NETWORK, L"core.panel.network", {L"core.main.panel", {VK_OEM_COMMA, Control}}},
        {0, CM_PANEL_NETWORK, L"core.panel.network", {L"core.main.panel", {VK_OEM_3, Control}}},
        {0, CM_HOTPATH_SET_FREE, L"core.hotpaths.assign-free", {L"core.main.panel", {VK_OEM_PLUS, Control | Shift}}},
        {0, CM_DOSSHELL, L"core.dosshell", {L"core.main.panel", {VK_OEM_2, Control}}},
    };
    defaults.insert(defaults.end(), std::begin(aliases), std::end(aliases));
    for (const auto& row : aliases)
        if (row.Command == CM_CLIPCOPYFULLNAME || row.Command == CM_CLIPCOPYNAME ||
            row.Command == CM_CLIPCOPYFULLPATH || row.Command == CM_CLIPCOPYUNCNAME ||
            row.Command == CM_DOSSHELL || (row.Command == CM_ACTIVEROOTDIR && row.Default.Key.Modifiers == Shift))
        {
            auto binding = row; binding.Default.Context = L"core.main.command-line";
            defaults.push_back(std::move(binding));
        }
    defaults.push_back({0, CM_ACTIVEROOTDIR, L"core.panel.root", {L"core.main.command-line", {VK_OEM_5, Control}}});
    struct SearchDefault
    {
        unsigned Command, Key;
        const wchar_t* Id;
    };
    for (const auto& row : {
             SearchDefault{CM_PANEL_SEARCH_FINISH, VK_ESCAPE, L"core.search.finish"},
             {CM_PANEL_SEARCH_PREVIOUS, VK_UP, L"core.search.previous"},
             {CM_PANEL_SEARCH_NEXT, VK_DOWN, L"core.search.next"},
             {CM_PANEL_SEARCH_FIRST, VK_HOME, L"core.search.first"},
             {CM_PANEL_SEARCH_LAST, VK_END, L"core.search.last"},
             {CM_PANEL_SEARCH_PAGEUP, VK_PRIOR, L"core.search.page-up"},
             {CM_PANEL_SEARCH_PAGEDOWN, VK_NEXT, L"core.search.page-down"},
             {CM_PANEL_SEARCH_ERASE, VK_BACK, L"core.search.erase"},
             {CM_PANEL_SEARCH_LEFT, VK_LEFT, L"core.search.left"},
             {CM_PANEL_SEARCH_COMPLETE, VK_RIGHT, L"core.search.complete"}})
        for (const auto* context : {L"core.main.panel.typing", L"core.main.panel.tree.typing"})
            defaults.push_back({0, row.Command, row.Id, {context, {static_cast<std::uint16_t>(row.Key), 0}}});
    return defaults;
}

BindingMap CorePanelPreset(const CommandCatalog& catalogue, bool shiftHotPaths)
{
    BindingMap preset;
    if (shiftHotPaths)
        for (unsigned slot = 0; slot < 10; ++slot)
            for (const auto other : {false, true})
            {
                const auto id = std::wstring(other ? L"core.hotpaths.other." : L"core.hotpaths.go.") + std::to_wstring(slot + 1);
                if (const auto* action = catalogue.Find(id))
                {
                    auto bindings = action->Defaults;
                    const auto key = static_cast<std::uint16_t>(slot == 9 ? '0' : '1' + slot);
                    bindings.push_back({L"core.main.panel", {key, static_cast<std::uint16_t>(Shift | (other ? Alt : 0))}});
                    preset[id] = std::move(bindings);
                }
            }
    return preset;
}

std::shared_ptr<CommandCatalog> MakeCoreCatalog()
{
    ContextGraph contexts;
    contexts.Add(L"core.main");
    contexts.Add(L"core.main.panel", L"core.main");
    contexts.Add(L"core.main.panel.browse", L"core.main.panel");
    contexts.Add(L"core.main.panel.typing", L"core.main.panel");
    contexts.Add(L"core.main.panel.tree", L"core.main.panel");
    contexts.Add(L"core.main.panel.tree.browse", L"core.main.panel.tree");
    contexts.Add(L"core.main.panel.tree.typing", L"core.main.panel.tree");
    contexts.Add(L"core.main.edit", L"core.main");
    contexts.Add(L"core.main.command-line", L"core.main.edit");
    contexts.Add(L"core.find");
    contexts.Add(L"core.find.results", L"core.find");
    for (const auto* context : {L"core.find.criteria", L"core.find.settings", L"core.find.ignore-list", L"core.find.messages", L"core.find.duplicates"}) contexts.Add(context);
    contexts.Add(L"core.find.settings.list", L"core.find.settings");
    contexts.Add(L"core.find.ignore-list.list", L"core.find.ignore-list");
    contexts.Add(L"core.viewer");
    contexts.Add(L"core.viewer.find");
    contexts.Add(L"core.viewer.offset");
    auto catalog = std::make_shared<CommandCatalog>(std::move(contexts));
    auto defaults = CoreDefaults();
    const auto panelDefaults = CorePanelDefaults();
    defaults.insert(defaults.end(), panelDefaults.begin(), panelDefaults.end());
    struct Definition { const wchar_t* Id; std::uint32_t Command; std::uint32_t Label; const wchar_t* Context; };
    const Definition definitions[] = {
        {L"core.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE, L"core.main"},
        {L"core.open", CM_OPEN, IDS_SALCMD_OPEN, L"core.main"},
        {L"core.properties", CM_PROPERTIES, IDS_MENU_FILES_PROPERTIES, L"core.main.panel"},
        {L"core.panel.root", CM_ACTIVEROOTDIR, IDS_TBTT_ROOTDIR, L"core.main.panel"},
        {L"core.panel.parent", CM_ACTIVEPARENTDIR, IDS_TBTT_PARENTDIR, L"core.main.panel"},
        {L"core.panel.enter", CM_PANEL_ENTER, IDS_FOLDER_ENTER, L"core.main.panel"},
        {L"core.panel.context-menu", CM_CONTEXTMENU, IDS_FOLDER_CONTEXT_MENU, L"core.main.panel"},
        {L"core.panel.as-other", CM_ACTIVE_AS_OTHER, IDS_FOLDER_AS_OTHER, L"core.main.panel"},
        {L"core.panel.documents", CM_PANEL_DOCUMENTS, IDS_FOLDER_DOCUMENTS, L"core.main.panel"},
        {L"core.panel.network", CM_PANEL_NETWORK, IDS_FOLDER_NETWORK, L"core.main.panel"},
        {L"core.clipcopyfullname", CM_CLIPCOPYFULLNAME, IDS_MENU_EDIT_COPYFULLNAME, L"core.main.panel"},
        {L"core.clipcopyname", CM_CLIPCOPYNAME, IDS_MENU_EDIT_COPYNAME, L"core.main.panel"},
        {L"core.clipcopyfullpath", CM_CLIPCOPYFULLPATH, IDS_MENU_EDIT_COPYFULLPATH, L"core.main.panel"},
        {L"core.clipcopyuncname", CM_CLIPCOPYUNCNAME, IDS_MENU_EDIT_COPYUNCNAME, L"core.main.panel"},
        {L"core.tree.expand", CM_PANEL_TREE_EXPAND, IDS_TREE_ACTION_EXPAND, L"core.main.panel.tree"},
        {L"core.tree.collapse", CM_PANEL_TREE_COLLAPSE, IDS_TREE_ACTION_COLLAPSE, L"core.main.panel.tree"},
        {L"core.tree.scroll-up", CM_PANEL_TREE_SCROLL_UP, IDS_TREE_SCROLL_UP, L"core.main.panel.tree"},
        {L"core.tree.scroll-down", CM_PANEL_TREE_SCROLL_DOWN, IDS_TREE_SCROLL_DOWN, L"core.main.panel.tree"},
        {L"core.lchangedrive", CM_LCHANGEDRIVE, IDS_MENU_LEFT_CHANGEDRIVE, L"core.main"},
        {L"core.driveinfo", CM_DRIVEINFO, IDS_MENU_CMD_DRIVEINFO, L"core.main"},
        {L"core.help-context", CM_HELP_CONTEXT, IDS_TBTT_HELP, L"core.main"},
        {L"core.rchangedrive", CM_RCHANGEDRIVE, IDS_MENU_RIGHT_CHANGEDRIVE, L"core.main"},
        {L"core.files.rename", CM_RENAMEFILE, IDS_MENU_FILES_RENAME, L"core.main"},
        {L"core.changeattr", CM_CHANGEATTR, IDS_MENU_FILES_CHANGEATTR, L"core.main"},
        {L"core.activename", CM_ACTIVENAME, IDS_TBTT_SORTBYNAME, L"core.main"},
        {L"core.files.view", CM_VIEW, IDS_ARCHIVEMENU_VIEW, L"core.main"},
        {L"core.altview", CM_ALTVIEW, IDS_ARCHIVEMENU_ALT_VIEW, L"core.main"},
        {L"core.view-with", CM_VIEW_WITH, IDS_ARCHIVEMENU_VIEWWITH, L"core.main"},
        {L"core.openactualfolder", CM_OPENACTUALFOLDER, IDS_MENU_CMD_FLD_ACTUAL, L"core.main"},
        {L"core.activeext", CM_ACTIVEEXT, IDS_TBTT_SORTBYEXT, L"core.main"},
        {L"core.files.edit", CM_EDIT, IDS_ARCHIVEMENU_EDIT, L"core.main"},
        {L"core.editnew", CM_EDITNEW, IDS_MENU_FILES_EDITNEW, L"core.main"},
        {L"core.edit-with", CM_EDIT_WITH, IDS_ARCHIVEMENU_EDITWITH, L"core.main"},
        {L"core.files.copy", CM_COPYFILES, IDS_ARCHIVEMENU_COPY, L"core.main"},
        {L"core.activetime", CM_ACTIVETIME, IDS_TBTT_SORTBYDATE, L"core.main"},
        {L"core.pack", CM_PACK, IDS_MENU_FILES_PACK, L"core.main"},
        {L"core.files.move", CM_MOVEFILES, IDS_MENU_FILES_MOVE, L"core.main"},
        {L"core.activesize", CM_ACTIVESIZE, IDS_TBTT_SORTBYSIZE, L"core.main"},
        {L"core.unpack", CM_UNPACK, IDS_MENU_FILES_UNPACK, L"core.main"},
        {L"core.files.create-directory", CM_CREATEDIR, IDS_MENU_CMD_CREATEDIR, L"core.main"},
        {L"core.findfile", CM_FINDFILE, IDS_MENU_CMD_FINDFILE, L"core.main"},
        {L"core.changecase", CM_CHANGECASE, IDS_MENU_FILES_CHANGECASE, L"core.main"},
        {L"core.active-changedir", CM_ACTIVE_CHANGEDIR, IDS_MENU_CMD_CHANGEDIR, L"core.main"},
        {L"core.files.delete", CM_DELETEFILES, IDS_ARCHIVEMENU_DELETE, L"core.main"},
        {L"core.usermenu", CM_USERMENU, IDS_TBTT_USERMENU, L"core.main"},
        {L"core.openhotpaths", CM_OPENHOTPATHS, IDS_TBTT_HOTPATHS, L"core.main"},
        {L"core.panel.refresh", CM_ACTIVEREFRESH, IDS_TBTT_REFRESH, L"core.main"},
        {L"core.shares", CM_SHARES, IDS_MENU_CMD_SHARES, L"core.main"},
        {L"core.occupiedspace", CM_OCCUPIEDSPACE, IDS_MENU_CMD_OCCUPIED, L"core.main"},
        {L"core.comparedirs", CM_COMPAREDIRS, IDS_MENU_CMD_COMPAREDIR, L"core.main"},
        {L"core.calcdirsizes", CM_CALCDIRSIZES, IDS_MENU_CMD_CALCDIRSIZES, L"core.main"},
        {L"core.dirmenu", CM_DIRMENU, IDS_TBTT_DIRMENU, L"core.main"},
        {L"core.connectnet", CM_CONNECTNET, IDS_MENU_CMD_CONNECTNET, L"core.main"},
        {L"core.filehistory", CM_FILEHISTORY, IDS_MENU_CMD_FILEHISTORY, L"core.main"},
        {L"core.activezoompanel", CM_ACTIVEZOOMPANEL, IDS_TBTT_ZOOMPANEL, L"core.main"},
        {L"core.fullscreen", CM_FULLSCREEN, IDS_TBTT_FULLSCREEN, L"core.main"},
        {L"core.disconnectnet", CM_DISCONNECTNET, IDS_MENU_CMD_DISCONNECTNET, L"core.main"},
        {L"core.changefilter", CM_CHANGEFILTER, IDS_TBTT_FILTER, L"core.main"},
        {L"core.dirhistory", CM_DIRHISTORY, IDS_MENU_CMD_DIRHISTORY, L"core.main"},
        {L"core.minimize", CM_MINIMIZE, IDS_ACTION_MINIMIZE, L"core.main"},
        {L"core.activeback", CM_ACTIVEBACK, IDS_TBTT_BACK, L"core.main"},
        {L"core.activeforward", CM_ACTIVEFORWARD, IDS_TBTT_FORWARD, L"core.main"},
        {L"core.activeselectall", CM_ACTIVESELECTALL, IDS_MENU_EDIT_SELECTALL, L"core.main"},
        {L"core.activeunselectall", CM_ACTIVEUNSELECTALL, IDS_MENU_EDIT_UNSELECTALL, L"core.main"},
        {L"core.activeinvertselall", CM_ACTIVEINVERTSELALL, IDS_ACTION_INVERT_ALL, L"core.main"},
        {L"core.selectbyfocusedext", CM_SELECTBYFOCUSEDEXT, IDS_MENU_EDIT_BY_SELEXT, L"core.main"},
        {L"core.unselectbyfocusedext", CM_UNSELECTBYFOCUSEDEXT, IDS_MENU_EDIT_BY_UNSELEXT, L"core.main"},
        {L"core.selectbyfocusedname", CM_SELECTBYFOCUSEDNAME, IDS_MENU_EDIT_BY_SELNAME, L"core.main"},
        {L"core.unselectbyfocusedname", CM_UNSELECTBYFOCUSEDNAME, IDS_MENU_EDIT_BY_UNSELNAME, L"core.main"},
        {L"core.storesel", CM_STORESEL, IDS_MENU_EDIT_STORESEL, L"core.main"},
        {L"core.restoresel", CM_RESTORESEL, IDS_MENU_EDIT_RESTORESEL, L"core.main"},
        {L"core.activeselect", CM_ACTIVESELECT, IDS_MENU_EDIT_SELECT, L"core.main.panel"},
        {L"core.activeunselect", CM_ACTIVEUNSELECT, IDS_MENU_EDIT_UNSELECT, L"core.main.panel"},
        {L"core.activeinvertsel", CM_ACTIVEINVERTSEL, IDS_MENU_EDIT_INVERTSEL, L"core.main.panel"},
        {L"core.dosshell", CM_DOSSHELL, IDS_MENU_CMD_SHELL, L"core.main.panel"},
        {L"core.editline", CM_EDITLINE, IDS_COMMANDLINE, L"core.main"},
        {L"core.tabs.tree", CM_TAB_TREE, IDS_TREE_TOGGLE, L"core.main.panel"},
        {L"core.tabs.partner", CM_TAB_PARTNER, IDS_SYNC_SHOW, L"core.main.panel"},
        {L"core.tabs.synchronize", CM_TAB_SYNCHRONIZE, IDS_SYNC_MENU, L"core.main.panel"},
        {L"core.tabs.unsynchronize", CM_TAB_SYNC_STOP, IDS_SYNC_STOP, L"core.main.panel"},
        {L"core.tabs.showfolders", CM_TAB_SHOWFOLDERS, IDS_SYNC_SHOWFOLDERS, L"core.main.panel"},
        {L"core.tabs.syncmarker", CM_TAB_SYNC_MARKER, IDS_SYNC_MARKER, L"core.main.panel"},
        {L"core.tabs.sync-return", CM_TAB_SYNC_RETURN, IDS_SYNC_RETURN, L"core.main.panel"},
        {L"core.tabs.syncretry", CM_TAB_SYNC_RETRY, IDS_SYNC_RETRY, L"core.main.panel"},
        {L"core.tabs.new", CM_TAB_NEW, IDS_MENU_TAB_NEW, L"core.main.panel"},
        {L"core.tabs.close", CM_TAB_CLOSE, IDS_MENU_TAB_CLOSE, L"core.main.panel"},
        {L"core.tabs.next", CM_TAB_NEXT, IDS_MENU_TAB_NEXT, L"core.main.panel"},
        {L"core.tabs.previous", CM_TAB_PREV, IDS_MENU_TAB_PREV, L"core.main.panel"},
        {L"core.undo", CM_UNDO, IDS_MENU_EDIT_UNDO, L"core.main.panel"},
        {L"core.clipcopy", CM_CLIPCOPY, IDS_MENU_EDIT_COPY, L"core.main.panel"},
        {L"core.clipcut", CM_CLIPCUT, IDS_MENU_EDIT_CUT, L"core.main.panel"},
        {L"core.emailfiles", CM_EMAILFILES, IDS_MENU_FILES_EMAIL, L"core.main.panel"},
        {L"core.togglehiddenfiles", CM_TOGGLEHIDDENFILES, IDS_HIDDEN_ATTRIBUTE, L"core.main.panel"},
        {L"core.last-plugin-cmd", CM_LAST_PLUGIN_CMD, IDS_MENU_PLG_LASTCMD, L"core.main.panel"},
        {L"core.convertfiles", CM_CONVERTFILES, IDS_MENU_FILES_CONVERT, L"core.main.panel"},
        {L"core.filelist", CM_FILELIST, IDS_MENU_CMD_FILELIST, L"core.main.panel"},
        {L"core.panel.smart-columns", CM_TOGGLEELASTICSMART, IDS_TBTT_SMARTMODE, L"core.main.panel"},
        {L"core.sec-permissions", CM_SEC_PERMISSIONS, IDS_MENU_FILES_SECURITY, L"core.main.panel"},
        {L"core.clippastelinks", CM_CLIPPASTELINKS, IDS_MENU_EDIT_PASTELINKS, L"core.main.panel"},
        {L"core.afocusshortcut", CM_AFOCUSSHORTCUT, IDS_MENU_CMD_FOCUSLNK, L"core.main.panel"},
        {L"core.swappanels", CM_SWAPPANELS, IDS_MENU_LEFT_SWAPPANELS, L"core.main.panel"},
        {L"core.clippaste", CM_CLIPPASTE, IDS_MENU_EDIT_PASTE, L"core.main.panel"},
        {L"core.reselect", CM_RESELECT, IDS_MENU_EDIT_RESELECT, L"core.main.panel"},
    };
    for (const auto& definition : definitions)
    {
        Action action;
        action.Id = definition.Id;
        action.LabelResource = definition.Label;
        action.Adapter = definition.Command;
        action.Contexts = {definition.Context};
        if (definition.Command == CM_DOSSHELL || definition.Command == CM_ACTIVEROOTDIR || definition.Command == CM_CLIPCOPYFULLNAME ||
            definition.Command == CM_CLIPCOPYNAME || definition.Command == CM_CLIPCOPYFULLPATH || definition.Command == CM_CLIPCOPYUNCNAME)
            action.Contexts.push_back(L"core.main.command-line");
        for (const auto& row : defaults)
            if (row.ActionId == action.Id)
                action.Defaults.push_back(row.Default);
        if (!catalog->Add(std::move(action)))
            return {};
    }
    const auto addPanelAction = [&](const std::wstring& id, unsigned command, unsigned label, BindingList bindings,
                                    std::vector<std::wstring> contexts = {L"core.main.panel"}) {
        Action action;
        action.Id = id; action.Adapter = command; action.LabelResource = label;
        action.Contexts = std::move(contexts); action.Defaults = std::move(bindings);
        return catalog->Add(std::move(action));
    };
    for (unsigned slot = 0; slot <= CM_HOTPATH_GO_LAST - CM_HOTPATH_GO_FIRST; ++slot)
    {
        const auto key = static_cast<std::uint16_t>(slot == 9 ? '0' : '1' + slot);
        const auto slotBindings = [&](std::uint16_t modifiers, bool commandLine) {
            BindingList bindings;
            if (slot < 10)
            {
                bindings.push_back({L"core.main.panel", {key, modifiers}});
                if (commandLine) bindings.push_back({L"core.main.command-line", {key, modifiers}});
            }
            return bindings;
        };
        const auto suffix = std::to_wstring(slot + 1);
        if (!addPanelAction(L"core.hotpaths.go." + suffix, CM_HOTPATH_GO_FIRST + slot, IDS_FOLDER_HOTPATH_GO,
                            slotBindings(Control, true), {L"core.main.panel", L"core.main.command-line"}) ||
            !addPanelAction(L"core.hotpaths.other." + suffix, CM_HOTPATH_OTHER_FIRST + slot, IDS_FOLDER_HOTPATH_OTHER,
                            slotBindings(Control | Alt, false)) ||
            !addPanelAction(L"core.hotpaths.assign." + suffix, CM_HOTPATH_SET_FIRST + slot, IDS_FOLDER_HOTPATH_SET,
                            slotBindings(Control | Shift, true), {L"core.main.panel", L"core.main.command-line"})) return {};
    }
    if (!addPanelAction(L"core.hotpaths.assign-free", CM_HOTPATH_SET_FREE, IDS_FOLDER_HOTPATH_FREE,
                        {{L"core.main.panel", {VK_OEM_PLUS, Control | Shift}}})) return {};
    for (unsigned drive = 0; drive < 26; ++drive)
        if (!addPanelAction(L"core.panel.drive." + std::wstring(1, L'a' + drive), CM_PANEL_DRIVE_FIRST + drive,
                            IDS_FOLDER_DRIVE, {{L"core.main.panel", {static_cast<std::uint16_t>('A' + drive), Shift}}})) return {};
    struct InsertDefinition { const wchar_t* Id; unsigned Command, Label; std::uint16_t Key, Modifiers; };
    for (const auto& row : {
        InsertDefinition{L"core.command-line.insert-name", CM_COMMAND_INSERT_NAME, IDS_FOLDER_INSERT_NAME, VK_RETURN, Control},
        {L"core.command-line.insert-short-name", CM_COMMAND_INSERT_SHORT_NAME, IDS_FOLDER_INSERT_SHORT_NAME, VK_RETURN, Control | Shift},
        {L"core.command-line.insert-left-path", CM_COMMAND_INSERT_LEFT_PATH, IDS_FOLDER_INSERT_LEFT, VK_OEM_4, Control},
        {L"core.command-line.insert-right-path", CM_COMMAND_INSERT_RIGHT_PATH, IDS_FOLDER_INSERT_RIGHT, VK_OEM_6, Control},
        {L"core.command-line.insert-path", CM_COMMAND_INSERT_ACTIVE_PATH, IDS_FOLDER_INSERT_PATH, VK_SPACE, Control},
        {L"core.command-line.insert-left-short-path", CM_COMMAND_INSERT_LEFT_SHORT_PATH, IDS_FOLDER_INSERT_LEFT_SHORT, VK_OEM_4, Control | Shift},
        {L"core.command-line.insert-right-short-path", CM_COMMAND_INSERT_RIGHT_SHORT_PATH, IDS_FOLDER_INSERT_RIGHT_SHORT, VK_OEM_6, Control | Shift},
        {L"core.command-line.insert-short-path", CM_COMMAND_INSERT_ACTIVE_SHORT_PATH, IDS_FOLDER_INSERT_PATH_SHORT, VK_SPACE, Control | Shift}})
    {
        BindingList bindings;
        for (const auto* context : {L"core.main.panel", L"core.main.command-line"})
            bindings.push_back({context, {row.Key, row.Modifiers}});
        if (!addPanelAction(row.Id, row.Command, row.Label, std::move(bindings), {L"core.main.panel", L"core.main.command-line"})) return {};
    }
    struct SearchDefinition
    {
        const wchar_t* Id;
        unsigned Command, Label;
    };
    for (const auto& row : {
             SearchDefinition{L"core.search.finish", CM_PANEL_SEARCH_FINISH, IDS_TREE_SEARCH_FINISH},
             {L"core.search.previous", CM_PANEL_SEARCH_PREVIOUS, IDS_TREE_SEARCH_PREVIOUS},
             {L"core.search.next", CM_PANEL_SEARCH_NEXT, IDS_TREE_SEARCH_NEXT},
             {L"core.search.first", CM_PANEL_SEARCH_FIRST, IDS_TREE_SEARCH_FIRST},
             {L"core.search.last", CM_PANEL_SEARCH_LAST, IDS_TREE_SEARCH_LAST},
             {L"core.search.page-up", CM_PANEL_SEARCH_PAGEUP, IDS_TREE_SEARCH_PAGEUP},
             {L"core.search.page-down", CM_PANEL_SEARCH_PAGEDOWN, IDS_TREE_SEARCH_PAGEDOWN},
             {L"core.search.erase", CM_PANEL_SEARCH_ERASE, IDS_TREE_SEARCH_ERASE},
             {L"core.search.left", CM_PANEL_SEARCH_LEFT, IDS_TREE_SEARCH_LEFT},
             {L"core.search.complete", CM_PANEL_SEARCH_COMPLETE, IDS_TREE_SEARCH_COMPLETE}})
    {
        Action action;
        action.Id = row.Id;
        action.Adapter = row.Command;
        action.LabelResource = row.Label;
        action.Contexts = {L"core.main.panel.typing", L"core.main.panel.tree.typing"};
        for (const auto& binding : defaults)
            if (binding.ActionId == action.Id)
                action.Defaults.push_back(binding.Default);
        if (!catalog->Add(std::move(action)))
            return {};
    }
    for (auto& action : CoreViewerActions())
        if (!catalog->Add(std::move(action))) return {};
    for (auto& action : CoreFindActions())
        if (!catalog->Add(std::move(action))) return {};
    return catalog;
}
}
