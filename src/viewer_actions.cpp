// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "viewer.h"
#include "cfgdlg.h"
#include "mainwnd.h"
#include "command_actions_plugins.h"
#include "common/commands/CoreViewerCatalog.h"
#include "common/commands/CoreViewerEncodings.h"
#include "common/commands/ViewerEnumerationSources.h"
#include "codetbl.h"
#include "plugins/shared/actions/ActionEndpoint.h"
#include "plugins/shared/actions/DialogActionWindow.h"
#include "viewer_actions.h"
#include <limits>
#include <map>
#include <tuple>

namespace
{
constexpr UINT ViewerActionMessage = WM_APP + 0x1053;
constexpr wchar_t ViewerActionProperty[] = L"Sally.Viewer.Actions.V1";
std::atomic<std::uintptr_t> NextViewerCookie{1};
std::uintptr_t ViewerCookie()
{
    auto value = NextViewerCookie.load();
    while (value && value != (std::numeric_limits<std::uintptr_t>::max)())
        if (NextViewerCookie.compare_exchange_weak(value, value + 1)) return value;
    return 0;
}
}

// Owned by the viewer UI thread. The controller itself survives WM_DESTROY until
// its message loop unwinds; callback cells additionally clear their target before
// unregistering. All delayed work contains an opaque cookie and copied origin.
struct ViewerActionFrame : std::enable_shared_from_this<ViewerActionFrame>
{
    CViewerWindow* Owner;
    const HWND Window;
    const std::uintptr_t Cookie = ViewerCookie();
    std::shared_ptr<sally::commands::NativePluginActionService> Service;
    sally::plugin_actions::ActionEndpoint Endpoint;
    std::shared_ptr<const sally::plugin_actions::ActionConnection> Bridge;
    HMENU Menu = nullptr;
    std::uint64_t Revision = 1;
    unsigned Depth = 0;
    std::uint64_t AdmittedEnumeration = 0;
    unsigned Forward = 0;
    bool ClosePending = false;
    bool MenuActive = false;
    bool MenuCaptured = false;
    SallyActionOriginV1 MenuOrigin{};
    struct Request { std::wstring Action; SallyActionOriginV1 Origin; bool MenuChoice; };
    std::map<std::uintptr_t, Request> Requests;
    std::uintptr_t NextRequest = 1;
    using Snapshot = std::tuple<std::wstring, std::wstring, std::wstring, std::wstring,
        __int64, __int64, __int64, __int64, __int64, int, int, int, int, int, int, int, int, std::uint64_t>;
    Snapshot Last;
    std::uint64_t StateEpoch = 0;

