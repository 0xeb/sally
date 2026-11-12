// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "command_actions.h"
#include <cwchar>
#include <limits>
#include <atomic>

namespace sally::ftp_actions
{
namespace
{
constexpr UINT_PTR Subclass = 0x46545041;
constexpr UINT InitializeMessage = WM_APP + 0x3a;
std::atomic<UINT_PTR> NextInitializationCookie{1};
std::atomic<bool> FailedUiThreadRegistration{false};
plugin_actions::ViewerThreadLifetime& UiThreads() { static plugin_actions::ViewerThreadLifetime threads; return threads; }
constexpr wchar_t OwnerProperty[] = L"Sally.FTP.Actions.Owner";
bool PasswordControl(HWND window)
{
    wchar_t type[32]{};
    return window && GetClassNameW(window, type, std::size(type)) && !_wcsicmp(type, L"Edit") && (GetWindowLongPtrW(window, GWL_STYLE) & ES_PASSWORD);
}
bool SensitiveControl(HWND window)
{
    if (PasswordControl(window)) return true;
    const auto parent = GetParent(window);
    return GetDlgCtrlID(window) == IDC_FTPCOMMAND || (parent && GetDlgCtrlID(parent) == IDC_FTPCOMMAND);
}
struct ContextRow { unsigned Resource; const wchar_t* Context; const wchar_t* PaletteId; };
constexpr ContextRow Contexts[] = {
#define FTP_CONTEXT(resource, context, label) {resource, context, context L".palette"},
#define FTP_ACTION(resource, context, command, id, label)
#include "command_actions.inc"
#undef FTP_ACTION
#undef FTP_CONTEXT
};
struct ActionRow { unsigned Resource; const wchar_t* Context; unsigned Command; const wchar_t* Id; };
constexpr ActionRow Actions[] = {
#define FTP_CONTEXT(resource, context, label)
#define FTP_ACTION(resource, context, command, id, label) {resource, context, command, id},
#include "command_actions.inc"
#undef FTP_ACTION
#undef FTP_CONTEXT
};
const ContextRow* Context(unsigned resource)
{
    for (const auto& row : Contexts) if (row.Resource == resource) return &row;
    return nullptr;
}
const wchar_t* Canonical(const wchar_t* context)
{
    if (!context) return nullptr;
    if (!std::wcscmp(context, L"connection.bookmarks")) return L"connection";
    if (!std::wcscmp(context, L"configuration.servers.list")) return L"configuration.servers";
    if (!std::wcscmp(context, L"server-type.columns")) return L"server-type";
    return context;
}
unsigned ScriptControl(unsigned resource, unsigned command)
{
    const auto context = Context(resource); if (!context) return 0;
    for (const auto& row : Actions)
        if (row.Resource == resource && row.Command == command)
        {
            if (!std::wcsncmp(row.Id, L"server-type.insert-condition.", std::size(L"server-type.insert-condition.") - 1)) return IDE_AUTODETECTCOND;
            if (!std::wcsncmp(row.Id, L"server-type.insert-rule.", std::size(L"server-type.insert-rule.") - 1)) return IDE_PARSINGRULES;
            if (!std::wcsncmp(row.Id, L"proxy.insert-script.", std::size(L"proxy.insert-script.") - 1)) return IDE_PRXSRV_SCRIPT;
        }
    return 0;
}
}
plugin_actions::ActionCallGate& Calls() { static plugin_actions::ActionCallGate gate; return gate; }
bool RegisterUiThread() noexcept
{
    if (UiThreads().TrackCurrentThread()) return true;
    FailedUiThreadRegistration = true;
    plugin_actions::ViewerThreadLifetime::RetainModuleUntilExit();
    return false;
}
bool UiThreadsDrained(DWORD timeout) noexcept
{
    try { return !FailedUiThreadRegistration && UiThreads().WaitForExit(timeout); }
    catch (...) { return false; }
}
namespace
{
constexpr unsigned FirstTargetPath = 910000, LastTargetPath = 919999;
unsigned NextTargetPath = FirstTargetPath;
int ConnectingPanel = 0;
struct TargetPathRequest
{
    plugin_actions::MainPanelOrigin Destination;
    std::wstring Path;
    std::uint64_t Expires = GetTickCount64() + 600000;
    static SallyActionStatusV1 SALLY_ACTION_CALL Run(void* value, std::uint32_t panel) noexcept
    {
        try
        {
            auto& request = *static_cast<TargetPathRequest*>(value);
            return SalamanderGeneral->ChangePanelPath(static_cast<int>(panel), request.Path.c_str()) ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
        }
        catch (...) { return SALLY_ACTION_INTERNAL_ERROR; }
    }
};
std::unique_ptr<TargetPathRequest> StagedTargetPath;
std::map<unsigned, std::unique_ptr<TargetPathRequest>> PendingTargetPaths;
}
ConnectionPanelScope::ConnectionPanelScope(int panel) : Previous(ConnectingPanel)
{
    if (panel == PANEL_SOURCE) panel = SalamanderGeneral->GetSourcePanel();
    else if (panel == PANEL_TARGET) panel = SalamanderGeneral->GetSourcePanel() == PANEL_LEFT ? PANEL_RIGHT : PANEL_LEFT;
    ConnectingPanel = panel;
}
ConnectionPanelScope::~ConnectionPanelScope() { ConnectingPanel = Previous; }
void ReapTargetPanelPaths(std::uint64_t now)
{
    for (auto row = PendingTargetPaths.begin(); row != PendingTargetPaths.end();)
        if (row->second->Expires <= now) row = PendingTargetPaths.erase(row); else ++row;
}
void CaptureTargetPanelPath()
{
    StagedTargetPath.reset();
    plugin_actions::ActionCallGate::Lease admission(Calls());
    if (!admission) { TargetPanelPath.clear(); return; }
    if (TargetPanelPath.empty()) return;
    auto request = std::make_unique<TargetPathRequest>();
    request->Destination.Capture(ConnectingPanel == PANEL_LEFT ? SALLY_ACTION_MAIN_PANEL_RIGHT :
        ConnectingPanel == PANEL_RIGHT ? SALLY_ACTION_MAIN_PANEL_LEFT : SALLY_ACTION_MAIN_PANEL_TARGET);
    StagedTargetPath = std::move(request);
}
void PostTargetPanelPath()
{
    ReapTargetPanelPaths(GetTickCount64());
    auto request = std::move(StagedTargetPath);
    if (!request || !request->Destination.Guarded())
    {
        plugin_actions::ActionCallGate::Lease admission(Calls());
        const auto connection = plugin_actions::GetConnection();
        if (!admission || (!request && connection && connection->Host.CaptureMainPanelOrigin && connection->Host.InvokeMainPanelOrigin))
        {
            TargetPanelPath.clear(); return;
        }
        TargetPanelPathPanel = SalamanderGeneral->GetSourcePanel() == PANEL_RIGHT ? PANEL_LEFT : PANEL_RIGHT;
        SalamanderGeneral->PostMenuExtCommand(FTPCMD_CHANGETGTPANELPATH, TRUE);
        return;
    }
    request->Path.swap(TargetPanelPath);
    if (!request->Destination.Captured() || request->Expires <= GetTickCount64() || NextTargetPath > LastTargetPath || PendingTargetPaths.size() >= 64) return;
    const auto command = NextTargetPath++;
    PendingTargetPaths.emplace(command, std::move(request));
    SalamanderGeneral->PostMenuExtCommand(static_cast<int>(command), TRUE);
}
bool DeliverTargetPanelPath(unsigned command)
{
    if (command < FirstTargetPath || command > LastTargetPath) return false;
    ReapTargetPanelPaths(GetTickCount64());
    const auto found = PendingTargetPaths.find(command);
    if (found == PendingTargetPaths.end()) return true;
    auto request = std::move(found->second); PendingTargetPaths.erase(found);
    request->Destination.Invoke(TargetPathRequest::Run, request.get());
    return true;
}
void ClearFilesystemCommands() noexcept;
void ClearTargetPanelPaths() noexcept
{
    StagedTargetPath.reset(); PendingTargetPaths.clear(); ClearFilesystemCommands();
}

struct FilesystemMenu::Frame
{
    CPluginFSInterface* Filesystem;
    int Panel;
    unsigned Command = 0;
    std::function<bool()> Current;
    plugin_actions::MainPanelOrigin Destination;
    std::uint64_t Expires = GetTickCount64() + 600000;
    std::shared_ptr<const plugin_actions::ActionConnection> MenuConnection;
    std::uint64_t MenuTicket = 0;
    bool NamedRequired = false;
    ~Frame()
    {
        if (MenuTicket) MenuConnection->Host.InvokeMainMenuOrigin(MenuConnection->Connection, MenuTicket, 0);
    }
    static unsigned NamedCommand(unsigned command)
    {
        switch (command)
        {
#define FTP_FILESYSTEM_ACTION(native, menu, id, label) case native: return menu;
#include "filesystem_actions.inc"
#undef FTP_FILESYSTEM_ACTION
        default: return 0;
        }
    }
    static const wchar_t* LocalId(unsigned command)
    {
        switch (command)
        {
#define FTP_FILESYSTEM_ACTION(native, menu, id, label) case native: return id;
#include "filesystem_actions.inc"
#undef FTP_FILESYSTEM_ACTION
        default: return nullptr;
        }
    }
    static SallyActionStatusV1 SALLY_ACTION_CALL Query(void* value, std::uint32_t panel) noexcept
    {
        try
        {
            auto& request = *static_cast<Frame*>(value);
            if (request.Current && !request.Current()) return SALLY_ACTION_STALE_ORIGIN;
            auto* fs = request.Filesystem;
            if (request.Command == CM_CONNECTSRV || request.Command == CM_ORGBOOKMARKS || request.Command == CM_SHOWLOGS) return SALLY_ACTION_OK;
            if (!fs) return SALLY_ACTION_UNAVAILABLE;
            int attachedPanel = -1;
            const bool attached = SalamanderGeneral->GetPanelWithPluginFS(fs, attachedPanel) != FALSE;
            switch (request.Command)
            {
            case CM_OPENDETACHED: return !attached ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
            case CM_DISCONNECTSRV: return !attached || attachedPanel == static_cast<int>(panel) ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
            case CM_ADDBOOKMARK: return fs->GetControlConnection() ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
            case CM_SHOWLOG: return fs->GetLogUID() != -1 && Logs.HasLogWithUID(fs->GetLogUID()) ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
            case CM_SHOWCERT: return attached && attachedPanel == static_cast<int>(panel) && fs->IsFTPS() ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
            default: return attached && attachedPanel == static_cast<int>(panel) && fs->GetControlConnection() ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
            }
        }
        catch (...) { return SALLY_ACTION_INTERNAL_ERROR; }
    }

