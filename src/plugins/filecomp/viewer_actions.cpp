// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "copy_command.h"

namespace
{
sally::filecomp::CloseTicketSource CloseTickets;
}

void CMainWindow::CaptureComboSelection()
{
    COMBOBOXINFO combo{sizeof(combo)};
    if (!ComboBox || !GetComboBoxInfo(ComboBox->HWindow, &combo) || !combo.hwndItem) return;
    SendMessageW(combo.hwndItem, EM_GETSEL, reinterpret_cast<WPARAM>(&NamedSelectionFirst), reinterpret_cast<LPARAM>(&NamedSelectionLast));
    NamedSelectionFocus = combo.hwndItem;
}
void CMainWindow::RestoreActionFocus()
{
    if (!InputEnabled || !DataValid || !IsWindowEnabled(HWindow) || NamedRestoringFocus) return;
    const auto restore = NamedFocus && IsWindow(NamedFocus) && IsChild(HWindow, NamedFocus) &&
        IsWindowVisible(NamedFocus) && IsWindowEnabled(NamedFocus) ? NamedFocus : FileView[Active]->HWindow;
    NamedRestoringFocus = true;
    SetFocus(restore);
    if (restore == NamedSelectionFocus) SendMessageW(restore, EM_SETSEL, NamedSelectionFirst, NamedSelectionLast);
    NamedRestoringFocus = false;
}
LRESULT CALLBACK CMainWindow::ComboSelectionInput(HWND window, UINT message, WPARAM low, LPARAM high, UINT_PTR id, DWORD_PTR data)
{
    auto& self = *reinterpret_cast<CMainWindow*>(data);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, ComboSelectionInput, id);
    const bool transition = message == WM_SETFOCUS || message == WM_KILLFOCUS || message == WM_ENABLE;
    const bool write = message == EM_SETSEL || message == CB_SETEDITSEL;
    if (transition)
    {
        // Capture before the combo's own focus-loss processing collapses the
        // edit range. Nested focus messages belong to the same native change.
        if (!self.NamedSelectionTransition && message == WM_KILLFOCUS && !self.NamedRestoringFocus)
            self.CaptureComboSelection();
        ++self.NamedSelectionTransition;
    }
    const bool explicitWrite = write && !self.NamedSelectionTransition && !self.NamedRestoringFocus;
    if (explicitWrite) self.NamedActions.Invalidate();
    const auto result = DefSubclassProc(window, message, low, high);
    if (explicitWrite) self.CaptureComboSelection();
    const bool editing = message == WM_KEYDOWN || message == WM_CHAR || message == WM_LBUTTONUP ||
        (message == WM_MOUSEMOVE && (low & MK_LBUTTON));
    if (editing && GetFocus() == self.NamedSelectionFocus && !self.NamedRestoringFocus && !self.NamedSelectionTransition)
    {
        const auto first = self.NamedSelectionFirst, last = self.NamedSelectionLast;
        self.CaptureComboSelection();
        if (first != self.NamedSelectionFirst || last != self.NamedSelectionLast) self.NamedActions.Invalidate();
    }
    if (transition) --self.NamedSelectionTransition;
    return result;
}

