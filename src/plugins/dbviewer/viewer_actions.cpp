// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "dbviewer.rh2"
#include "data.h"
#include "renderer.h"
#include "dialogs.h"
#include "dbviewer.h"
#include "command_actions.h"
#include <algorithm>

namespace
{
using sally::dbviewer::ActionForCommand;
using sally::dbviewer::ActionForAdapter;
using sally::plugin_actions::ActionState;
std::uint64_t Number(int value) { return static_cast<std::uint32_t>(value); }
}

bool CViewerWindow::InitializeActions()
{
    if (!sally::plugin_actions::GetConnection())
        return true; // hosts without the optional bridge retain their accelerator table
    ObserveActions();
    const auto context = Renderer.EnumFilesSourceUID < 0 ? L"viewer.standalone" : L"viewer.source";
    const bool ready = NamedActions.Initialize(sally::plugin_actions::GetConnection(), HWindow, context,
        this, CaptureNamedAction, QueryNamedAction, ExecuteNamedAction, NamedBindingsChanged);
    NamedContextValid = ready;
    UpdateEnablers();
    if (ready) SynchronizeEncodingActions(true);
    return ready;
}

bool CViewerWindow::SynchronizeActionContext() noexcept
{
    try
    {
        NamedContextValid = NamedActions.SetContext(Renderer.EnumFilesSourceUID < 0 ? L"viewer.standalone" : L"viewer.source");
    }
    catch (...) { NamedContextValid = false; }
    return NamedContextValid;
}

void CViewerWindow::ObserveActions() noexcept
{
    try
    {
        int x = 0, y = 0, anchorX = 0, anchorY = 0;
        Renderer.Selection.GetFocus(&x, &y);
        Renderer.Selection.GetAnchor(&anchorX, &anchorY);
        const auto file = Renderer.Database.GetFileName();
        ActionState::Fields fields{
            {1, Number(Renderer.EnumFilesSourceUID), file ? file : L""},
            {2, Number(Renderer.EnumFilesCurrentIndex), Renderer.Coding},
            {3, Number(Renderer.AutoSelect), Renderer.DefaultCoding},
            {4, Number(Renderer.Database.IsOpened() ? Renderer.Database.GetRowCount() : 0), FindDialog.Text},
            {5, Number(Renderer.Database.GetColumnCount()), {}},
            {6, Number(x), {}}, {7, Number(y), {}},
            {8, Number(anchorX), {}}, {9, Number(anchorY), {}},
            {10, Number(Renderer.GetBookmarkCount()), {}},
            {11, Number(Renderer.DragMode), {}}, {12, Number(Renderer.DragColumn), {}},
            {13, Number(Renderer.TopIndex), {}}, {14, Number(Renderer.XOffset), {}},
            {15, Number(FindDialog.Forward), {}}, {16, Number(FindDialog.WholeWords), {}},
            {17, Number(FindDialog.CaseSensitive), {}}, {18, Number(FindDialog.Regular), {}},
            {19, Number(Renderer.Database.IsOpened()), {}}, {20, Number(IsZoomed(HWindow)), {}}};
        for (int index = 0; index < Renderer.Database.GetColumnCount(); ++index)
        {
            const auto column = Renderer.Database.GetColumn(index);
            fields.push_back({100, Number(column->OriginalIndex), {}});
            fields.push_back({101, Number(column->Visible), {}});
            fields.push_back({102, Number(column->Width), {}});
        }
        NamedState.Observe(std::move(fields));
        NamedReadFailed = false;
    }
    catch (...)
    {
        NamedState.Invalidate();
        NamedReadFailed = true;
    }
}

