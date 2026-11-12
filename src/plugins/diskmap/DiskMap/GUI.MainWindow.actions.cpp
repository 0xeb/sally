// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "GUI.MainWindow.h"

extern CSalamanderGeneralAbstract* SalamanderGeneral;

using namespace sally::diskmap_actions;

bool CMainWindow::InitializeActions()
{
    if (!ActionSource->Identity) return false;
    if (!sally::plugin_actions::GetConnection()) return true;
    ActionSource->Destination.Capture();
    const auto label = SPLLoadStrOwned(SalamanderGeneral, CWindow::s_hResInstance, PaletteLabel);
    if (!NamedActions.Initialize(sally::plugin_actions::GetConnection(), _hWnd, L"viewer", label.c_str(),
        PaletteCommand, Lookup, Adapter,
        [this] {
            const auto preferences = ReadPreferences();
            std::wstring selected;
            if (_diskMap) _diskMap->GetSelectedFileName(selected);
            return sally::plugin_actions::ActionState::Fields{
                {0, preferences.Generation, {}},
                {7, static_cast<std::uint64_t>(OwnedAncestorLevel), OwnedDirectoryPath},
                {8, OwnedDirectoryMenu ? 1ull : 0ull, {}},
                {9, ActionSource->Destination.Token(), {}},
                {1, ActionGeneration, _path ? _path->GetString() : L""},
                {2, _diskMap ? reinterpret_cast<std::uintptr_t>(_diskMap->GetViewDirectory(0)) : 0, std::move(selected)},
                {3, _diskMap && _diskMap->CanAbort() ? 1ull : 0ull, {}},
                {4, _diskMap && _diskMap->GetDirectoryOverlayVisibility() ? 1ull : 0ull, {}},
                {5, _diskMap && _diskMap->GetTooltipEnabled() ? 1ull : 0ull, {}},
                {6, _tooltip ? static_cast<std::uint64_t>(_tooltip->GetPathFormat()) : 0, {}}};
        }, [this](unsigned command) { return ActionAvailable(command); },
        [this](unsigned command) { return ExecuteAction(command); }, false,
        [this](HWND focus, unsigned key, bool control, bool, bool alt) {
            if ((control && alt) || !_diskMap || (focus != _hWnd && focus != _diskMap->GetHandle())) return false;
            return key == 'F' || key == VK_SPACE || key == VK_RETURN || key == VK_BACK ||
                key == VK_ADD || key == VK_SUBTRACT || key == VK_OEM_PLUS || key == VK_OEM_MINUS;
        }, true, true)) return false;
    NamedActions.SetInputStarted([this] { ActionMenuPending = ActionMenuDelivered = false; ActionSource->Destination.Capture(); InvalidateActions(); });
    const auto file = GetSubMenu(GetMenu(_hWnd), 0);
    if (file) InsertMenuW(file, 0, MF_BYPOSITION | MF_STRING, PaletteCommand, label.c_str());
    RefreshActionLabels();
    return true;
}

bool CMainWindow::ActionAvailable(unsigned command)
{
    if (!_hWnd || !_diskMap || ActionExecuting || ActionMenuOpening || ActionMenuActive || (OwnedActionMenu && !OwnedMenuSubmitting) || ActionGeneration == UINT64_MAX || ReadPreferences().Generation == UINT64_MAX) return false;
    switch (command)
    {
    case IDM_FILE_OPEN: return _diskMap->IsFileSelected() != FALSE;
    case IDM_FILE_FOCUSINSALAMANDER: return (!ActionSource->Destination.Supported() || ActionSource->Destination.Token()) && _callback && _diskMap->IsFileSelected() && _callback->CanFocusFile();
    case IDM_FILE_ABORT: return _diskMap->CanAbort() != FALSE;
    case IDM_FILE_REFRESH: return _diskMap->CanPopulate() != FALSE;
    case IDM_VIEW_ZOOMIN: return _diskMap->CanZoomIn() != FALSE;
    case IDM_VIEW_ZOOMOUT: case IDM_VIEW_GOTOROOT: return _diskMap->CanZoomOut() != FALSE;
    case IDM_VIEW_LOG: return _logWindow && _logWindow->GetHandle();
    case DirectoryParent: return OwnedActionMenu && OwnedDirectoryMenu && OwnedAncestorLevel > 0 && _diskMap->CanZoomOut();
    case DirectoryPanel: return (!ActionSource->Destination.Supported() || ActionSource->Destination.Token()) && OwnedActionMenu && OwnedDirectoryMenu && !OwnedDirectoryPath.empty() && _callback && _callback->CanOpenFolder();
    default: return Find(command) != nullptr;
    }
}

