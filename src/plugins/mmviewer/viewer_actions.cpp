// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "mmviewer.rh2"
#include "parser.h"
#include "output.h"
#include "renderer.h"
#include "mmviewer.h"
#include "command_actions.h"
#include <cwchar>

bool CViewerWindow::InitializeActions()
{
    if (!sally::plugin_actions::GetConnection()) return true;
    const auto palette = LangStr(IDS_COMMAND_PALETTE);
    return NamedActions.Initialize(sally::plugin_actions::GetConnection(), HWindow,
        Renderer.SourceUid() < 0 ? L"viewer.standalone" : L"viewer.source", palette.c_str(),
        sally::mmviewer::PaletteCommand, sally::mmviewer::ContextCommand, sally::mmviewer::ContextAdapter,
        [this] { return sally::plugin_actions::ActionState::Fields{
            {1, Renderer.ContentGeneration, Renderer.FileName},
            {2, static_cast<std::uint32_t>(Renderer.SourceUid()), {}},
            {3, static_cast<std::uint32_t>(Renderer.SourceIndex()), {}},
            {4, IsZoomed(HWindow) ? 1ull : 0ull, {}}}; },
        [this](unsigned command) { return ActionAvailable(command); },
        [this](unsigned command) { return ExecuteAction(command); }, false,
        [this](HWND focus, unsigned key, bool control, bool, bool alt) {
            return !control && !alt && (key == VK_SPACE || key == VK_BACK) && Renderer.SourceUid() >= 0 &&
                (focus == HWindow || focus == Renderer.HWindow);
        });
}
bool CViewerWindow::SynchronizeActionContext()
{
    return !NamedActions.Connected() || NamedActions.SetContext(Renderer.SourceUid() < 0 ? L"viewer.standalone" : L"viewer.source");
}
bool CViewerWindow::ActionAvailable(unsigned command) const
{
    const auto action = sally::mmviewer::ActionForCommand(command);
    if (!action || (action->Source && Renderer.SourceUid() < 0)) return false;
    if (command == CM_COPY || command == CM_FILES_EXPORT_HTML) return !Renderer.FileName.empty();
    return true;
}
bool CViewerWindow::RouteAction(unsigned command)
{
    if (!sally::plugin_actions::GetConnection() || !sally::mmviewer::ActionForCommand(command)) return false;
    if (NamedForwardPending && NamedForwardCommand == command)
    {
        NamedForwardPending = false;
        return false;
    }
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
SallyActionStatusV1 CViewerWindow::ExecuteAction(unsigned command)
{
    if (!ActionAvailable(command) || NamedExecuting || NamedMenuActive) return SALLY_ACTION_UNAVAILABLE;
    if (command == CM_EXIT)
    {
        PostMessageW(HWindow, WM_CLOSE, 0, 0);
        return SALLY_ACTION_OK;
    }
    struct Invocation
    {
        CViewerWindow& Owner;
        ~Invocation()
        {
            Owner.NamedForwardPending = Owner.NamedExecuting = false;
            Owner.NamedActions.Invalidate();
            Owner.SynchronizeActionContext();
        }
    } invocation{*this};
    NamedExecuting = NamedForwardPending = true; NamedForwardCommand = command;
    sally::plugin_actions::DialogActionWindow::ModalOperation modal(NamedActions);
    if (!modal) return SALLY_ACTION_UNAVAILABLE;
    SendMessageW(Renderer.HWindow, WM_COMMAND, command, 0);
    return SALLY_ACTION_OK;
}
bool CViewerWindow::ProcessActionMessage(const MSG& message)
{
    if (NamedActions.Connected() && message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE &&
        !NamedActions.Busy() && !GetCapture() && (message.hwnd == HWindow || IsChild(HWindow, message.hwnd)))
    {
        PostMessageW(HWindow, WM_CLOSE, 0, 0);
        return true;
    }
    return false;
}
void CViewerWindow::RefreshActionLabels(CGUIMenuPopupAbstract* popup)
{
    if (!NamedActions.Connected() || !popup) return;
    for (int index = 0; index < popup->GetItemCount(); ++index)
    {
        MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_ID | MENU_MASK_SUBMENU;
        if (!popup->GetItemInfo(index, TRUE, &item)) continue;
        if (item.SubMenu) RefreshActionLabels(item.SubMenu);
        const auto action = sally::mmviewer::ActionForCommand(item.ID);
        if (!action) continue;
        const auto original = LangStr(action->Label);
        auto label = NamedActions.MenuLabel(action->Command, original.c_str());
        item.Mask = MENU_MASK_STRING; item.String = label.data();
        popup->SetItemInfo(index, TRUE, &item);
    }
}