void CViewerWindow::ObserveRendererInput(UINT message)
{
    if (message == WM_IME_STARTCOMPOSITION || message == WM_IME_ENDCOMPOSITION)
    {
        NamedComposing = message == WM_IME_STARTCOMPOSITION;
        NamedState.Invalidate();
    }
    if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_LBUTTONDOWN ||
        message == WM_LBUTTONUP || message == WM_RBUTTONDOWN || message == WM_MOUSEWHEEL ||
        message == WM_MOUSEHWHEEL || message == WM_HSCROLL || message == WM_VSCROLL ||
        (message == WM_MOUSEMOVE && GetCapture() == Renderer.HWindow))
        NamedState.Invalidate();
}

bool CViewerWindow::ProcessActionMessage(const MSG& message)
{
    if (!NamedActions.Connected() || (message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN))
        return false;
    const auto key = message.wParam;
    const bool protectedInput = NamedExecuting || NamedPopupActive || NamedMenuActive || NamedComposing ||
        GetCapture() || Renderer.DragMode != dsmNone || Renderer.DragColumn != -1 ||
        (message.hwnd != HWindow && message.hwnd != Renderer.HWindow) ||
        key == VK_ESCAPE || key == VK_RETURN || key == VK_TAB || key == VK_APPS ||
        (key >= VK_PRIOR && key <= VK_DOWN) || GetKeyState(VK_MENU) < 0 ||
        (key == VK_F10 && GetKeyState(VK_SHIFT) < 0);
    if (protectedInput) return false;
    if (!SynchronizeActionContext()) return true;
    SynchronizeEncodingActions();
    return NamedActions.HandleKey(key, message.lParam, protectedInput, NamedComposing);
}

bool CViewerWindow::ActionAvailable(unsigned command)
{
    const auto action = ActionForCommand(command);
    if (!action || !NamedActions.Ready() || !NamedContextValid || NamedReadFailed || !NamedState.Live() || NamedExecuting ||
        NamedMenuActive || NamedPopupActive || NamedComposing || GetCapture() ||
        !IsWindow(HWindow) || !IsWindowVisible(HWindow) || !IsWindowEnabled(HWindow))
        return false;
    UpdateEnablers();
    return action->Enabler < vweCount && (!action->Enabler || Enablers[action->Enabler]);
}

bool CViewerWindow::RouteActionCommand(unsigned command)
{
    if (!NamedActions.Connected())
        return false;
    if (NamedForwardPending && NamedForwardCommand == command)
    {
        NamedForwardPending = false; // consume only our one synchronous adapter delivery
        return false;
    }
    if (NamedExecuting || NamedPopupActive || NamedMenuActive)
        return true;
    if (!SynchronizeActionContext()) return true;
    SynchronizeEncodingActions(true);
    const auto action = ActionForCommand(command);
    const auto encoding = EncodingMenu ? EncodingMenu->ByCommand(command) : nullptr;
    if (!action && !encoding)
        return command > CM_CODING_FIRST && command <= CM_CODING_LAST; // never reuse a disappeared menu slot
    SallyActionOriginV1 origin{};
    if (NamedMenuPending)
    {
        if (!NamedMenuCaptured || NamedMenuDelivered) return true;
        origin = NamedMenuOrigin;
        NamedMenuDelivered = true;
    }
    else if (!NamedActions.Capture(SALLY_ACTION_SOURCE_DIRECT, origin))
        return true;
    NamedActions.Invoke(action ? action->Id : encoding->Id.c_str(), origin);
    return true;
}