bool CMainWindow::RouteAction(unsigned command)
{
    if (!sally::plugin_actions::GetConnection() || !Find(command)) return false;
    if (ActionForward && ActionForwardCommand == command) { ActionForward = false; return false; }
    if (ActionExecuting || ActionMenuOpening || ActionMenuActive || OwnedActionMenu) return true;
    if (ActionMenuPending)
    {
        if (ActionMenuCaptured && !ActionMenuDelivered && command == ActionMenuExpected)
        {
            ActionMenuDelivered = true;
            NamedActions.Route(command, &ActionMenuOrigin);
        }
        return true;
    }
    NamedActions.Route(command);
    return true;
}

SallyActionStatusV1 CMainWindow::ExecuteAction(unsigned command)
{
    const auto generation = ActionGeneration;
    if (!ActionAvailable(command) || generation != ActionGeneration || !_hWnd) return SALLY_ACTION_UNAVAILABLE;
    sally::plugin_actions::DialogActionWindow::ModalOperation modal(NamedActions);
    if (!modal) return SALLY_ACTION_UNAVAILABLE;
    struct Invocation
    {
        CMainWindow& Owner;
        ~Invocation() { Owner.ActionExecuting = Owner.ActionForward = false; Owner.NamedActions.Invalidate(); }
    } invocation{*this};
    ActionExecuting = ActionForward = true;
    ActionForwardCommand = command;
    OnCommand(static_cast<int>(command), nullptr, 0);
    return SALLY_ACTION_OK;
}

bool CMainWindow::ProcessActionMessage(const MSG& message)
{
    if ((message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN) &&
        (message.hwnd == _hWnd || IsChild(_hWnd, message.hwnd)) && !ActionExecuting &&
        !ActionMenuOpening && !ActionMenuActive && !OwnedActionMenu && !NamedActions.Interacting() && !GetCapture())
    {
        ActionSource->Destination.Capture(); InvalidateActions();
    }
    const bool handled = NamedActions.HandleMessage(message);
    return handled;
}

void CMainWindow::ActionMenuMessage(UINT message, WPARAM argument, LPARAM detail)
{
    if (!NamedActions.Connected() || OwnedActionMenu) return;
    if (message == WM_ENTERMENULOOP)
    {
        ActionSource->Destination.Capture();
        ActionMenuPending = ActionMenuDelivered = false; ActionMenuExpected = 0;
        ActionMenuCaptured = NamedActions.CaptureMenu(ActionMenuOrigin);
        NamedActions.EndMenu(); // Opening guard is native-menu specific; do not disable the system palette.
        ActionMenuOpening = true;
    }
    if (message == WM_INITMENU)
    {
        ActionMenuOpening = false;
        ActionMenuActive = reinterpret_cast<HMENU>(argument) == GetMenu(_hWnd);
        if (!ActionMenuActive) ActionMenuCaptured = false;
    }
    if (message == WM_INITMENUPOPUP && !HIWORD(detail) && ActionMenuActive)
        RefreshActionLabels(reinterpret_cast<HMENU>(argument));
    if (message == WM_MENUSELECT && ActionMenuActive && !(HIWORD(argument) & MF_POPUP) && Find(LOWORD(argument)))
        ActionMenuExpected = LOWORD(argument);
    if (message == WM_EXITMENULOOP)
    {
        ActionMenuOpening = ActionMenuActive = false;
        ActionMenuPending = ActionMenuCaptured;
        if (ActionClosePending) { ActionClosePending = false; PostMessageW(_hWnd, WM_CLOSE, 0, 0); }
    }
}

