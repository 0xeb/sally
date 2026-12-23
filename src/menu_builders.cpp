// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "menu.h"
#include "common/ui/MainMenuTemplate.h"
#include "common/ui/FindMenuTemplate.h"
#include "mainwnd.h"
#include "command_actions_native.h"

CMenuPopup MainMenu;
CMenuPopup ArchiveMenu;
CMenuPopup ArchivePanelMenu;

//
// creates and populates the menu
//

// the rows are shared with the Qt frontend (common/ui/MainMenuTemplate.h); each
// enabler gets its variable here
static_assert(MainMenuItem == MNTT_IT && MainMenuPopupBegin == MNTT_PB && MainMenuPopupEnd == MNTT_PE &&
                  MainMenuSeparator == MNTT_SP,
              "the shared rows' kinds are the plugin interface's");
static_assert(MainMenuBeginner == MNTS_B && MainMenuIntermediate == MNTS_I && MainMenuAdvanced == MNTS_A,
              "the shared rows' skill levels are the plugin interface's");

// also the toolbars' (ToolBarButtonData: common/ui/CommandRecord.h's enablers)
DWORD* MainMenuEnablerVariable(MainMenuEnabler enabler)
{
    switch (enabler)
    {
    case MainMenuEnabler::LeftBackward:
        return &EnablerLeftBackward;
    case MainMenuEnabler::LeftForward:
        return &EnablerLeftForward;
    case MainMenuEnabler::LeftUpDir:
        return &EnablerLeftUpDir;
    case MainMenuEnabler::LeftRootDir:
        return &EnablerLeftRootDir;
    case MainMenuEnabler::CustomizeLeftView:
        return &EnablerCustomizeLeftView;
    case MainMenuEnabler::QuickRename:
        return &EnablerQuickRename;
    case MainMenuEnabler::ViewFile:
        return &EnablerViewFile;
    case MainMenuEnabler::FileOnDiskOrArchive:
        return &EnablerFileOnDiskOrArchive;
    case MainMenuEnabler::OnDisk:
        return &EnablerOnDisk;
    case MainMenuEnabler::FilesCopy:
        return &EnablerFilesCopy;
    case MainMenuEnabler::FilesMove:
        return &EnablerFilesMove;
    case MainMenuEnabler::FilesOnDisk:
        return &EnablerFilesOnDisk;
    case MainMenuEnabler::FilesDelete:
        return &EnablerFilesDelete;
    case MainMenuEnabler::ShowProperties:
        return &EnablerShowProperties;
    case MainMenuEnabler::Permissions:
        return &EnablerPermissions;
    case MainMenuEnabler::ChangeAttrs:
        return &EnablerChangeAttrs;
    case MainMenuEnabler::FilesOnDiskCompress:
        return &EnablerFilesOnDiskCompress;
    case MainMenuEnabler::FilesOnDiskEncrypt:
        return &EnablerFilesOnDiskEncrypt;
    case MainMenuEnabler::FileOnDisk:
        return &EnablerFileOnDisk;
    case MainMenuEnabler::FilesOnDiskOrArchive:
        return &EnablerFilesOnDiskOrArchive;
    case MainMenuEnabler::Paste:
        return &EnablerPaste;
    case MainMenuEnabler::PasteLinksOnDisk:
        return &EnablerPasteLinksOnDisk;
    case MainMenuEnabler::FileDir:
        return &EnablerFileDir;
    case MainMenuEnabler::Selected:
        return &EnablerSelected;
    case MainMenuEnabler::SelectionStored:
        return &EnablerSelectionStored;
    case MainMenuEnabler::GlobalSelStored:
        return &EnablerGlobalSelStored;
    case MainMenuEnabler::FileDirANDSelected:
        return &EnablerFileDirANDSelected;
    case MainMenuEnabler::Unselected:
        return &EnablerUnselected;
    case MainMenuEnabler::HiddenNames:
        return &EnablerHiddenNames;
    case MainMenuEnabler::SelGotoPrev:
        return &EnablerSelGotoPrev;
    case MainMenuEnabler::SelGotoNext:
        return &EnablerSelGotoNext;
    case MainMenuEnabler::CreateDir:
        return &EnablerCreateDir;
    case MainMenuEnabler::OccupiedSpace:
        return &EnablerOccupiedSpace;
    case MainMenuEnabler::CalcDirSizes:
        return &EnablerCalcDirSizes;
    case MainMenuEnabler::DriveInfo:
        return &EnablerDriveInfo;
    case MainMenuEnabler::Files:
        return &EnablerFiles;
    case MainMenuEnabler::FileOrDirLinkOnDisk:
        return &EnablerFileOrDirLinkOnDisk;
    case MainMenuEnabler::FileHistory:
        return &EnablerFileHistory;
    case MainMenuEnabler::DirHistory:
        return &EnablerDirHistory;
    case MainMenuEnabler::OpenActiveFolder:
        return &EnablerOpenActiveFolder;
    case MainMenuEnabler::RightBackward:
        return &EnablerRightBackward;
    case MainMenuEnabler::RightForward:
        return &EnablerRightForward;
    case MainMenuEnabler::RightUpDir:
        return &EnablerRightUpDir;
    case MainMenuEnabler::RightRootDir:
        return &EnablerRightRootDir;
    case MainMenuEnabler::CustomizeRightView:
        return &EnablerCustomizeRightView;
    // the active panel's, which only the toolbars use
    case MainMenuEnabler::UpDir:
        return &EnablerUpDir;
    case MainMenuEnabler::RootDir:
        return &EnablerRootDir;
    case MainMenuEnabler::Backward:
        return &EnablerBackward;
    case MainMenuEnabler::Forward:
        return &EnablerForward;
    case MainMenuEnabler::ItemsContextMenu:
        return &EnablerItemsContextMenu;
    default:
        return NULL;
    }
}