    static SallyActionStatusV1 SALLY_ACTION_CALL Run(void* value, std::uint32_t panel) noexcept
    {
        try
        {
            auto& request = *static_cast<Frame*>(value);
            if (request.Current && !request.Current()) return SALLY_ACTION_STALE_ORIGIN;
            if (const auto named = NamedCommand(request.Command); named && request.NamedRequired)
            {
                const auto ticket = request.MenuTicket; request.MenuTicket = 0;
                if (!ticket) return SALLY_ACTION_STALE_ORIGIN;
                return request.MenuConnection->Host.InvokeMainMenuOrigin(request.MenuConnection->Connection, ticket, named);
            }
            auto* fs = request.Filesystem;
            const auto parent = SalamanderGeneral->GetMsgBoxParent();
            switch (request.Command)
            {
            case CM_CONNECTSRV: ConnectFTPServer(parent, static_cast<int>(panel)); break;
            case CM_ORGBOOKMARKS: OrganizeBookmarks(parent); break;
            case CM_SHOWLOGS:
            {
                auto* source = static_cast<CPluginFSInterface*>(SalamanderGeneral->GetPanelPluginFS(static_cast<int>(panel)));
                const auto uid = source ? source->GetLogUID() : -1;
                Logs.ActivateLogsDlg(uid != -1 && Logs.HasLogWithUID(uid) ? uid : -1);
                break;
            }
            case CM_OPENDETACHED:
                if (!fs) return SALLY_ACTION_UNAVAILABLE;
                SalamanderGeneral->ChangePanelPathToDetachedFS(static_cast<int>(panel), fs, NULL); break;
            case CM_DISCONNECTSRV:
            {
                if (!fs) return SALLY_ACTION_UNAVAILABLE;
                int attachedPanel = -1;
                if (SalamanderGeneral->GetPanelWithPluginFS(fs, attachedPanel))
                {
                    if (attachedPanel != static_cast<int>(panel)) return SALLY_ACTION_STALE_ORIGIN;
                    struct RestoreDisconnectFlag
                    {
                        BOOL Previous = Config.DisconnectCommandUsed;
                        ~RestoreDisconnectFlag() { Config.DisconnectCommandUsed = Previous; }
                    } restore;
                    Config.DisconnectCommandUsed = TRUE;
                    SalamanderGeneral->DisconnectFSFromPanel(parent, attachedPanel);
                }
                else SalamanderGeneral->CloseDetachedFS(parent, fs);
                break;
            }
            default:
            {
                if (!fs) return SALLY_ACTION_UNAVAILABLE;
                CPluginFSInterface::CommandLease lease(*fs);
                switch (request.Command)
                {
                case CM_REFRESHPATH: SalamanderGeneral->PostRefreshPanelFS(fs, FALSE); break;
                case CM_ADDBOOKMARK: fs->AddBookmark(parent); break;
                case CM_SENDFTPCOMMAND: fs->SendUserFTPCommand(parent); break;
                case CM_SHOWRAWLISTING: fs->ShowRawListing(parent); break;
                case CM_LISTHIDDENFILES:
                    if (fs->ToggleListHiddenFiles(parent)) SalamanderGeneral->PostRefreshPanelFS(fs, FALSE);
                    break;
                case CM_SHOWLOG:
                {
                    const auto uid = fs->GetLogUID();
                    if (uid == -1 || !Logs.HasLogWithUID(uid))
                        SalamanderGeneral->ShowMessageBox(LangStr(Config.EnableLogging ? IDS_FSLOGUNAVAILABLE : IDS_FSHAVENOLOG).c_str(), LangStr(IDS_FTPERRORTITLE).c_str(), MSGBOX_ERROR);
                    else Logs.ActivateLogsDlg(uid);
                    break;
                }
                case CM_TRMODEAUTO: case CM_TRMODEASCII: case CM_TRMODEBINARY: fs->SetTransferModeByMenuCmd(request.Command); break;
                case CM_SHOWCERT: fs->ShowSecurityInfo(parent); break;
                default:
                    if (request.Command < 5000 || request.Command >= 5500 || SalamanderGeneral->GetSourcePanel() != static_cast<int>(panel)) return SALLY_ACTION_UNAVAILABLE;
                    SalamanderGeneral->PostSalamanderCommand(request.Command - 5000);
                    break;
                }
            }
            }
            return SALLY_ACTION_OK;
        }
        catch (...) { return SALLY_ACTION_INTERNAL_ERROR; }
    }
};
namespace
{
constexpr unsigned FirstFilesystemCommand = 920000, LastFilesystemCommand = 929999;
unsigned NextFilesystemCommand = FirstFilesystemCommand;
// Erased ownership keeps the private implementation out of the public helper.
std::map<unsigned, std::pair<std::uint64_t, std::function<void()>>> PendingFilesystemCommands;
}
void ReapFilesystemCommands(std::uint64_t now)
{
    for (auto row = PendingFilesystemCommands.begin(); row != PendingFilesystemCommands.end();)
        if (row->second.first <= now) row = PendingFilesystemCommands.erase(row);
        else ++row;
}
FilesystemMenu::FilesystemMenu(CPluginFSInterface* fs, int panel)
{
    plugin_actions::ActionCallGate::Lease admission(Calls());
    if (!admission) return;
    auto frame = std::make_shared<Frame>(); frame->Filesystem = fs;
    if (panel == PANEL_SOURCE) panel = SalamanderGeneral->GetSourcePanel();
    else if (panel == PANEL_TARGET) panel = SalamanderGeneral->GetSourcePanel() == PANEL_LEFT ? PANEL_RIGHT : PANEL_LEFT;
    frame->Panel = panel;
    if (fs) frame->Current = fs->CaptureCommandOrigin();
    // Source-panel commands use the very same named identities/availability as
    // the plugin menu, keys and main palette. Detached/inactive targets retain
    // their explicit native adapter, guarded by the exact panel and session.
    int attachedPanel = -1;
    const auto connection = plugin_actions::GetConnection();
    if ((!connection || !connection->Host.InvokeMainPanelCommand) && panel == SalamanderGeneral->GetSourcePanel() &&
        (!fs || (SalamanderGeneral->GetPanelWithPluginFS(fs, attachedPanel) && attachedPanel == panel)))
    {
        frame->MenuConnection = plugin_actions::GetConnection();
        frame->NamedRequired = frame->MenuConnection && frame->MenuConnection->Host.CaptureMainMenuOrigin && frame->MenuConnection->Host.InvokeMainMenuOrigin;
        if (frame->NamedRequired && frame->MenuConnection->Host.CaptureMainMenuOrigin(frame->MenuConnection->Connection, &frame->MenuTicket) != SALLY_ACTION_OK) return;
    }
    frame->Destination.Capture(panel == PANEL_LEFT ? SALLY_ACTION_MAIN_PANEL_LEFT : SALLY_ACTION_MAIN_PANEL_RIGHT);
    if (frame->Destination.Captured()) State = std::move(frame);
}
void FilesystemMenu::Labels(HMENU menu) const
{
    const auto connection = plugin_actions::GetConnection();
    if (!connection || !connection->Host.FormatShortcut || !menu) return;
    for (int index = 0; index < GetMenuItemCount(menu); ++index)
    {
        const auto child = GetSubMenu(menu, index);
        if (child) Labels(child);
        const auto local = Frame::LocalId(GetMenuItemID(menu, index));
        if (!local) continue;
        std::uint32_t required = 0; std::uint64_t generation = 0;
        auto status = connection->Host.FormatShortcut(connection->Connection, plugin_actions::Text(local), plugin_actions::Text(L"main.panel"), nullptr, 0, &required, &generation);
        std::wstring shortcut(required, L'\0');
        if (status == SALLY_ACTION_BUFFER_TOO_SMALL && required)
        {
            const auto originalGeneration = generation;
            status = connection->Host.FormatShortcut(connection->Connection, plugin_actions::Text(local), plugin_actions::Text(L"main.panel"),
                reinterpret_cast<std::uint16_t*>(shortcut.data()), required, &required, &generation);
            if (generation != originalGeneration) continue;
        }
        if (status != SALLY_ACTION_OK) continue; // older hosts retain their labels
        const auto length = GetMenuStringW(menu, index, nullptr, 0, MF_BYPOSITION);
        if (!length) continue;
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        const auto copied = GetMenuStringW(menu, index, text.data(), static_cast<int>(text.size()), MF_BYPOSITION);
        if (copied <= 0) continue;
        text.resize(copied); text.resize(text.find(L'\t') == std::wstring::npos ? text.size() : text.find(L'\t'));
        if (!shortcut.empty()) text += L"\t" + shortcut;
        MENUITEMINFOW item{sizeof(item)}; item.fMask = MIIM_STRING; item.dwTypeData = text.data();
        SetMenuItemInfoW(menu, index, TRUE, &item);
    }
}
bool FilesystemMenu::ApplyTransferMode(unsigned command)
{
    // Preserve the outer Drive menu while dispatching the selected native radio
    // command. The host permits only that exact captured menu/cookie to remain.
    const auto frame = std::move(State);
    plugin_actions::ActionCallGate::Lease admission(Calls());
    if (!admission || !frame || !frame->Filesystem || !frame->Current || !frame->Current() ||
        (command != CM_TRMODEAUTO && command != CM_TRMODEASCII && command != CM_TRMODEBINARY)) return false;
    frame->Command = command;
    if (frame->Destination.SupportsCommands())
    {
        const SallyActionMainPanelCommandV1 request{sizeof(request), SALLY_ACTIONS_ABI_V1, Frame::NamedCommand(command),
            SALLY_ACTION_PANEL_COMMAND_MENU_SELECTION, Frame::Query, Frame::Run, frame.get()};
        return frame->Destination.InvokeCommand(request);
    }
    frame->Filesystem->SetTransferModeByMenuCmd(command); // historical hosts
    return true;
}
int FilesystemMenu::Defer(unsigned command) try
{
    auto frame = std::move(State);
    plugin_actions::ActionCallGate::Lease admission(Calls());
    ReapFilesystemCommands(GetTickCount64());
    if (!frame || !admission || !command || (frame->Current && !frame->Current()) || frame->Expires <= GetTickCount64() ||
        NextFilesystemCommand > LastFilesystemCommand || PendingFilesystemCommands.size() >= 64) return 0;
    frame->Command = command;
    const auto ticket = NextFilesystemCommand++;
    PendingFilesystemCommands.emplace(ticket, std::make_pair(frame->Expires, [frame] {
        if (frame->Current && !frame->Current()) return;
        if (frame->Destination.SupportsCommands() && Frame::NamedCommand(frame->Command))
        {
            const SallyActionMainPanelCommandV1 command{sizeof(command), SALLY_ACTIONS_ABI_V1, Frame::NamedCommand(frame->Command), 0, Frame::Query, Frame::Run, frame.get()};
            frame->Destination.InvokeCommand(command);
        }
        else if (frame->Destination.Guarded()) frame->Destination.Invoke(Frame::Run, frame.get());
        else Frame::Run(frame.get(), frame->Panel); // older SDK109 hosts
    }));
    return static_cast<int>(ticket);
}
catch (...) { return 0; }
bool DeliverFilesystemCommand(unsigned command)
{
    if (command < FirstFilesystemCommand || command > LastFilesystemCommand) return false;
    ReapFilesystemCommands(GetTickCount64());
    const auto found = PendingFilesystemCommands.find(command);
    if (found == PendingFilesystemCommands.end()) return true;
    auto run = std::move(found->second.second); PendingFilesystemCommands.erase(found);
    plugin_actions::ActionCallGate::Lease admission(Calls());
    if (admission) run();
    return true;
}
void ClearFilesystemCommands() noexcept
{
    PendingFilesystemCommands.clear();
}

std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t* context, unsigned command)
{
    context = Canonical(context);
    if (!context) return {};
    if (command == Palette)
        for (const auto& row : Contexts) if (!std::wcscmp(context, row.Context))
            return plugin_actions::DialogActionIdentity{row.PaletteId, SALLY_ACTION_ADAPTER_PALETTE, Palette};
    for (const auto& row : Actions) if (command == row.Command && !std::wcscmp(context, row.Context))
        return plugin_actions::DialogActionIdentity{row.Id, command, command};
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    return Lookup(context, adapter == SALLY_ACTION_ADAPTER_PALETTE ? Palette : adapter <= UINT_MAX ? static_cast<unsigned>(adapter) : 0);
}