void CMainWindow::RefreshActionLabels(HMENU menu)
{
    if (!NamedActions.Connected()) return;
    if (!menu) menu = GetMenu(_hWnd);
    for (int index = 0; index < GetMenuItemCount(menu); ++index)
    {
        const auto child = GetSubMenu(menu, index);
        if (child) RefreshActionLabels(child);
        const auto command = GetMenuItemID(menu, index);
        const auto* definition = Find(command);
        if (!definition) continue;
        auto original = ActionMenuCaptions.find(command);
        if (original == ActionMenuCaptions.end())
        {
            const auto length = GetMenuStringW(menu, command, nullptr, 0, MF_BYCOMMAND);
            std::wstring caption(static_cast<std::size_t>(length) + 1, L'\0');
            const auto copied = GetMenuStringW(menu, command, caption.data(), static_cast<int>(caption.size()), MF_BYCOMMAND);
            caption.resize(copied > 0 ? static_cast<std::size_t>(copied) : 0);
            original = ActionMenuCaptions.emplace(command, std::move(caption)).first;
        }
        const auto label = NamedActions.MenuLabel(command, original->second.c_str());
        MENUITEMINFOW item{sizeof(item)};
        item.fMask = MIIM_STRING; item.dwTypeData = const_cast<wchar_t*>(label.c_str());
        SetMenuItemInfoW(menu, index, TRUE, &item);
    }
}

void CDiskMapViewConnector::ActionStateChanged() { ActionOwner->InvalidateActions(); }
bool CDiskMapViewConnector::HasActions() const { return sally::plugin_actions::GetConnection() != nullptr; }
bool CDiskMapViewConnector::BeginActionMenu(const std::wstring& path, int level, bool directory) { return ActionOwner->BeginOwnedActionMenu(path, level, directory); }
bool CDiskMapViewConnector::SubmitActionMenu(unsigned command) { return ActionOwner->SubmitOwnedActionMenu(command); }
void CDiskMapViewConnector::EndActionMenu() { ActionOwner->EndOwnedActionMenu(); }
bool CMainWindow::BeginOwnedActionMenu(const std::wstring& path, int level, bool directory)
{
    if (OwnedActionMenu || ActionExecuting || !NamedActions.Live()) return false;
    ActionSource->Destination.Capture();
    OwnedActionMenu = true; OwnedDirectoryMenu = directory;
    OwnedDirectoryPath = path; OwnedAncestorLevel = level;
    if (!NamedActions.SetContext(directory ? L"directory" : L"viewer")) { EndOwnedActionMenu(); return false; }
    OwnedMenuCaptured = NamedActions.CaptureMenu(OwnedMenuOrigin);
    if (!OwnedMenuCaptured) { EndOwnedActionMenu(); return false; }
    return true;
}
bool CMainWindow::SubmitOwnedActionMenu(unsigned command)
{
    if (!OwnedMenuCaptured || OwnedMenuSubmitting) return false;
    OwnedMenuCaptured = false;
    OwnedMenuSubmitting = true;
    struct Submission { bool& Active; ~Submission() { Active = false; } } submission{OwnedMenuSubmitting};
    NamedActions.EndMenu();
    return NamedActions.Route(command, &OwnedMenuOrigin);
}
void CMainWindow::EndOwnedActionMenu()
{
    NamedActions.EndMenu();
    OwnedMenuCaptured = OwnedActionMenu = OwnedDirectoryMenu = false;
    OwnedAncestorLevel = 0; OwnedDirectoryPath.clear();
    if (NamedActions.Live()) NamedActions.SetContext(L"viewer");
    if (ActionClosePending) { ActionClosePending = false; PostMessageW(_hWnd, WM_CLOSE, 0, 0); }
}