    ViewerActionFrame(CViewerWindow& owner) : Owner(&owner), Window(owner.HWindow), Service(owner.ActionService) {}
    ~ViewerActionFrame() { Close(); }
    bool Alive() const { return Owner && IsWindow(Window) && GetPropW(Window, ViewerActionProperty) == this; }
    int EnumerationSource() const { return Owner ? Owner->EnumFileNamesSourceUID : -1; }
    void Close()
    {
        Owner = nullptr; Requests.clear(); MenuCaptured = false;
        Endpoint.Close();
        if (GetPropW(Window, ViewerActionProperty) == this) RemovePropW(Window, ViewerActionProperty);
        if (Menu) { if (GetMenu(Window) == Menu) SetMenu(Window, nullptr); DestroyMenu(Menu); Menu = nullptr; }
    }
    void Invalidate()
    {
        if (Revision != (std::numeric_limits<std::uint64_t>::max)()) ++Revision;
        else Close();
    }
    static SallyActionStatusV1 SALLY_ACTION_CALL Capture(void* target, SallyActionStateV1* state)
    {
        auto& frame = *static_cast<ViewerActionFrame*>(target);
        if (!frame.Alive()) return SALLY_ACTION_QUIESCING;
        auto& view = *frame.Owner;
        const auto enumeration = sally::commands::ViewerSources().Read(view.EnumFileNamesSourceUID);
        if (enumeration == UINT64_MAX) return SALLY_ACTION_UNAVAILABLE;
        Snapshot current{view.FileNameW, view.Caption, view.DefaultConvert, view.FindDialog.Text,
            view.FileSize, view.StartSelection, view.EndSelection, view.SeekY, view.OriginX,
            view.Type, view.CodeType, view.WrapText, view.DefViewMode, view.CodePageAutoSelect,
            view.WaitForViewerRefresh, view.EnumFileNamesSourceUID, view.EnumFileNamesLastFileIndex,
            enumeration};
        if (!frame.StateEpoch || current != frame.Last)
        {
            if (frame.StateEpoch == (std::numeric_limits<std::uint64_t>::max)()) return SALLY_ACTION_UNAVAILABLE;
            frame.Last = std::move(current); ++frame.StateEpoch;
        }
        state->Values[0] = frame.Revision;
        state->Values[1] = frame.StateEpoch;
        state->Values[2] = view.MouseDrag;
        state->Values[3] = static_cast<std::uint64_t>(view.TextEncoding);
        state->Values[4] = view.TextContentOffset;
        state->Values[5] = Configuration.AutoCopySelection;
        state->Values[6] = SalamanderBusy;
        state->Values[7] = IsZoomed(frame.Window);
        return SALLY_ACTION_OK;
    }
    const wchar_t* Action(unsigned command) const
    {
        if (const auto id = sally::commands::CoreViewerActionId(command)) return id;
        if (!Owner || !Owner->ViewerEncodings || command < CM_CODING_MIN || command > CM_CODING_MAX) return nullptr;
        const auto row = Owner->ViewerEncodings->Find(command - CM_CODING_MIN);
        return row ? row->Id.c_str() : nullptr;
    }
    bool EncodingAvailable(unsigned command, bool& checked) const
    {
        const auto row = Owner && Owner->ViewerEncodings ? Owner->ViewerEncodings->Find(command - CM_CODING_MIN) : nullptr;
        if (!row || !CodeTables.Valid(static_cast<int>(row->Input.Ordinal))) return false;
        checked = Owner->CodeType == row->Input.Ordinal;
        if (!row->Input.Ordinal) return true;
        std::wstring name;
        int code = static_cast<int>(row->Input.Ordinal);
        std::array<char, 256> bytes{};
        return CodeTables.GetCodeName(code, name) && name == row->Input.Name && CodeTables.GetCode(bytes.data(), code) &&
            code == row->Input.Ordinal && std::equal(row->Input.Table.begin(), row->Input.Table.end(), bytes.begin(),
                [](unsigned char a, char b) { return a == static_cast<unsigned char>(b); });
    }
    bool Available(unsigned command, bool& checked, bool menuPresentation = false)
    {
        checked = false;
        if (!Alive() || Owner->MouseDrag || (!menuPresentation &&
            (MenuActive || GetCapture() || !IsWindowEnabled(Window)))) return false;
        auto& view = *Owner;
        if (command == CM_EXIT || command == CM_COMMAND_PALETTE || command == CM_VIEWERHLP_INTRO ||
            command == CM_VIEWERHLP_KEYBOARD) return true;
        if (view.WaitForViewerRefresh) return false;
        if (command >= CM_CODING_MIN && command <= CM_CODING_MAX) return EncodingAvailable(command, checked);
        switch (command)
        {
        case CM_COPYTOCLIP: return !view.FileNameW.empty() && view.StartSelection != view.EndSelection;
        case CM_COPYTOFILE: case CM_GOTOOFFSET: case CM_SELECTALLTEXT:
        case CM_FINDSET: case CM_FINDNEXT: case CM_FINDPREV: case CM_REREADFILE:
            return !view.FileNameW.empty();
        case CM_WRAPED: checked = view.WrapText; return view.Type == vtText;
        case CM_TO_HEX: checked = view.Type == vtHex; return true;
        case CM_TO_TEXT: checked = view.Type == vtText; return true;
        case CM_VIEW_AUTOSEL: checked = view.DefViewMode == 0; return true;
        case CM_VIEW_FULLSCREEN: checked = IsZoomed(Window) != FALSE; return true;
        case CM_RECOGNIZE_CODEPAGE: checked = view.CodePageAutoSelect; return true;
        case CM_VIEWER_AUTOCOPY: checked = Configuration.AutoCopySelection; return true;
        case CM_VIEWER_CONFIG: return !SalamanderBusy;
        case CM_PREVFILE: case CM_NEXTFILE: case CM_PREVSELFILE: case CM_NEXTSELFILE:
        case CM_FIRSTFILE: case CM_LASTFILE:
        {
            const auto source = sally::commands::ViewerSources().Read(view.EnumFileNamesSourceUID);
            if (!source || source == UINT64_MAX) return false;
            int index = command == CM_FIRSTFILE || command == CM_LASTFILE ? -1 : view.EnumFileNamesLastFileIndex;
            const bool selected = command == CM_PREVSELFILE || command == CM_NEXTSELFILE;
            const bool previous = command == CM_PREVFILE || command == CM_PREVSELFILE || command == CM_LASTFILE;
            BOOL noMore = FALSE, busy = FALSE;
            std::wstring name;
            const BOOL found = previous ? GetPreviousFileNameForViewer(view.EnumFileNamesSourceUID, &index,
                view.FileNameW.c_str(), selected, TRUE, &name, &noMore, &busy, nullptr) :
                GetNextFileNameForViewer(view.EnumFileNamesSourceUID, &index, view.FileNameW.c_str(), selected,
                    TRUE, &name, &noMore, &busy, nullptr);
            if (!found || busy) return false;
            if (selected)
            {
                BOOL isSelected = FALSE;
                return IsFileNameForViewerSelected(view.EnumFileNamesSourceUID, index, name.c_str(), &isSelected, &busy) && isSelected && !busy;
            }
            return true;
        }
        }
        return sally::commands::CoreViewerActionId(command) != nullptr;
    }
    static SallyActionStatusV1 SALLY_ACTION_CALL Query(void* target, std::uint64_t adapter,
        const SallyActionOriginV1*, SallyActionQueryV1* query)
    {
        auto& frame = *static_cast<ViewerActionFrame*>(target);
        bool checked = false;
        const bool available = adapter <= UINT_MAX && frame.Available(static_cast<unsigned>(adapter), checked);
        query->Flags = (available ? SALLY_ACTION_AVAILABLE : 0) | (checked ? SALLY_ACTION_CHECKED : 0);
        const std::wstring reason = available ? std::wstring{} : LoadStrOwned(IDS_ACTION_UNAVAILABLE);
        query->ReasonLength = static_cast<std::uint32_t>(reason.size());
        if (reason.size() > query->ReasonCapacity) return SALLY_ACTION_BUFFER_TOO_SMALL;
        if (!reason.empty()) std::copy(reason.begin(), reason.end(), query->Reason);
        return SALLY_ACTION_OK;
    }
    static SallyActionStatusV1 SALLY_ACTION_CALL Execute(void* target, std::uint64_t adapter,
        const SallyActionOriginV1*)
    {
        const auto frame = static_cast<ViewerActionFrame*>(target)->shared_from_this();
        if (!frame->Alive() || frame->MenuActive || adapter > UINT_MAX) return SALLY_ACTION_QUIESCING;
        struct Invocation
        {
            std::shared_ptr<ViewerActionFrame> Frame;
            const std::uint64_t PreviousEnumeration;
            Invocation(std::shared_ptr<ViewerActionFrame> frame) : Frame(std::move(frame)), PreviousEnumeration(Frame->AdmittedEnumeration)
            {
                Frame->AdmittedEnumeration = std::get<std::tuple_size<Snapshot>::value - 1>(Frame->Last);
                ++Frame->Depth;
            }
            ~Invocation()
            {
                Frame->Forward = 0;
                Frame->AdmittedEnumeration = PreviousEnumeration;
                if (!--Frame->Depth && Frame->ClosePending && Frame->Alive())
                    PostMessageW(Frame->Window, ViewerActionMessage, Frame->Cookie, 0);
            }
        } invocation(frame);
        if (adapter == CM_EXIT) { frame->ClosePending = true; return SALLY_ACTION_OK; }
        frame->Forward = static_cast<unsigned>(adapter);
        SendMessageW(frame->Window, WM_COMMAND, static_cast<WPARAM>(adapter), 0);
        return SALLY_ACTION_OK;
    }
    void Queue(unsigned command, const SallyActionOriginV1& origin, bool menuChoice = false)
    {
        const auto action = Action(command);
        if (!Alive() || !action || Requests.size() >= 64 || !NextRequest || NextRequest == UINTPTR_MAX) return;
        const auto request = NextRequest++;
        Requests.emplace(request, Request{action, origin, menuChoice});
        if (!PostMessageW(Window, ViewerActionMessage, Cookie, request)) Requests.erase(request);
    }
    void NotifyMenu(HMENU menu)
    {
        MENUINFO info{sizeof(info)}; info.fMask = MIM_STYLE; info.dwStyle = MNS_NOTIFYBYPOS;
        SetMenuInfo(menu, &info);
        for (int index = 0; index < GetMenuItemCount(menu); ++index)
            if (auto child = GetSubMenu(menu, index)) NotifyMenu(child);
    }
    bool Initialize()
    {
        if (!Cookie || !SetPropW(Window, ViewerActionProperty, this)) return false;
        auto connection = std::make_shared<sally::plugin_actions::ActionConnection>();
        if (!Service->BuiltinConnection(L"core.viewer", connection->Host, connection->Connection) ||
            !Endpoint.Initialize(connection, Window, L"core.viewer", this, Capture, Query, Execute)) return false;
        Bridge = connection;
        Menu = LoadMenuW(HLanguage, MAKEINTRESOURCEW(IDM_VIEWERMENU));
        if (!Menu) return false;
        const auto coding = CreatePopupMenu();
        const auto label = LoadStrOwned(IDS_VIEWERCODINGMENU);
        if (!coding || !InsertMenuW(Menu, CODING_MENU_INDEX, MF_BYPOSITION | MF_POPUP | MF_STRING,
            reinterpret_cast<UINT_PTR>(coding), label.c_str()))
        { if (coding) DestroyMenu(coding); return false; }
        const auto file = GetSubMenu(Menu, VIEWER_FILE_MENU_INDEX);
        if (!AppendMenuW(file, MF_SEPARATOR, 0, nullptr) ||
            !AppendMenuW(file, MF_STRING, CM_COMMAND_PALETTE, LoadStrW(IDS_ACTION_PALETTE))) return false;
        NotifyMenu(Menu);
        if (!SetMenu(Window, Menu)) return false;
        return true;
    }
};