bool CMainWindow::InitializeActions()
{
    if (!sally::plugin_actions::GetConnection()) return true;
    const auto label = LangStr(IDS_ACTION_PALETTE);
    if (!NamedActions.Initialize(sally::plugin_actions::GetConnection(), HWindow, L"comparison", label.c_str(),
        sally::filecomp::PaletteCommand, sally::filecomp::ContextCommand, sally::filecomp::ContextAdapter,
        [this] {
            const auto focus = GetFocus();
            // Re-enabling a modal owner can transiently focus the root before
            // its captured child is restored. That is not a new command target.
            if (focus != HWindow && IsChild(HWindow, focus)) NamedFocus = focus;
            DWORD first = 0, last = 0;
            COMBOBOXINFO combo{sizeof(combo)};
            if (ComboBox && GetComboBoxInfo(ComboBox->HWindow, &combo) && NamedFocus == combo.hwndItem)
            {
                // A native combo collapses its selection while its modal owner
                // is disabled. Preserve the actual editing origin until focus
                // returns, rather than treating that transition as a user edit.
                if (NamedSelectionFocus != NamedFocus && focus == NamedFocus && !NamedSelectionTransition && !NamedRestoringFocus)
                    CaptureComboSelection();
                if (NamedSelectionFocus == NamedFocus) { first = NamedSelectionFirst; last = NamedSelectionLast; }
            }
            auto fields = sally::plugin_actions::ActionState::Fields{
                {1, ContentGeneration, Path1WStr}, {2, 0, Path2WStr},
                {3, static_cast<std::uint32_t>(SelectedDifference), {}},
                {4, static_cast<std::uint32_t>(Active), {}},
                {5, DataValid ? 1ull : 0ull, {}}, {6, InputEnabled ? 1ull : 0ull, {}},
                {7, reinterpret_cast<std::uintptr_t>(NamedFocus), {}}, {8, first, {}}, {9, last, {}},
                {10, IsZoomed(HWindow) ? 1ull : 0ull, {}},
                {11, 0, ComboBox ? SPLGetWindowTextOwned(ComboBox->HWindow) : std::wstring{}}};
            return fields;
        }, [this](unsigned command) { return ActionAvailable(command); },
        [this](unsigned command) { return ExecuteAction(command); }, false,
        [this](HWND focus, unsigned key, bool control, bool, bool alt) {
            NamedActions.Invalidate();
            const bool view = focus == HWindow || focus == LeftFileViewHWnd || focus == RightFileViewHWnd;
            if (!view || !InputEnabled || (control && alt)) return false;
            return (!control && !alt && key >= 'A' && key <= 'Z') || key == VK_TAB ||
                (alt && (key == 'D' || key == 'J' || key == 'K' || key == VK_UP || key == VK_DOWN ||
                    key == VK_LEFT || key == VK_RIGHT || key == VK_HOME || key == VK_END)) ||
                (!alt && (key == VK_OEM_COMMA || key == VK_OEM_PERIOD));
        }, false)) return false;
    COMBOBOXINFO combo{sizeof(combo)};
    if (!ComboBox || !GetComboBoxInfo(ComboBox->HWindow, &combo) ||
        !SetWindowSubclass(ComboBox->HWindow, ComboSelectionInput, 0x46435345, reinterpret_cast<DWORD_PTR>(this)) ||
        !SetWindowSubclass(combo.hwndItem, ComboSelectionInput, 0x46435345, reinterpret_cast<DWORD_PTR>(this)))
    {
        if (ComboBox) RemoveWindowSubclass(ComboBox->HWindow, ComboSelectionInput, 0x46435345);
        if (combo.hwndItem) RemoveWindowSubclass(combo.hwndItem, ComboSelectionInput, 0x46435345);
        NamedActions.Close(); return false;
    }
    const auto file = GetSubMenu(GetMenu(HWindow), 0);
    if (file) InsertMenuW(file, 0, MF_BYPOSITION | MF_STRING, sally::filecomp::PaletteCommand, label.c_str());
    RefreshActionLabels();
    return true;
}