SallyActionStatusV1 SALLY_ACTION_CALL CViewerWindow::CaptureNamedAction(void* target, SallyActionStateV1* result)
{
    if (!result || result->Size < sizeof(*result) || result->Version != SALLY_ACTIONS_ABI_V1)
        return SALLY_ACTION_INVALID_ARGUMENT;
    auto& viewer = *static_cast<CViewerWindow*>(target);
    viewer.ObserveActions();
    if (!viewer.NamedState.Live()) return SALLY_ACTION_QUIESCING;
    if (viewer.NamedReadFailed) return SALLY_ACTION_OUT_OF_MEMORY;
    const auto token = viewer.NamedState.Capture();
    std::copy(token.begin(), token.end(), std::begin(result->Values));
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 SALLY_ACTION_CALL CViewerWindow::QueryNamedAction(void* target, std::uint64_t adapter,
    const SallyActionOriginV1*, SallyActionQueryV1* result)
{
    if (!result || result->Size < sizeof(*result) || result->Version != SALLY_ACTIONS_ABI_V1)
        return SALLY_ACTION_INVALID_ARGUMENT;
    const auto action = ActionForAdapter(adapter);
    auto& viewer = *static_cast<CViewerWindow*>(target);
    const auto encoding = viewer.EncodingForAdapter(adapter);
    if (!action && !encoding) return SALLY_ACTION_MISSING;
    result->Flags = (action ? viewer.ActionAvailable(action->Command) : viewer.EncodingAvailable(*encoding)) ? SALLY_ACTION_AVAILABLE : 0;
    result->ReasonLength = 0;
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 SALLY_ACTION_CALL CViewerWindow::ExecuteNamedAction(void* target, std::uint64_t adapter,
    const SallyActionOriginV1*)
{
    const auto action = ActionForAdapter(adapter);
    auto& viewer = *static_cast<CViewerWindow*>(target);
    const auto encoding = viewer.EncodingForAdapter(adapter);
    if (!action && !encoding) return SALLY_ACTION_MISSING;
    if (!(action ? viewer.ActionAvailable(action->Command) : viewer.EncodingAvailable(*encoding))) return SALLY_ACTION_UNAVAILABLE;
    struct Invocation
    {
        CViewerWindow& Viewer;
        ~Invocation()
        {
            Viewer.NamedForwardPending = false;
            Viewer.NamedExecuting = false;
            Viewer.NamedState.Invalidate();
            Viewer.SynchronizeActionContext();
        }
    } invocation{viewer};
    viewer.NamedExecuting = true;
    if (encoding)
        viewer.Renderer.ApplyConversion(encoding->Input.Name.c_str(), encoding->Input.Table.data());
    else
    {
        viewer.NamedForwardPending = true;
        viewer.NamedForwardCommand = action->Command;
        SendMessageW(viewer.HWindow, WM_COMMAND, action->Command, 0);
    }
    return SALLY_ACTION_OK;
}

void SALLY_ACTION_CALL CViewerWindow::NamedBindingsChanged(void* target, std::uint64_t)
{
    auto& viewer = *static_cast<CViewerWindow*>(target);
    viewer.SynchronizeEncodingActions();
    viewer.RefreshActionLabels(viewer.MainMenu);
}

void CViewerWindow::RefreshActionLabels(CGUIMenuPopupAbstract* popup) noexcept
{
    if (!NamedActions.Connected() || !popup) return;
    try
    {
        for (int index = 0; index < popup->GetItemCount(); ++index)
        {
            MENU_ITEM_INFO item{};
            item.Mask = MENU_MASK_ID | MENU_MASK_SUBMENU;
            if (!popup->GetItemInfo(index, TRUE, &item)) continue;
            if (item.SubMenu) RefreshActionLabels(item.SubMenu);
            const auto action = ActionForCommand(item.ID);
            const auto encoding = EncodingMenu ? EncodingMenu->ByCommand(item.ID) : nullptr;
            if (!action && !encoding) continue;
            auto label = action ? LangStr(action->MenuLabel ? action->MenuLabel : action->Label) : encoding->Input.Name;
            const auto tab = label.find(L'\t');
            if (tab != std::wstring::npos) label.resize(tab);
            const auto shortcut = NamedActions.Shortcut(action ? action->Id : encoding->Id.c_str());
            if (!shortcut.empty()) label += L"\t" + shortcut;
            item.Mask = MENU_MASK_STRING;
            item.String = label.data();
            popup->SetItemInfo(index, TRUE, &item);
        }
    }
    catch (...) {} // presentation retries on the next popup/binding generation
}

void CViewerWindow::TrackActionContextMenu(const POINT& point)
{
    if (!NamedActions.Connected() || NamedPopupActive || NamedMenuActive || NamedExecuting) return;
    SallyActionOriginV1 origin{};
    if (!NamedActions.Capture(SALLY_ACTION_SOURCE_MENU, origin)) return;
    unsigned command = 0;
    {
        struct PopupScope
        {
            CViewerWindow& Viewer;
            CGUIMenuPopupAbstract* Popup = nullptr;
            explicit PopupScope(CViewerWindow& viewer) : Viewer(viewer) { Viewer.NamedPopupActive = true; }
            ~PopupScope()
            {
                if (Popup) SalamanderGUI->DestroyMenuPopup(Popup);
                Viewer.NamedPopupActive = false;
            }
        } scope(*this);
        scope.Popup = SalamanderGUI->CreateMenuPopup();
        if (!scope.Popup) return;
        UpdateEnablers();
        scope.Popup->LoadFromTemplate(HLanguage, PopupMenuTemplate, Enablers, HGrayToolBarImageList, HHotToolBarImageList);
        scope.Popup->SetStyle(MENU_POPUP_UPDATESTATES);
        RefreshActionLabels(scope.Popup);
        command = scope.Popup->Track(MENU_TRACK_RIGHTBUTTON | MENU_TRACK_RETURNCMD, point.x, point.y, HWindow, nullptr);
    }
    if (const auto action = ActionForCommand(command))
        NamedActions.Invoke(action->Id, origin);
}

namespace
{
sally::plugin_actions::DynamicActionPublisher EncodingPublisher;
}
bool CViewerWindow::SynchronizeEncodingActions(bool retry) noexcept
{
    const auto connection = sally::plugin_actions::GetConnection();
    if (!NamedActions.Ready() || !connection) { NamedEncodingReady = false; return false; }
    try
    {
        const auto snapshot = sally::dbviewer::ViewerEncodingCatalog().Read();
        std::vector<std::wstring> ids;
        for (const auto& action : snapshot->Actions) ids.push_back(action.Id);
        NamedEncodingReady = EncodingPublisher.Synchronize(connection->Host, connection->Connection, NamedActions.Token(),
            snapshot->Generation, L"viewer", ids, [&] {
                sally::dbviewer::EncodingDescriptors descriptors(snapshot, LangStr(IDS_ACTION_ENCODING_PREFIX));
                return connection->Host.ReplaceDynamicActions(connection->Connection, descriptors.Data(), descriptors.Count());
            }, retry);
    }
    catch (...) { NamedEncodingReady = false; }
    return NamedEncodingReady;
}
const sally::dbviewer::EncodingAction* CViewerWindow::EncodingForAdapter(std::uint64_t adapter) const
{
    return EncodingMenu ? EncodingMenu->ByAdapter(adapter) : nullptr;
}
bool CViewerWindow::EncodingAvailable(const sally::dbviewer::EncodingAction& action)
{
    if (!NamedEncodingReady || !NamedActions.Ready() || !NamedContextValid || NamedReadFailed || !NamedState.Live() ||
        NamedExecuting || NamedPopupActive || NamedMenuActive || NamedComposing || GetCapture() ||
        !IsWindow(HWindow) || !IsWindowVisible(HWindow) || !IsWindowEnabled(HWindow) || Renderer.Database.GetIsUnicode()) return false;
    const auto current = sally::dbviewer::ViewerEncodingCatalog().Read();
    return current->ById(action.Id) != nullptr;
}
bool CViewerWindow::ApplyCodingCommand(unsigned command)
{
    if (!NamedActions.Connected()) return false;
    if (command == CM_CODING_FIRST) Renderer.ApplyConversion(nullptr, nullptr);
    else
    {
        const auto action = EncodingMenu ? EncodingMenu->ByCommand(command) : nullptr;
        if (!action) return true;
        const auto current = sally::dbviewer::ViewerEncodingCatalog().Read();
        if (current->ById(action->Id)) Renderer.ApplyConversion(action->Input.Name.c_str(), action->Input.Table.data());
    }
    return true;
}
