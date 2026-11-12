// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "command_actions.h"

namespace
{
unsigned Label(unsigned command)
{
    switch (command)
    {
    case CM_VIEWER_OPEN: return IDS_MENU_FILES_OPEN;
    case CM_VIEWER_EXIT: return IDS_MENU_FILES_EXIT;
    case CM_VIEWER_CUT: return IDS_MENU_EDIT_CUT;
    case CM_VIEWER_COPY: return IDS_MENU_EDIT_COPY;
    case CM_VIEWER_PASTE: return IDS_MENU_EDIT_PASTE;
    case CM_VIEWER_CFG: return IDS_MENU_OPTIONS_CFG;
    case CM_VIEWER_ABOUT: return IDS_MENU_HELP_ABOUT;
    case sally::demo_view_actions::Next: return 4000;
    case sally::demo_view_actions::Previous: return 4001;
    case sally::demo_view_actions::Palette: return sally::demo_view_actions::PaletteLabel;
    default: return command >= CM_FILTER_FIRST && command <= CM_FILTER_LAST ? 4010 + command - CM_FILTER_FIRST : 0;
    }
}
}

bool CViewerWindow::InitializeActions()
{
    const auto connection = sally::plugin_actions::GetConnection();
    const auto label = LoadStr(sally::demo_view_actions::PaletteLabel);
    const bool initialized = Commands.Initialize(connection, HWindow, L"viewer", label.c_str(),
        sally::demo_view_actions::Palette, sally::demo_view_actions::Lookup, sally::demo_view_actions::Adapter,
        [this] {
            sally::plugin_actions::ActionState::Fields fields{
                {0, ActionRevision, Name}, {1, static_cast<std::uint64_t>(EnumFilesSourceUID), {}},
                {2, static_cast<std::uint64_t>(EnumFilesCurrentIndex), {}}};
            for (unsigned i = 0; i < vweCount; ++i) fields.push_back({3 + i, Enablers[i], {}});
            return fields;
        }, [this](unsigned command) { return ActionAvailable(command); },
        [this](unsigned command) { return ExecuteAction(command); }, false,
        [](HWND, unsigned key, bool control, bool shift, bool alt) {
            if (alt) return false;
            return key == VK_SPACE && !control ||
                (key == VK_INSERT && (control || shift)) || (key == VK_DELETE && shift);
        }, false);
    Commands.SetInputStarted([this] {
        ActionMenuPending = ActionMenuDelivered = false;
        ActionInputCaptured = Commands.CaptureMenu(ActionInputOrigin); Commands.EndMenu();
    });
    if (!connection && MainMenu)
    {
        MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_STATE; item.State = MENU_STATE_GRAYED;
        MainMenu->SetItemInfo(sally::demo_view_actions::Palette, FALSE, &item);
    }
    return !connection || initialized;
}
bool CViewerWindow::ActionAvailable(unsigned command)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_view_actions::Calls());
    if (!admission || ActionRevision == UINT64_MAX || !ActionAdmission) return false;
    if (command == CM_VIEWER_CUT) return Enablers[vweCut] != 0;
    if (command == CM_VIEWER_PASTE) return Enablers[vwePaste] != 0;
    if (command == sally::demo_view_actions::Next || command == sally::demo_view_actions::Previous)
    {
        if (EnumFilesSourceUID == -1 || Name.empty()) return false;
        const auto revision = ActionRevision; const auto name = Name;
        const auto uid = EnumFilesSourceUID; const auto originalIndex = EnumFilesCurrentIndex;
        int index = originalIndex;
        std::wstring path; BOOL noMore = FALSE, busy = FALSE;
        const bool found = SPLGetAdjacentFileNameForViewerOwned(SalamanderGeneral,
            command == sally::demo_view_actions::Previous, uid, &index,
            name.c_str(), FALSE, TRUE, path, &noMore, &busy) != FALSE;
        return found && revision == ActionRevision && name == Name && uid == EnumFilesSourceUID && originalIndex == EnumFilesCurrentIndex;
    }
    return sally::demo_view_actions::Lookup(L"viewer", command).has_value();
}
bool CViewerWindow::RouteAction(unsigned command)
{
    if (ForwardedAction == command) { ForwardedAction = 0; return false; }
    if (!Commands.Connected() || !sally::demo_view_actions::Lookup(L"viewer", command)) return false;
    if (ActionMenuPending)
    {
        if (ActionMenuCaptured && !ActionMenuDelivered)
        {
            ActionMenuDelivered = true;
            Commands.Route(command, &ActionMenuOrigin);
        }
        return true;
    }
    if (ActionInputCaptured)
    {
        ActionInputCaptured = false;
        Commands.Route(command, &ActionInputOrigin);
    }
    return true; // a posted native command cannot acquire a new source at delivery
}
SallyActionStatusV1 CViewerWindow::ExecuteAction(unsigned command)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_view_actions::Calls());
    if (!admission || !ActionAdmission || ActionRevision == UINT64_MAX) return SALLY_ACTION_UNAVAILABLE;
    if (command == sally::demo_view_actions::Next || command == sally::demo_view_actions::Previous)
    {
        const auto revision = ActionRevision; const auto name = Name;
        const auto uid = EnumFilesSourceUID; const auto originalIndex = EnumFilesCurrentIndex;
        int index = originalIndex;
        std::wstring path; BOOL noMore = FALSE, busy = FALSE;
        if (!SPLGetAdjacentFileNameForViewerOwned(SalamanderGeneral,
            command == sally::demo_view_actions::Previous, uid, &index,
            name.c_str(), FALSE, TRUE, path, &noMore, &busy)) return SALLY_ACTION_UNAVAILABLE;
        if (revision != ActionRevision || name != Name || uid != EnumFilesSourceUID || originalIndex != EnumFilesCurrentIndex)
            return SALLY_ACTION_STALE_ORIGIN;
        EnumFilesCurrentIndex = index; OpenFile(path.c_str());
        return SALLY_ACTION_OK;
    }
    // The existing native command adapter remains authoritative. A modal guard
    // prevents a nested operation from reusing the viewer while it is executing.
    // Open owns a separate continuation so it can validate before replacing Name.
    if (command == CM_VIEWER_OPEN)
    {
        sally::plugin_actions::DialogActionWindow::ModalOperation modal(Commands);
        if (!modal) return SALLY_ACTION_UNAVAILABLE;
        std::wstring filter = LoadStr(IDS_DMV_FILES_FILTER);
        for (auto& c : filter) if (c == L'|') c = L'\0';
        filter.push_back(L'\0');
        std::wstring directory = Name; SPLCutDirectoryOwned(SalamanderGeneral, directory);
        OPENFILENAMEW info{}; info.lStructSize = sizeof(info); info.hwndOwner = HWindow;
        info.lpstrFilter = filter.c_str(); info.nFilterIndex = 1;
        info.lpstrInitialDir = directory.empty() ? nullptr : directory.c_str();
        info.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY;
        std::vector<std::wstring> paths; if (!Name.empty()) paths.push_back(Name);
        const bool accepted = SPLSafeGetOpenFileNamesOwned(SalamanderGeneral, &info, paths) && paths.size() == 1;
        if (!modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
        if (accepted) OpenFile(paths[0].c_str());
        return SALLY_ACTION_OK;
    }
    sally::plugin_actions::DialogActionWindow::ModalOperation modal(Commands);
    if (!modal) return SALLY_ACTION_UNAVAILABLE;
    if (command == CM_VIEWER_CFG)
    {
        OnConfiguration(HWindow, [&modal] { return modal.Finish(); });
        return SALLY_ACTION_OK;
    }
    ForwardedAction = command;
    WindowProc(WM_COMMAND, command, 0);
    ForwardedAction = 0;
    return SALLY_ACTION_OK;
}
void CViewerWindow::UpdateActionMenu(CGUIMenuPopupAbstract* menu)
{
    if (!Commands.Connected() || !menu) return;
    const unsigned commands[] = {CM_VIEWER_OPEN, CM_VIEWER_EXIT, CM_VIEWER_CUT, CM_VIEWER_COPY,
        CM_VIEWER_PASTE, CM_VIEWER_CFG, CM_VIEWER_ABOUT, sally::demo_view_actions::Palette};
    const auto update = [&](unsigned command, std::wstring original) {
        auto label = Commands.MenuLabel(command, original.c_str());
        MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_STRING; item.String = label.data();
        menu->SetItemInfo(command, FALSE, &item);
    };
    for (const auto command : commands) update(command, LoadStr(Label(command)));
    for (unsigned command = CM_FILTER_FIRST; command <= CM_FILTER_LAST; ++command)
        update(command, L"&" + std::to_wstring(command - CM_FILTER_FIRST < 9 ? command - CM_FILTER_FIRST + 1 : 0) +
            L" " + LoadStr(IDS_FILTER) + L" " + std::to_wstring(command - CM_FILTER_FIRST + 1));
}

void CViewerWindow::EndActionInteraction()
{
    if (!ActionInteractionDepth || --ActionInteractionDepth) return;
    if (ActionGuiPending) ReleaseActionGui();
    if (ActionClosePending && HWindow && IsWindow(HWindow) && !Commands.Interacting())
    {
        ActionClosePending = false; PostMessageW(HWindow, WM_CLOSE, 0, 0);
    }
}
void CViewerWindow::ReleaseActionGui()
{
    if (ActionGuiReleased) return;
    ActionGuiReleased = true; ActionGuiPending = false;
    const auto bar = MenuBar; MenuBar = NULL;
    if (bar) SalamanderGUI->DestroyMenuBar(bar);
    const auto menu = MainMenu; MainMenu = NULL;
    if (menu) SalamanderGUI->DestroyMenuPopup(menu);
    const auto toolbar = ToolBar; ToolBar = NULL;
    if (toolbar) SalamanderGUI->DestroyToolBar(toolbar);
    if (Renderer.HWindow && IsWindow(Renderer.HWindow)) DestroyWindow(Renderer.HWindow);
    ReleaseGraphics();
}