bool CMainWindow::ActionAvailable(unsigned command) const
{
    if (!InputEnabled || NamedExecuting) return false;
    switch (command)
    {
    case CM_FIRSTDIFF: case CM_PREVDIFF: case CM_NEXTDIFF: case CM_LASTDIFF:
    case CM_ALTUP: case CM_ALTDOWN: return DataValid && DifferencesCount > 0;
    case CM_COPY:
    {
        COMBOBOXINFO combo{sizeof(combo)};
        if (ComboBox && GetComboBoxInfo(ComboBox->HWindow, &combo) && NamedFocus == combo.hwndItem)
        {
            DWORD first = 0, last = 0;
            SendMessageW(combo.hwndItem, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
            return first != last;
        }
        return DataValid && FileView[Active] && FileView[Active]->IsSelected();
    }
    case CM_SELECTALL: return DataValid && FileView[Active] && ViewMode == fvmStandard;
    case CM_RECOMPARE: return DataValid || FirstCompare;
    case CM_WORDWRAP: case CM_SHOWCARET: case CM_ONLYDIFFERENCES: case CM_DETAILDIFF:
        return DataValid && FileView[fviLeft] && FileView[fviLeft]->Is(fvtText);
    case CM_CBACTIVATE: return DataValid && DifferencesCount > 0;
    case CM_SWITCHWINDOW: return DataValid;
    default: return sally::filecomp::ActionForCommand(command) != nullptr;
    }
}

bool CMainWindow::RouteAction(unsigned command)
{
    // Shutdown cancellation must work while the host action service is paused.
    if (command == CM_EXIT && FilecompReleaseInProgress.load()) return false;
    if (!sally::plugin_actions::GetConnection() || !sally::filecomp::ActionForCommand(command)) return false;
    if (NamedForwardPending && NamedForwardCommand == command) { NamedForwardPending = false; return false; }
    if (NamedExecuting || NamedMenuActive) return true;
    if (NamedMenuPending)
    {
        if (NamedMenuCaptured && !NamedMenuDelivered)
        {
            NamedMenuDelivered = true;
            NamedActions.Route(command, &NamedMenuOrigin);
        }
        return true;
    }
    NamedActions.Route(command);
    return true;
}
SallyActionStatusV1 CMainWindow::ExecuteAction(unsigned command)
{
    if (!ActionAvailable(command) || NamedMenuActive) return SALLY_ACTION_UNAVAILABLE;
    if (command == CM_EXIT)
    {
        if (NamedCloseDelivering) { NamedCloseAccepted = true; return SALLY_ACTION_OK; }
        SallyActionOriginV1 origin{};
        const auto ticket = CloseTickets.Next();
        if (!ticket || !NamedActions.CopyInvocationOrigin(origin)) return SALLY_ACTION_UNAVAILABLE;
        if (!NamedClose.Offer(ticket, origin)) return SALLY_ACTION_UNAVAILABLE;
        if (!PostMessageW(HWindow, sally::filecomp::CloseMessage, ticket, 0))
        { NamedClose.Cancel(ticket); return SALLY_ACTION_UNAVAILABLE; }
        return SALLY_ACTION_OK;
    }
    struct Invocation
    {
        CMainWindow& Owner;
        ~Invocation() { Owner.NamedExecuting = Owner.NamedForwardPending = false; Owner.NamedActions.Invalidate(); Owner.RefreshActionLabels(); }
    } invocation{*this};
    NamedExecuting = NamedForwardPending = true;
    NamedForwardCommand = command == CM_PREVDIFF ? CM_ALTUP : command == CM_NEXTDIFF ? CM_ALTDOWN : command;
    sally::plugin_actions::DialogActionWindow::ModalOperation modal(NamedActions);
    if (!modal) return SALLY_ACTION_UNAVAILABLE;
    SendMessageW(command == CM_SELECTALL ? FileView[Active]->HWindow : HWindow, WM_COMMAND, NamedForwardCommand, 0);
    return SALLY_ACTION_OK;
}
bool CMainWindow::DeliverActionClose(std::uintptr_t ticket)
{
    const auto origin = NamedClose.Take(ticket);
    if (!origin || !NamedActions.Live()) return false;
    NamedCloseDelivering = true; NamedCloseAccepted = false;
    NamedActions.Route(CM_EXIT, &*origin);
    NamedCloseDelivering = false;
    return NamedCloseAccepted;
}
void CMainWindow::ActionMenuMessage(UINT message, WPARAM parameter, LPARAM detail)
{
    if (!NamedActions.Connected()) return;
    if (message == WM_ENTERMENULOOP) NamedMenuPending = NamedMenuDelivered = false;
    if (message == WM_INITMENUPOPUP && !HIWORD(detail) && !NamedMenuActive)
    {
        RefreshActionLabels(reinterpret_cast<HMENU>(parameter));
        NamedMenuCaptured = NamedActions.CaptureMenu(NamedMenuOrigin);
        NamedMenuActive = true;
    }
    if (message == WM_EXITMENULOOP && NamedMenuActive)
    {
        NamedActions.EndMenu(); NamedMenuActive = false; NamedMenuPending = true;
    }
}
bool CMainWindow::ProcessActionMessage(const MSG& message)
{
    if (!NamedActions.Connected()) return false;
    if (message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN || message.message == WM_LBUTTONDOWN || message.message == WM_RBUTTONDOWN)
        NamedMenuPending = NamedMenuDelivered = false;
    if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE && !GetCapture() &&
        (message.hwnd == HWindow || IsChild(HWindow, message.hwnd)))
    {
        SendMessageW(HWindow, WM_COMMAND, CM_CANCEL, 0);
        return true;
    }
    return NamedActions.HandleMessage(message);
}
void CMainWindow::RefreshActionLabels(HMENU menu)
{
    if (!NamedActions.Connected()) return;
    if (!menu) menu = GetMenu(HWindow);
    const auto focus = GetFocus();
    // Re-enabling a modal owner can transiently focus the root before
            // its captured child is restored. That is not a new command target.
            if (focus != HWindow && IsChild(HWindow, focus)) NamedFocus = focus;
    for (int index = 0; index < GetMenuItemCount(menu); ++index)
    {
        const auto child = GetSubMenu(menu, index);
        if (child) RefreshActionLabels(child);
        const auto command = GetMenuItemID(menu, index);
        const auto action = sally::filecomp::ActionForCommand(command);
        if (!action) continue;
        auto original = LangStr(action->Label);
        if (command == CM_MAXLEFTVIEW) original = LangStr(SplitBar->GetType() == sbHorizontal ? IDS_MAXTOPVIEW : IDS_MAXLEFTVIEW);
        if (command == CM_MAXRIGHTVIEW) original = LangStr(SplitBar->GetType() == sbHorizontal ? IDS_MAXBOTTOMVIEW : IDS_MAXRIGHTVIEW);
        auto label = NamedActions.MenuLabel(action->Command, original.c_str());
        if (command == CM_HELP && label.find(L'\t') == std::wstring::npos) label += L"\tF1"; // protected native help
        if (command == CM_EXIT) label += L"\tAlt+F4"; // protected native window close
        MENUITEMINFOW item{sizeof(item)};
        item.fMask = MIIM_STRING; item.dwTypeData = label.data();
        SetMenuItemInfoW(menu, command, FALSE, &item);
        EnableMenuItem(menu, command, MF_BYCOMMAND | ((command == sally::filecomp::PaletteCommand || ActionAvailable(command)) ? MF_ENABLED : MF_GRAYED));
    }
}