bool CViewerWindow::InitializeNamedActions()
{
    if (!ActionService) return true; // a viewer host without the main action service
    if (!ViewerEncodings) return false;
    auto frame = std::make_shared<ViewerActionFrame>(*this);
    if (!frame->Initialize()) return false;
    NamedActions = std::move(frame);
    return true;
}
void CViewerWindow::CloseNamedActions()
{
    if (NamedActions) { NamedActions->Close(); NamedActions.reset(); }
}
void CViewerWindow::InvalidateNamedActions()
{
    if (NamedActions) NamedActions->Invalidate();
}
bool CViewerWindow::TranslateNamedAction(const MSG& message)
{
    const auto frame = NamedActions;
    if (!frame) return TranslateAcceleratorW(HWindow, ViewerTable, const_cast<MSG*>(&message)) != 0;
    if (message.hwnd != HWindow || (message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN)) return false;
    if (message.wParam == VK_ESCAPE)
    {
        if (!MouseDrag && !GetCapture() && IsWindowEnabled(HWindow)) SendMessageW(HWindow, WM_CLOSE, 0, 0);
        return !MouseDrag;
    }
    // Scrolling, selection, system menus and composition keep native ownership.
    const bool navigation = message.wParam >= VK_PRIOR && message.wParam <= VK_DOWN;
    const bool protectedInput = navigation || MouseDrag || GetCapture() || message.wParam == VK_TAB ||
        message.wParam == VK_APPS || (message.wParam == VK_F4 && GetKeyState(VK_MENU) < 0) ||
        (message.wParam == VK_F10 && GetKeyState(VK_SHIFT) < 0);
    return frame->Endpoint.HandleKey(message.wParam, message.lParam, protectedInput,
        message.wParam == VK_PROCESSKEY || message.wParam == VK_PACKET);
}
bool CViewerWindow::RouteNamedAction(WPARAM command, LPARAM parameter)
{
    const auto frame = NamedActions;
    if (!frame) return false;
    if (frame->Forward == LOWORD(command) && !HIWORD(command) && !parameter)
    {
        frame->Forward = 0; frame->Invalidate(); return false;
    }
    // Ordinal encoding IDs may execute only through the copied identity queue
    // or the validated adapter forwarding branch above.
    if (LOWORD(command) >= CM_CODING_MIN && LOWORD(command) <= CM_CODING_MAX) return true;
    const auto id = frame->Action(LOWORD(command));
    if (!id) return false;
    if (!IsWindowEnabled(HWindow) || frame->MenuActive || parameter || HIWORD(command) > 1) return true;
    SallyActionOriginV1 origin{};
    if (frame->Endpoint.Capture(SALLY_ACTION_SOURCE_DIRECT, origin)) frame->Endpoint.Invoke(id, origin);
    return true;
}
void CViewerWindow::PostNamedAction(unsigned command)
{
    const auto frame = NamedActions;
    if (!frame || !frame->Action(command))
    { PostMessageW(HWindow, WM_COMMAND, command, 0); return; }
    SallyActionOriginV1 origin{};
    if (frame->Endpoint.Capture(SALLY_ACTION_SOURCE_DIRECT, origin)) frame->Queue(command, origin);
}
void CViewerWindow::PostNamedMenuAction(unsigned command)
{
    const auto frame = NamedActions;
    if (!frame) { PostNamedAction(command); return; }
    if (frame->MenuCaptured) frame->Queue(command, frame->MenuOrigin, true);
    frame->MenuCaptured = false;
}
std::function<bool()> CViewerWindow::NamedContinuation()
{
    if (!NamedActions) return [] { return true; };
    const std::weak_ptr<ViewerActionFrame> weak = NamedActions;
    const auto revision = NamedActions->Revision;
    const auto source = std::make_tuple(FileNameW, FileSize, StartSelection, EndSelection);
    return [weak, revision, source] {
        const auto frame = weak.lock();
        return frame && frame->Alive() && frame->Revision == revision &&
            source == std::make_tuple(frame->Owner->FileNameW, frame->Owner->FileSize,
                frame->Owner->StartSelection, frame->Owner->EndSelection);
    };
}
bool CViewerWindow::HandleNamedActionMessage(UINT message, WPARAM command, LPARAM parameter)
{
    const auto frame = NamedActions;
    if (!frame) return false;
    if (message == WM_CLOSE && (frame->Depth || frame->MenuActive)) { frame->ClosePending = true; return true; }
    if (message == ViewerActionMessage)
    {
        if (command != frame->Cookie || !frame->Alive()) return true;
        if (!parameter)
        {
            if (!frame->Depth && !frame->MenuActive && frame->ClosePending) { frame->ClosePending = false; DestroyWindow(HWindow); }
            return true;
        }
        const auto found = frame->Requests.find(static_cast<std::uintptr_t>(parameter));
        if (found == frame->Requests.end()) return true;
        if (frame->MenuActive && found->second.MenuChoice) return true; // WM_EXITMENULOOP reposts this owned choice
        auto request = std::move(found->second); frame->Requests.erase(found);
        if (!frame->MenuActive)
        {
            const auto status = frame->Endpoint.Invoke(request.Action.c_str(), request.Origin);
#ifdef _DEBUG
            OutputDebugStringW((L"Viewer action delivery " + request.Action + L" status=" + std::to_wstring(status) +
                L" revision=" + std::to_wstring(request.Origin.State.Values[0]) + L"/" + std::to_wstring(frame->Revision) +
                L" state=" + std::to_wstring(request.Origin.State.Values[1]) + L"/" + std::to_wstring(frame->StateEpoch) + L"\n").c_str());
#endif
        }
        return true;
    }
    if (message == WM_ENTERMENULOOP)
    {
        frame->MenuActive = true;
        frame->MenuCaptured = frame->Endpoint.Capture(SALLY_ACTION_SOURCE_MENU, frame->MenuOrigin);
    }
    if (message == WM_EXITMENULOOP)
    {
        frame->MenuActive = false;
        for (const auto& request : frame->Requests)
            if (request.second.MenuChoice) PostMessageW(HWindow, ViewerActionMessage, frame->Cookie, request.first);
        if (!frame->Depth && frame->ClosePending) PostMessageW(HWindow, ViewerActionMessage, frame->Cookie, 0);
    }
    if (message == WM_MENUCOMMAND)
    {
        const auto menu = reinterpret_cast<HMENU>(parameter);
        const auto item = static_cast<int>(command);
        if (frame->MenuCaptured && menu && item >= 0 && item < GetMenuItemCount(menu))
            frame->Queue(GetMenuItemID(menu, item), frame->MenuOrigin, true);
        frame->MenuCaptured = false;
        return true;
    }
    // Input mutations revoke even an ABA sequence before a queued menu action.
    if ((message == WM_KEYDOWN && command != VK_CONTROL && command != VK_SHIFT && command != VK_MENU && !frame->MenuActive) ||
        message == WM_LBUTTONDOWN || (message == WM_LBUTTONUP && MouseDrag) || (message == WM_MOUSEMOVE && MouseDrag) ||
        message == WM_MOUSEWHEEL || message == WM_HSCROLL || message == WM_VSCROLL || message == WM_DROPFILES)
    { frame->MenuCaptured = false; frame->Invalidate(); }
    return false;
}
void CViewerWindow::UpdateNamedActionMenu(HMENU menu)
{
    const auto frame = NamedActions;
    if (!frame || !menu) return;
    for (int index = 0; index < GetMenuItemCount(menu); ++index)
    {
        if (auto child = GetSubMenu(menu, index)) UpdateNamedActionMenu(child);
        const auto command = GetMenuItemID(menu, index);
        const auto id = frame->Action(command);
        if (!id) continue;
        const int length = GetMenuStringW(menu, index, nullptr, 0, MF_BYPOSITION);
        std::wstring text(length + 1, L'\0');
        GetMenuStringW(menu, index, text.data(), static_cast<int>(text.size()), MF_BYPOSITION);
        text.resize(length); text.resize(text.find(L'\t') == std::wstring::npos ? text.size() : text.find(L'\t'));
        const auto shortcuts = frame->Endpoint.Shortcut(id);
        if (!shortcuts.empty()) text += L'\t' + shortcuts;
        MENUITEMINFOW info{sizeof(info)}; info.fMask = MIIM_STRING; info.dwTypeData = text.data();
        SetMenuItemInfoW(menu, index, TRUE, &info);
        bool checked = false;
        EnableMenuItem(menu, index, MF_BYPOSITION | (frame->Available(command, checked, true) ? MF_ENABLED : MF_GRAYED));
        CheckMenuItem(menu, index, MF_BYPOSITION | (checked ? MF_CHECKED : MF_UNCHECKED));
    }
}