MENU_TEMPLATE_ITEM MainMenuTemplate[_countof(MainMenuRows)];

static void BuildMainMenuTemplate()
{
    for (size_t i = 0; i < _countof(MainMenuRows); i++)
    {
        const MainMenuRow& row = MainMenuRows[i];
        MainMenuTemplate[i] = {row.type, row.textResId, row.skill, row.id, row.imageIndex, row.state,
                               MainMenuEnablerVariable(row.enabler)};
    }
}

// the Find window's menu: common/ui/FindMenuTemplate.h (the Qt frontend's too), its rows built
// into a template as the main menu's are
MENU_TEMPLATE_ITEM FindMenuTemplate[_countof(FindMenuRows)];

static void BuildFindMenuTemplate()
{
    for (size_t i = 0; i < _countof(FindMenuRows); i++)
    {
        const MainMenuRow& row = FindMenuRows[i];
        FindMenuTemplate[i] = {row.type, row.textResId, row.skill, row.id, row.imageIndex, row.state, NULL};
    }
}

MENU_TEMPLATE_ITEM ArchiveMenuTemplate[] =
    {
        {MNTT_PB, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_ARCHIVEMENU_OPEN, MNTS_B | MNTS_I | MNTS_A, CM_OPEN, -1, 0, NULL},
        {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_ARCHIVEMENU_VIEW, MNTS_B | MNTS_I | MNTS_A, CM_VIEW, IDX_TB_VIEW, 0, &EnablerViewFile},
        {MNTT_IT, IDS_ARCHIVEMENU_VIEWWITH, MNTS_B | MNTS_I | MNTS_A, CM_VIEW_WITH, -1, 0, &EnablerViewFile},
        {MNTT_IT, IDS_ARCHIVEMENU_ALT_VIEW, MNTS_B | MNTS_I | MNTS_A, CM_ALTVIEW, -1, 0, &EnablerViewFile},
        {MNTT_IT, IDS_ARCHIVEMENU_EDIT, MNTS_B | MNTS_I | MNTS_A, CM_EDIT, IDX_TB_EDIT, 0, &EnablerFileOnDiskOrArchive},
        {MNTT_IT, IDS_ARCHIVEMENU_EDITWITH, MNTS_B | MNTS_I | MNTS_A, CM_EDIT_WITH, -1, 0, &EnablerFileOnDiskOrArchive},
        {MNTT_IT, IDS_ARCHIVEMENU_COPY, MNTS_B | MNTS_I | MNTS_A, CM_COPYFILES, IDX_TB_COPY, 0, &EnablerFilesCopy},
        {MNTT_IT, IDS_ARCHIVEMENU_DELETE, MNTS_B | MNTS_I | MNTS_A, CM_DELETEFILES, IDX_TB_DELETE, 0, &EnablerFilesDelete},
        {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_ARCHIVEMENU_CLIPCOPY, MNTS_B | MNTS_I | MNTS_A, CM_CLIPCOPY, IDX_TB_CLIPBOARDCOPY, 0, &EnablerFilesOnDiskOrArchive},
        {MNTT_PE}, // terminator
};

MENU_TEMPLATE_ITEM ArchivePanelMenuTemplate[] =
    {
        {MNTT_PB, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_ARCHIVEMENU_CLIPPASTE, MNTS_B | MNTS_I | MNTS_A, CM_CLIPPASTE, IDX_TB_CLIPBOARDPASTE, 0, &EnablerPaste}, // !ATTENTION!, the item is modified in ShellAction()/saContextMenu/onlyPanelMenu (when there is text on the clipboard, "Change Directory" is added)
        {MNTT_PE},                                                                                                             // terminator
};