struct DialogActions::Frame
{
    plugin_actions::ActionCallGate::Lease Admission{Calls()};
    std::shared_ptr<plugin_actions::DialogActionWindow> Commands;
    std::function<bool(unsigned)> Policy;
    std::function<unsigned()> MenuResource;
    plugin_actions::DialogActionWindow::Snapshot Snapshot;
    SallyActionOriginV1 NativeMenuOrigin{};
    bool NativeMenuCaptured = false, NativeMenuPending = false, NativeMenuLoop = false, NativeMenuConsumed = false;
    HWND Window = nullptr;
    unsigned Resource = 0, Forwarded = 0, PasswordWrites = 0;
    plugin_actions::ActionState::Fields LastObservation;
    bool Observing = false;
    std::uint64_t Revision = 1;
    UINT_PTR InitializationCookie = 0;
    bool BridgeRequired = false, Alive = true, Page = false, PageActive = false, Executing = false, MenuActive = false, TrackingComplete = true;
    void Change() { if (Revision != UINT64_MAX) ++Revision; }
    plugin_actions::ActionState::Fields Read() const
    {
        if (Snapshot) return Snapshot();
        plugin_actions::ActionState::Fields fields{{0, Revision, {}}};
        if (Resource == IDD_LOGSDLG)
            for (const auto uid : Logs.GetActionLogUIDs()) fields.push_back({IDC_LISTOFLOGS, static_cast<std::uint64_t>(uid), {}});
        // Observe target identities and owned UI values. Password edits are
        // revision-tracked but their contents are never copied into snapshots.
        for (HWND child = GetWindow(Window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        {
            const auto id = static_cast<unsigned>(GetDlgCtrlID(child));
            if (Resource == IDD_LOGSDLG && id == IDE_SERVERLOG) continue; // live content is not the selected log's identity
            wchar_t type[32]{}; GetClassNameW(child, type, 32);
            const auto style = GetWindowLongPtrW(child, GWL_STYLE);
            std::uint64_t state = (IsWindowEnabled(child) ? 1ull : 0ull) | (IsWindowVisible(child) ? 2ull : 0ull);
            std::wstring value;
            if (!_wcsicmp(type, L"Edit") && (id == IDE_PARSINGRULES || id == IDE_AUTODETECTCOND || id == IDE_PRXSRV_SCRIPT))
            {
                DWORD first = 0, last = 0;
                SendMessageW(child, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
                fields.push_back({id, (static_cast<std::uint64_t>(first) << 32) | last, {}});
            }
            if (!_wcsicmp(type, L"Button")) state |= static_cast<std::uint64_t>(SendMessageW(child, BM_GETCHECK, 0, 0)) << 8;
            if (!_wcsicmp(type, L"ListBox"))
            {
                fields.push_back({id, static_cast<std::uint64_t>(SendMessageW(child, LB_GETCOUNT, 0, 0)), {}});
                fields.push_back({id, static_cast<std::uint64_t>(SendMessageW(child, LB_GETCARETINDEX, 0, 0)), {}});
                state |= static_cast<std::uint64_t>(static_cast<std::uint32_t>(SendMessageW(child, LB_GETCURSEL, 0, 0))) << 16;
                const auto selected = SendMessageW(child, LB_GETCURSEL, 0, 0);
                if (selected != LB_ERR) fields.push_back({id, static_cast<std::uint64_t>(SendMessageW(child, LB_GETITEMDATA, selected, 0)), {}});
            }
            else if (!_wcsicmp(type, L"ComboBox"))
            {
                const auto selected = SendMessageW(child, CB_GETCURSEL, 0, 0);
                state |= static_cast<std::uint64_t>(static_cast<std::uint32_t>(selected)) << 16;
                if (selected != CB_ERR) fields.push_back({id, static_cast<std::uint64_t>(SendMessageW(child, CB_GETITEMDATA, selected, 0)), {}});
            }
            else if (!_wcsicmp(type, WC_LISTVIEWW))
            {
                fields.push_back({id, static_cast<std::uint64_t>(ListView_GetItemCount(child)), {}});
                fields.push_back({id, static_cast<std::uint64_t>(ListView_GetNextItem(child, -1, LVNI_FOCUSED) + 1), {}});
                for (int row = ListView_GetNextItem(child, -1, LVNI_SELECTED); row >= 0; row = ListView_GetNextItem(child, row, LVNI_SELECTED))
                {
                    LVITEMW item{}; item.mask = LVIF_PARAM; item.iItem = row;
                    if (!(style & LVS_OWNERDATA)) SendMessageW(child, LVM_GETITEMW, 0, reinterpret_cast<LPARAM>(&item));
                    fields.push_back({id, static_cast<std::uint64_t>(row + 1), std::to_wstring(item.lParam)});
                }
            }
            if (_wcsicmp(type, WC_LISTVIEWW) && _wcsicmp(type, L"ListBox") && !SensitiveControl(child))
                value = SPLGetWindowTextOwned(child);
            fields.push_back({id, state, std::move(value)});
        }
        return fields;
    }
    void Observe()
    {
        if (!Alive || Observing) return;
        struct Observation { bool& Active; ~Observation() { Active = false; } } observation{Observing};
        Observing = true;
        if (Read() != LastObservation)
        {
            Change();
            LastObservation = Read();
        }
        if (Commands) Commands->Observe();
    }
    void SelectContext()
    {
        if (!Commands || Executing || MenuActive) return;
        const auto row = Context(Resource); if (!row) return;
        const auto focus = GetFocus();
        const wchar_t* context = row->Context;
        if (Resource == IDD_CONNECT && focus == GetDlgItem(Window, IDL_BOOKMARKS)) context = L"connection.bookmarks";
        if (Resource == IDD_CFGSERVERTYPES && focus == GetDlgItem(Window, IDL_SUPPORTEDSERVERS)) context = L"configuration.servers.list";
        if (Resource == IDD_EDITSERVERTYPE && focus == GetDlgItem(Window, IDL_SRVTYPECOLUMNS)) context = L"server-type.columns";
        Commands->SetContext(context);
    }
    bool Available(unsigned command) const
    {
        plugin_actions::ActionCallGate::Lease admission(Calls());
        if (!admission || !Alive || !TrackingComplete || Revision == UINT64_MAX || Executing || PasswordWrites) return false;
        if (command == Palette) return true;
        if (Policy && !Policy(command)) return false;
        if (const auto script = ScriptControl(Resource, command))
        {
            const auto edit = GetDlgItem(Window, script);
            return edit && IsWindowEnabled(edit) && IsWindowVisible(edit) && !(GetWindowLongPtrW(edit, GWL_STYLE) & ES_READONLY);
        }
        if (const auto control = GetDlgItem(Window, command)) return IsWindowEnabled(control) && IsWindowVisible(control);
        if ((Resource == IDD_CFGDEFAULTS || Resource == IDD_CONNECTADVANCED) &&
            (command == CM_EDITPROXYSRV || command == CM_DELETEPROXYSRV || command == CM_MOVEUPPROXYSRV || command == CM_MOVEDOWNPROXYSRV))
        {
            const auto combo = GetDlgItem(Window, IDC_PROXYSERVER);
            const auto selected = SendMessageW(combo, CB_GETCURSEL, 0, 0), count = SendMessageW(combo, CB_GETCOUNT, 0, 0);
            const int fixed = Resource == IDD_CFGDEFAULTS ? 1 : 2;
            if (selected == CB_ERR || count == CB_ERR || selected < fixed || selected >= count) return false;
            if (command == CM_MOVEUPPROXYSRV) return selected > fixed;
            if (command == CM_MOVEDOWNPROXYSRV) return selected + 1 < count;
            return true;
        }
        if (Resource == IDD_CONNECT)
        {
            const auto list = GetDlgItem(Window, IDL_BOOKMARKS);
            const auto index = SendMessageW(list, LB_GETCURSEL, 0, 0), count = SendMessageW(list, LB_GETCOUNT, 0, 0);
            if (command == CM_MOVEUPBOOKMARK) return index > 1;
            if (command == CM_MOVEDOWNBOOKMARK) return index > 0 && index + 1 < count;
            if (command == CM_COPYSRVTO) return index != LB_ERR;
        }
        if (Resource == IDD_CFGSERVERTYPES)
        {
            if (command == CM_IMPORTSERVER) return true;
            return IsWindowEnabled(GetDlgItem(Window, IDB_EDITSERVER));
        }
        if (Resource == IDD_EDITSERVERTYPE)
            return IsWindowEnabled(GetDlgItem(Window, IDB_MOVECOLUMN));
        if (Resource == IDD_LOGSDLG)
        {
            const auto menu = GetMenu(Window);
            if (!menu) return false;
            SendMessageW(Window, WM_INITMENU, reinterpret_cast<WPARAM>(menu), 0);
            const auto flags = GetMenuState(menu, command, MF_BYCOMMAND);
            return flags != static_cast<UINT>(-1) && !(flags & (MF_DISABLED | MF_GRAYED));
        }
        if (MenuResource)
        {
            const auto resource = MenuResource();
            const auto menu = resource ? LoadMenuW(HLanguage, MAKEINTRESOURCEW(resource)) : nullptr;
            if (!menu) return false;
            const auto flags = GetMenuState(menu, command, MF_BYCOMMAND);
            DestroyMenu(menu);
            return flags != static_cast<UINT>(-1) && !(flags & (MF_DISABLED | MF_GRAYED));
        }
        return false;
    }
};
DialogActions::DialogActions() : State(std::make_shared<Frame>()) {}
DialogActions::~DialogActions() { Close(); }
bool DialogActions::Admitted() const { plugin_actions::ActionCallGate::Lease admission(Calls()); return State && State->Admission && admission; }
bool DialogActions::RequiresBridge(HWND window)
{
    if (plugin_actions::GetConnection()) return true;
    if (GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return false;
    const auto owner = reinterpret_cast<DialogActions*>(GetPropW(window, OwnerProperty));
    return owner && owner->State && owner->State->BridgeRequired;
}
bool DialogActions::Connected() const { return State && State->Commands && State->Commands->Connected(); }
void DialogActions::Close() noexcept
{
    const auto frame = State;
    if (!frame) return;
    frame->Alive = false;
    if (frame->Commands) frame->Commands->Close();
    if (frame->Window && GetPropW(frame->Window, OwnerProperty) == this)
    {
        RemovePropW(frame->Window, OwnerProperty);
        EnumChildWindows(frame->Window, DetachChild, 0);
        RemoveWindowSubclass(frame->Window, Input, Subclass);
    }
}
bool DialogActions::Attach(HWND window, unsigned resource, bool page)
{
    if (!Admitted() || !window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return false;
    if (!State->Alive)
    {
        auto replacement = std::make_shared<Frame>();
        if (!replacement->Admission) return false;
        State = std::move(replacement);
    }
    if (State->Window) return false;
    State->Window = window; State->Resource = resource; State->Page = page;
    if (!SetPropW(window, OwnerProperty, this)) return false;
    if (SetWindowSubclass(window, Input, Subclass, reinterpret_cast<DWORD_PTR>(this)))
    {
        // WinLib calls NotifDlgJustCreated from inside the initial WM_INITDIALOG.
        // A subclass installed there cannot observe that in-flight message.
        // Finish after native control controllers and transfers are installed.
        State->InitializationCookie = NextInitializationCookie.fetch_add(1);
        if (!State->InitializationCookie || State->InitializationCookie == UINTPTR_MAX ||
            !PostMessageW(window, InitializeMessage, State->InitializationCookie, 0)) State->TrackingComplete = false;
        return State->TrackingComplete;
    }
    RemovePropW(window, OwnerProperty);
    return false;
}
bool DialogActions::Initialize(const std::shared_ptr<Frame>& frame)
{
    const auto context = Context(frame->Resource);
    if (!frame->Alive || !context || !plugin_actions::GetConnection()) return true;
    frame->BridgeRequired = true;
    if (!frame->TrackingComplete) return false;
    auto commands = std::make_shared<plugin_actions::DialogActionWindow>();
    frame->Commands = commands;
    const std::weak_ptr<Frame> weak = frame;
    commands->TrackListSelectionWrites();
    commands->TrackEditSelectionWrites();
    const auto label = SPLLoadStrOwned(SalamanderGeneral, HLanguage, PaletteLabel);
    const bool initialized = commands->Initialize(plugin_actions::GetConnection(), frame->Window, context->Context, label.c_str(), Palette, Lookup, Adapter,
        [weak] { const auto live = weak.lock(); return live ? live->Read() : plugin_actions::ActionState::Fields{}; },
        [weak](unsigned command) { const auto live = weak.lock(); return live && live->Available(command); },
        [weak](unsigned command) {
            const auto live = weak.lock();
            if (!live || !live->Available(command)) return SALLY_ACTION_UNAVAILABLE;
            struct Invocation
            {
                std::shared_ptr<Frame> Owner;
                ~Invocation() { Owner->Forwarded = 0; Owner->Executing = false; }
            } invocation{live};
            live->Executing = true; live->Forwarded = command;
            if (const auto script = ScriptControl(live->Resource, command); script && script != IDE_AUTODETECTCOND)
                SendDlgItemMessageW(live->Window, script, InsertScriptMessage, command, 0);
            else
                SendMessageW(live->Window, WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(live->Window, command)));
            return SALLY_ACTION_OK;
        }, false, [weak](HWND input, unsigned key, bool, bool, bool alt) {
            const auto live = weak.lock(); if (!live) return false;
            const bool list = input == GetDlgItem(live->Window, IDL_BOOKMARKS) || input == GetDlgItem(live->Window, IDL_SUPPORTEDSERVERS) || input == GetDlgItem(live->Window, IDL_SRVTYPECOLUMNS);
            return list && (key == VK_INSERT || key == VK_DELETE || (key == VK_F2 && live->Resource != IDD_EDITSERVERTYPE) || (alt && (key == VK_UP || key == VK_DOWN)));
        }, true, true);
    commands->SetInputStarted([weak] { if (const auto live = weak.lock()) live->SelectContext(); });
    frame->SelectContext();
    frame->Observe();
    return initialized;
}
bool DialogActions::Route(unsigned command)
{
    const auto frame = State;
    if (!frame->Commands || !frame->Commands->Connected())
        return (frame->BridgeRequired || plugin_actions::GetConnection()) && Context(frame->Resource) && Lookup(Context(frame->Resource)->Context, command).has_value();
    if (frame->Forwarded == command) { frame->Forwarded = 0; return false; }
    const bool known = Lookup(Context(frame->Resource)->Context, command).has_value();
    if ((frame->NativeMenuLoop || frame->NativeMenuConsumed) && known) return true;
    if (frame->NativeMenuPending && known)
    {
        frame->NativeMenuPending = false; frame->NativeMenuConsumed = true; frame->MenuActive = false;
        frame->Commands->EndMenu();
        if (frame->NativeMenuCaptured) frame->Commands->Route(command, &frame->NativeMenuOrigin);
        frame->NativeMenuCaptured = false;
        return true;
    }
    if (frame->Executing || frame->MenuActive)
        return command == IDOK || command == IDCANCEL || command == IDHELP || Lookup(Context(frame->Resource)->Context, command).has_value();
    return frame->Commands->Route(command);
}
void DialogActions::SetMenuResource(std::function<unsigned()> resource) { State->MenuResource = std::move(resource); }
void DialogActions::SetSnapshot(plugin_actions::DialogActionWindow::Snapshot snapshot) { State->Snapshot = std::move(snapshot); }
void DialogActions::SetAvailability(std::function<bool(unsigned)> policy) { State->Policy = std::move(policy); }
DialogActions::Continuation DialogActions::ParentCheckpoint(HWND parent)
{
    if (GetWindowThreadProcessId(parent, nullptr) != GetCurrentThreadId()) return Continuation{};
    const auto owner = reinterpret_cast<DialogActions*>(GetPropW(parent, OwnerProperty));
    return owner ? owner->Checkpoint(false) : Continuation{};
}
DialogActions::Continuation DialogActions::Checkpoint(bool modal) const
{
    Continuation result;
    result.Owner = State;
    if (State && State->Alive)
    {
        State->Observe();
        result.Fields = State->Read(); result.Generation = State->Revision;
        if (modal) result.Commands = State->Commands;
        if (result.Commands) result.Ticket = result.Commands->BeginModal();
    }
    return result;
}
DialogActions::Continuation::Continuation(Continuation&& other) noexcept
    : Owner(std::move(other.Owner)), Generation(std::exchange(other.Generation, 0)),
      Fields(std::move(other.Fields)), Commands(std::move(other.Commands)), Ticket(std::exchange(other.Ticket, {})) {}
DialogActions::Continuation::~Continuation()
{
    if (Commands && Ticket) Commands->EndModal(*Ticket);
}
bool DialogActions::Continuation::Current() const noexcept
{
    plugin_actions::ActionCallGate::Lease admission(Calls());
    if (!admission) return false;
    try { return !Owner || (Owner->Alive && Generation && Owner->Revision == Generation && Owner->Read() == Fields); }
    catch (...) { return false; }
}
bool DialogActions::Continuation::Valid()
{
    const auto live = Owner;
    const auto ticket = Ticket; Ticket.reset();
    const bool current = live && Current();
    const bool modal = !Commands || (ticket && Commands->EndModal(*ticket));
    Generation = 0;
    return current && modal;
}
BOOL CALLBACK DialogActions::AttachChild(HWND child, LPARAM owner)
{
    auto& self = *reinterpret_cast<DialogActions*>(owner);
    if (!SetWindowSubclass(child, Input, Subclass, static_cast<DWORD_PTR>(owner))) self.State->TrackingComplete = false;
    return TRUE;
}
BOOL CALLBACK DialogActions::DetachChild(HWND child, LPARAM)
{
    RemoveWindowSubclass(child, Input, Subclass); return TRUE;
}
DialogActions::Menu::Menu(std::shared_ptr<Frame> owner) : Owner(std::move(owner))
{
    if (!Owner) return;
    plugin_actions::ActionCallGate::Lease admission(Calls());
    Required = Owner->BridgeRequired || plugin_actions::GetConnection() != nullptr || !admission;
    if (!admission) return;
    Commands = Owner->Commands;
    if (Owner->MenuActive) return;
    Entered = true;
    PriorExecuting = Owner->Executing;
    Owner->Executing = false;
    if (Commands && !Owner->MenuActive) Captured = Commands->CaptureMenu(Origin);
    Owner->MenuActive = true;
}
DialogActions::Menu::operator bool() const { return Owner && Owner->Alive && Entered; }
DialogActions::Menu::~Menu()
{
    if (Ended || !Owner || !Entered) return;
    if (Commands) Commands->EndMenu();
    Owner->MenuActive = false; Owner->Executing = PriorExecuting;
}
DialogActions::Menu DialogActions::BeginMenu(HWND window)
{
    if (GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return Menu({});
    const auto owner = reinterpret_cast<DialogActions*>(GetPropW(window, OwnerProperty));
    return Menu(owner ? owner->State : nullptr);
}
void DialogActions::Menu::Labels(HMENU menu) { FormatMenuLabels(Owner, menu); }
void DialogActions::FormatMenuLabels(const std::shared_ptr<Frame>& Owner, HMENU menu)
{
    const auto Commands = Owner ? Owner->Commands : nullptr;
    if (!Owner || (!Owner->BridgeRequired && (!Commands || !Commands->Connected()))) return;
    const auto context = Context(Owner->Resource); if (!context) return;
    for (int index = 0; index < GetMenuItemCount(menu); ++index)
    {
        MENUITEMINFOW item{}; item.cbSize = sizeof(item); item.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_STRING;
        if (!GetMenuItemInfoW(menu, index, TRUE, &item)) continue;
        if (item.hSubMenu) FormatMenuLabels(Owner, item.hSubMenu);
        if (!Lookup(context->Context, item.wID)) continue;
        std::wstring text(static_cast<std::size_t>(item.cch) + 1, L'\0');
        item.dwTypeData = text.data(); item.cch = static_cast<UINT>(text.size());
        if (!GetMenuItemInfoW(menu, index, TRUE, &item)) continue;
        text.resize(item.cch);
        if (Commands && Commands->Connected()) text = Commands->MenuLabel(item.wID, text.c_str());
        else
        {
            const auto tab = text.find(L'\t'); if (tab != std::wstring::npos) text.resize(tab);
            EnableMenuItem(menu, item.wID, MF_BYCOMMAND | MF_GRAYED);
        }
        item.fMask = MIIM_STRING; item.dwTypeData = text.data(); item.cch = static_cast<UINT>(text.size());
        SetMenuItemInfoW(menu, index, TRUE, &item);
    }
}
bool DialogActions::Menu::Finish(unsigned command)
{
    if (Ended || !Owner) return false;
    Ended = true;
    if (Entered && Commands) Commands->EndMenu();
    if (Entered) Owner->MenuActive = false;
    const auto context = Context(Owner->Resource);
    const bool known = context && Lookup(context->Context, command).has_value();
    if (Entered && Required && known && Owner->Alive && Captured && Commands) Commands->Route(command, &Origin);
    if (Entered) Owner->Executing = PriorExecuting;
    return Required && known;
}
LRESULT CALLBACK DialogActions::Input(HWND window, UINT message, WPARAM command, LPARAM parameter, UINT_PTR id, DWORD_PTR value)
{
    auto& owner = *reinterpret_cast<DialogActions*>(value);
    const auto frame = owner.State;
    try
    {
        if (!frame || !frame->Alive) return DefSubclassProc(window, message, command, parameter);
        if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN)
            frame->NativeMenuPending = frame->NativeMenuConsumed = false;
        if (frame->MenuActive && message == WM_CONTEXTMENU) return 0;
        if (message == WM_COMMAND && !frame->PasswordWrites &&
            (HIWORD(command) == EN_CHANGE || HIWORD(command) == CBN_EDITCHANGE) && SensitiveControl(reinterpret_cast<HWND>(parameter))) frame->Change();
        if (window != frame->Window)
        {
            const bool logBody = frame->Resource == IDD_LOGSDLG && GetDlgCtrlID(window) == IDE_SERVERLOG;
            const bool mutation = !logBody && (message == EM_SETSEL || message == WM_SETTEXT || message == LB_SETCURSEL || message == LB_SETCARETINDEX ||
                message == LB_SETITEMDATA || message == LB_ADDSTRING || message == LB_INSERTSTRING || message == LB_DELETESTRING || message == LB_RESETCONTENT ||
                message == CB_SETCURSEL || message == CB_ADDSTRING || message == CB_INSERTSTRING || message == CB_DELETESTRING ||
                message == CB_SETITEMDATA || message == CB_RESETCONTENT || message == LVM_SETITEMSTATE || message == LVM_INSERTITEMW || message == LVM_DELETEITEM ||
                message == LVM_DELETEALLITEMS || message == LVM_SETITEMW || message == LVM_SETITEMTEXTW);
            const bool passwordWrite = message == WM_SETTEXT && SensitiveControl(window);
            struct SecretWrite
            {
                std::shared_ptr<Frame> Owner;
                bool Active = false;
                std::wstring Previous;
                ~SecretWrite() { FTPSecureWipe(Previous); if (Active) --Owner->PasswordWrites; }
            } secret{frame};
            if (passwordWrite)
            {
                secret.Previous = SPLGetWindowTextOwned(window);
                const auto next = parameter ? reinterpret_cast<const wchar_t*>(parameter) : L"";
                if (secret.Previous != next) frame->Change();
                ++frame->PasswordWrites; secret.Active = true;
            }
            if (message == WM_NCDESTROY) RemoveWindowSubclass(window, Input, id);
            const auto result = DefSubclassProc(window, message, command, parameter);
            if (mutation && frame->Alive) frame->Observe();
            return result;
        }
        if (message == WM_PARENTNOTIFY && (LOWORD(command) == WM_CREATE || LOWORD(command) == WM_DESTROY)) frame->Change();
        if (frame->MenuActive && (message == WM_USER_BUTTONDROPDOWN || message == WM_CONTEXTMENU)) return 0;
        if (message == WM_CLOSE && (frame->Executing || (frame->Commands && frame->Commands->Interacting()))) return 0;
        if (message == WM_COMMAND)
        {
            if (owner.Route(LOWORD(command))) return TRUE;
        }
        if (frame->Resource == IDD_LOGSDLG && frame->Commands)
        {
            if (message == WM_INITMENU && reinterpret_cast<HMENU>(command) == GetSystemMenu(window, FALSE) && frame->NativeMenuLoop)
            {
                frame->Commands->EndMenu();
                frame->NativeMenuLoop = frame->NativeMenuPending = frame->NativeMenuCaptured = false;
                frame->MenuActive = false;
            }
            if (message == WM_ENTERMENULOOP && !command)
            {
                frame->NativeMenuPending = frame->NativeMenuConsumed = false;
                frame->NativeMenuCaptured = frame->Commands->CaptureMenu(frame->NativeMenuOrigin);
                // Keep the native opening guard and origin, but release the
                // shared popup guard: this may turn out to be a system menu,
                // whose own subclass must be able to capture its palette row.
                frame->Commands->EndMenu();
                frame->NativeMenuLoop = true; frame->MenuActive = true;
            }
            if (message == WM_EXITMENULOOP && frame->NativeMenuLoop)
            {
                frame->Commands->EndMenu();
                frame->NativeMenuLoop = false; frame->MenuActive = false;
                frame->NativeMenuPending = true;
            }
        }
        if (message == InitializeMessage)
        {
            if (command != frame->InitializationCookie) return 0;
            EnumChildWindows(window, AttachChild, static_cast<LPARAM>(value));
            if ((!frame->Page || frame->PageActive) && !frame->Commands) Initialize(frame);
            return 0;
        }
        if (message == WM_NOTIFY)
        {
            const auto notification = reinterpret_cast<NMHDR*>(parameter);
            if (frame->Page && notification && notification->code == PSN_KILLACTIVE)
            {
                if (frame->Executing || (frame->Commands && frame->Commands->Interacting())) { SetWindowLongPtrW(window, DWLP_MSGRESULT, TRUE); return TRUE; }
                const auto result = DefSubclassProc(window, message, command, parameter);
                if (frame->Alive && !GetWindowLongPtrW(window, DWLP_MSGRESULT)) { frame->PageActive = false; frame->Commands.reset(); }
                return result;
            }
        }
        if (message == WM_DESTROY)
        {
            frame->Alive = false;
            if (frame->Commands) frame->Commands->Close();
            EnumChildWindows(window, DetachChild, 0);
            if (GetPropW(window, OwnerProperty) == &owner) RemovePropW(window, OwnerProperty);
            RemoveWindowSubclass(window, Input, id);
        }
        const auto result = DefSubclassProc(window, message, command, parameter);
        if (!frame->Alive) return result;
        if (message == WM_COMMAND || message == WM_NOTIFY) frame->Observe();
        if (message == WM_INITMENU && frame->Resource == IDD_LOGSDLG) FormatMenuLabels(frame, GetMenu(window));
        const auto notification = message == WM_NOTIFY ? reinterpret_cast<NMHDR*>(parameter) : nullptr;
        if (frame->Page && notification && notification->code == PSN_SETACTIVE) frame->PageActive = true;
        if (message == WM_INITDIALOG || (frame->Page && frame->PageActive && !frame->Commands)) EnumChildWindows(window, AttachChild, static_cast<LPARAM>(value));
        if ((!frame->Page && message == WM_INITDIALOG) || (frame->Page && notification && notification->code == PSN_SETACTIVE && !frame->Commands))
            Initialize(frame);
        return result;
    }
    catch (...)
    {
        if (frame)
        {
            frame->TrackingComplete = false;
            if (frame->Commands) frame->Commands->Close();
        }
        if (message == WM_DESTROY || message == WM_NCDESTROY) return DefSubclassProc(window, message, command, parameter);
        return 0;
    }
}
}
#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