bool InitializeViewerDialogActions(HWND window, unsigned resource,
    std::shared_ptr<sally::plugin_actions::DialogActionWindow>& actions, unsigned& forward)
{
    using namespace sally::plugin_actions;
    const auto parent = GetParent(window);
    if (!parent || GetWindowThreadProcessId(parent, nullptr) != GetCurrentThreadId()) return true;
    const auto source = static_cast<ViewerActionFrame*>(GetPropW(parent, ViewerActionProperty));
    if (!source) return true;
    if (!source->Alive() || !source->Bridge) return false;
    const wchar_t* context = resource == IDD_FINDSET ? L"core.viewer.find" :
        resource == IDD_VIEWERGOTOOFFSET ? L"core.viewer.offset" : nullptr;
    if (!context) return false;
    const std::weak_ptr<ViewerActionFrame> weak = source->shared_from_this();
    const auto sourceRevision = source->Revision;
    const auto dialog = std::make_shared<DialogActionWindow>();
    const std::weak_ptr<DialogActionWindow> weakDialog = dialog;
    const auto controls = resource == IDD_FINDSET ? std::vector<unsigned>{IDC_FINDTEXT, IDC_SFORWARD, IDC_SBACKWARD,
        IDC_WHOLEWORDS, IDC_CASESENSITIVE, IDC_VIEWREGEXP, IDC_FINDHEX} : std::vector<unsigned>{IDE_VGTO_OFFSET, IDC_VGTO_HEX};
    const auto byCommand = [](const wchar_t* scope, unsigned command) -> std::optional<DialogActionIdentity> {
        const auto row = sally::commands::CoreViewerDialogCommand(scope, command);
        if (!row) return {};
        return DialogActionIdentity{row->Id, row->Command, row->Command};
    };
    const auto snapshot = [window, controls, weak] {
        ActionState::Fields fields;
        for (const auto id : controls)
        {
            auto field = DialogActionWindow::Controls(window, {id});
            fields.insert(fields.end(), std::make_move_iterator(field.begin()), std::make_move_iterator(field.end()));
        }
        const auto frame = weak.lock();
        fields.push_back({UINT_MAX, frame && frame->Alive() ? frame->Revision : UINT64_MAX, {}});
        return fields;
    };
    const auto available = [window, weak, sourceRevision](unsigned command) {
        const auto frame = weak.lock();
        return frame && frame->Alive() && frame->Revision == sourceRevision &&
            GetDlgItem(window, command) && IsWindowEnabled(GetDlgItem(window, command));
    };
    const auto execute = [window, weakDialog, &forward](unsigned command) {
        const auto owner = weakDialog.lock();
        if (!owner) return SALLY_ACTION_QUIESCING;
        SallyActionOriginV1 origin{};
        if (!owner->CopyInvocationOrigin(origin)) return SALLY_ACTION_STALE_ORIGIN;
        const auto control = GetDlgItem(window, command);
        if (!control || !IsWindowEnabled(control)) return SALLY_ACTION_UNAVAILABLE;
        forward = command;
        // Native auto-check/radio notifications already carry the changed state.
        // Keyboard/palette choices must drive the actual control once instead.
        if (origin.Source != SALLY_ACTION_SOURCE_DIRECT && command != IDOK && command != IDHELP)
            SendMessageW(control, BM_CLICK, 0, 0);
        else
            SendMessageW(window, WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(control));
        forward = 0;
        return SALLY_ACTION_OK;
    };
    if (!dialog->Initialize(source->Bridge, window, context, LoadStrW(IDS_ACTION_PALETTE), CM_COMMAND_PALETTE,
        byCommand, [byCommand](const wchar_t* scope, std::uint64_t adapter) {
            return adapter <= UINT_MAX ? byCommand(scope, static_cast<unsigned>(adapter)) : std::optional<DialogActionIdentity>{};
        }, snapshot, available, execute, false, {}, true, true)) return false;
    dialog->TrackEditSelectionWrites();
    actions = dialog;
    return true;
}


std::function<bool()> ViewerEnumerationContinuation(HWND window)
{
    const auto source = static_cast<ViewerActionFrame*>(GetPropW(window, ViewerActionProperty));
    if (!source) return [] { return true; }; // unchanged legacy path
    const std::weak_ptr<ViewerActionFrame> weak = source->shared_from_this();
    const auto epoch = source->AdmittedEnumeration;
    const int uid = source->EnumerationSource();
    return [weak, epoch, uid] {
        const auto frame = weak.lock();
        return epoch && epoch != UINT64_MAX && frame && frame->Alive() && frame->EnumerationSource() == uid &&
            sally::commands::ViewerSources().Read(uid) == epoch;
    };
}