BOOL BuildSalamanderMenus()
{
    CALL_STACK_MESSAGE1("BuildSalamanderMenus()");
    // main window`s menu
    BuildMainMenuTemplate();
    MainMenu.LoadFromTemplate(HLanguage, MainMenuTemplate, NULL, HGrayToolBarImageList, HHotToolBarImageList);
    // context menu in archives
    ArchiveMenu.LoadFromTemplate(HLanguage, ArchiveMenuTemplate, NULL, HGrayToolBarImageList, HHotToolBarImageList);
    ArchivePanelMenu.LoadFromTemplate(HLanguage, ArchivePanelMenuTemplate, NULL, HGrayToolBarImageList, HHotToolBarImageList);
    if (MainWindow && MainWindow->NamedActions)
        MainWindow->NamedActions->UpdateMenuLabels(MainMenu);
    return TRUE;
}

#include "common/commands/CoreMenuIdentity.h"

const wchar_t* sally::commands::CoreMainMenuActionId(std::uint32_t command)
{
    return StableMainMenuId(command);
}

std::vector<sally::commands::CoreMenuAction> sally::commands::CoreMainMenuActions()
{
    if (MainMenuTemplate[0].RowType == 0)
        BuildMainMenuTemplate();
    std::vector<CoreMenuAction> result;
    std::vector<std::uint32_t> categories;
    for (const auto& row : MainMenuTemplate)
    {
        if (row.RowType == MNTT_PB)
            categories.push_back(row.TextResID > 0 ? row.TextResID : 0);
        else if (row.RowType == MNTT_PE)
        {
            if (!categories.empty())
                categories.pop_back();
        }
        else if (row.RowType == MNTT_IT)
        {
            if (const auto id = CoreMainMenuActionId(row.ID))
                result.push_back({id, row.ID, static_cast<std::uint32_t>(row.TextResID),
                                  categories.empty() ? 0 : categories.back(), row.Enabler});
        }
    }
    for (const auto& toolbar : CoreToolBarActions())
    {
        const auto found = std::find_if(result.begin(), result.end(), [&](const auto& row) { return row.Command == toolbar.Command; });
        if (found == result.end()) result.push_back(toolbar);
        else if (toolbar.PanelTarget != CorePanelTarget::Active) found->PanelTarget = toolbar.PanelTarget;
    }
    return result;
}

BOOL BuildFindMenu(CMenuPopup* popup)
{
    CALL_STACK_MESSAGE1("BuildFindMenu()");
    if (FindMenuTemplate[0].RowType == 0)
        BuildFindMenuTemplate();
    return popup->LoadFromTemplate(HLanguage, FindMenuTemplate, NULL, HGrayToolBarImageList, HHotToolBarImageList);
}

DWORD
CfgSkillLevelToMenu(BYTE cfgSkillLevel)
{
    DWORD ret;
    switch (cfgSkillLevel)
    {
    case SKILL_LEVEL_BEGINNER:
        ret = MENU_LEVEL_BEGINNER;
        break;
    case SKILL_LEVEL_INTERMEDIATE:
        ret = MENU_LEVEL_INTERMEDIATE;
        break;
    case SKILL_LEVEL_ADVANCED:
        ret = MENU_LEVEL_ADVANCED;
        break;
    default:
    {
        TRACE_E("Unknown cfgSkillLevel:" << cfgSkillLevel);
        ret = MENU_LEVEL_ADVANCED;
        break;
    }
    }
    return ret;
}

void FillContextMenuFromButtons(CMenuPopup* popup, HWND hWindow, int* buttonsID)
{
    MENU_ITEM_INFO mii;
    std::wstring text;
    BOOL nextDefault = FALSE;
    while (*buttonsID != 0)
    {
        if (*buttonsID == -2)
        {
            nextDefault = TRUE;
        }
        else
        {
            if (*buttonsID == -1)
            {
                // separator
                mii.Mask = MENU_MASK_TYPE;
                mii.Type = MENU_TYPE_SEPARATOR;
            }
            else
            {
                // button
                mii.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_ID | MENU_MASK_STATE;
                mii.Type = MENU_TYPE_STRING;
                mii.State = 0;
                mii.ID = *buttonsID;
                HWND hButton = GetDlgItem(hWindow, *buttonsID);
                text = GetWindowTextStringW(hButton);
                mii.String = text.data();
                if (!IsWindowEnabled(hButton))
                    mii.State |= MENU_STATE_GRAYED;
            }
            if (nextDefault)
            {
                mii.State |= MENU_STATE_DEFAULT;
                nextDefault = FALSE;
            }
            popup->InsertItem(-1, TRUE, &mii);
        }
        buttonsID++;
    }
}
