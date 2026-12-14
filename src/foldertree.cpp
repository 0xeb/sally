// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "cfgdlg.h"
#include "plugins.h"
#include "fileswnd.h"
#include "filesbox.h"
#include "mainwnd.h"
#include "stswnd.h"
#include "cache.h"
#include "pack.h"
#include "snooper.h"
#include "foldertree.h"
#include "tabwnd.h"
#include "common/PanelTabPairs.h"
#include "common/PanelTypingSearch.h"
#include "masks.h"
#include "panel_item_commands.h"
#include "common/commands/CompositionNativeInput.h"
#include "common/FolderTreeService.h"
#include "common/PanelReadCoordinator.h"
#include "common/TreeSelectionValidation.h"
#include "common/IPathService.h"
#include "common/IFileSystem.h"
#include "common/IChangeNotifier.h"
#include "common/commands/ViewerEnumerationSources.h"
#include "command_actions_native.h"
#include "ui/IPrompter.h"
#include "darkmode.h"
#include "sort.h"
#include "menu.h"
#include "icncache.h"
#include "shellib.h"
#include "common/clipboard/ShellSelectionDataObject.h"
#include <chrono>
#include <map>
#include <set>
#include <utility>
#include <mutex>
#include <atomic>

using namespace sally::tabs;
namespace tree = sally::tree;

UINT FolderTreeMessage()
{
    static const UINT value = RegisterWindowMessageW(L"Sally.FolderTree.Results.1");
    return value;
}

namespace
{
std::uint64_t Now()
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
bool SupportedTreeSort(int type) { return type == stName || type == stTime; }
tree::SortOrder TreeOrder(int type, bool reverse)
{
    return {type == stTime ? tree::SortKey::Modified : tree::SortKey::Name,
        type == stTime ? reverse != (Configuration.SortNewerOnTop != FALSE) : reverse};
}
struct BusyGuard
{
    bool& Flag;
    bool Previous;
    explicit BusyGuard(bool& flag) : Flag(flag), Previous(flag) { Flag = true; }
    ~BusyGuard() { Flag = Previous; }
};
template<class F> struct ScopeExit
{
    F Action;
    bool Active = true;
    ~ScopeExit() { if (Active) Action(); }
};
template<class F> ScopeExit(F) -> ScopeExit<F>;
void DropRuntime(CFilesWindow* panel, std::uint32_t id)
{
    const auto found = panel->TabRuntime.find(id);
    if (found == panel->TabRuntime.end()) return;
    if (found->second.History != panel->PathHistory) delete found->second.History;
    panel->TabRuntime.erase(found);
}
LRESULT CALLBACK TreeWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data)
{
    auto* panel = reinterpret_cast<CFilesWindow*>(data);
    if (message == WM_INITMENUPOPUP || message == WM_DRAWITEM || message == WM_MEASUREITEM || message == WM_MENUCHAR)
    {
        LRESULT result = 0;
        if (panel->HandleShellMenuMessage(message, wParam, lParam, &result)) return result;
    }
    if (sally::commands::ObserveCompositionInput(window, message, wParam))
        return 0;
    if (message == WM_IME_STARTCOMPOSITION || message == WM_IME_ENDCOMPOSITION || message == WM_INPUTLANGCHANGE)
        panel->QuickSearchAssembler.Reset();
    if (message == WM_SETFOCUS)
    {
        panel->OnSetFocus(TRUE);
        MainWindow->FocusPanel(panel);
    }
    else if (message == WM_KILLFOCUS)
    {
        if (MainWindow->FolderTrees) MainWindow->FolderTrees->UpdateTypingCaret(panel, true);
        // Button focus moves before BN_CLICKED opens the menu. Preserve the
        // cursor across that handoff just as when the palette takes focus.
        const auto target = reinterpret_cast<HWND>(wParam);
        const auto sortFocus = panel->TabStrip && GetParent(target) == panel->TabStrip->HWindow && GetDlgCtrlID(target) == IDC_TREE_SORT;
        const auto hold = sortFocus && MainWindow->NamedActions ? MainWindow->NamedActions->HoldPaletteFocus() : std::shared_ptr<void>{};
        panel->OnKillFocus(reinterpret_cast<HWND>(wParam));
    }
    else if (message == WM_CHAR)
    {
        LRESULT result = 0;
        panel->OnChar(wParam, lParam, &result);
        return 0;
    }
    else if (message == WM_SYSCHAR)
    {
        LRESULT result = 0;
        if (panel->OnSysChar(wParam, lParam, &result))
            return result;
    }
    else if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)
    {
        if (MainWindow->HasLockedUI())
            return 0;
        const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (wParam == VK_TAB && !control && !alt)
        {
            LRESULT result = 0;
            panel->OnSysKeyDown(message, wParam, lParam, &result);
            return result;
        }
        if (Configuration.QuickSearchEnterAlt && alt && !control && wParam > 31 && wParam < 256 &&
            (GetKeyState(VK_RMENU) & 0x8000) == 0)
        {
            BYTE keys[256]{};
            GetKeyboardState(keys);
            keys[VK_MENU] = keys[VK_LMENU] = keys[VK_RMENU] = 0;
            wchar_t text[8]{};
            const int count = ToUnicodeEx(static_cast<UINT>(wParam), static_cast<UINT>((lParam >> 16) & 255), keys, text, 8, 0, GetKeyboardLayout(0));
            if (count > 0)
            {
                LRESULT result = 0;
                for (int i = 0; i < count; ++i)
                    panel->OnChar(text[i], 0, &result);
                panel->SkipSysCharacter = TRUE;
                return 0;
            }
        }
        panel->SkipCharacter = FALSE;
        // Remapped/unbound migrated keys never reach the TreeView's native fallback.
        if (wParam == VK_RETURN || wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_APPS ||
            (control && !alt && wParam == VK_BACKSLASH))
            return 0;
    }
    else if ((message == WM_KEYUP || message == WM_SYSKEYUP) && wParam == VK_APPS)
    {
        // The named command owns Menu key handling, including explicit unbinding.
        return 0;
    }
    else if (message == WM_CONTEXTMENU && MainWindow->FolderTrees)
    {
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        const bool mouse = point.x != -1 || point.y != -1;
        if (!mouse)
        {
            RECT rect{};
            const auto item = TreeView_GetSelection(window);
            TreeView_GetItemRect(window, item, &rect, TRUE);
            point = {rect.left, rect.bottom}; ClientToScreen(window, &point);
        }
        MainWindow->FolderTrees->ContextMenu(panel, point, mouse);
        return 0;
    }
    const auto result = DefSubclassProc(window, message, wParam, lParam);
    if (MainWindow && MainWindow->FolderTrees &&
        (message == WM_SETFOCUS || message == WM_PAINT || message == WM_SIZE || message == WM_SETFONT ||
         message == WM_HSCROLL || message == WM_VSCROLL || message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL))
        MainWindow->FolderTrees->UpdateTypingCaret(panel);
    return result;
}
LRESULT CALLBACK SynchronizationErrorProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data)
{
    auto* panel = reinterpret_cast<CFilesWindow*>(data);
    if (message == WM_SETFOCUS && MainWindow)
    {
        panel->OnSetFocus(TRUE);
        MainWindow->FocusPanel(panel);
    }
    if (message == WM_COMMAND)
        return SendMessage(panel->HWindow, WM_COMMAND, wParam, lParam);
    if (message == WM_CONTEXTMENU) return 0;
    if (message == WM_KEYDOWN)
    {
        if (wParam == VK_ESCAPE)
            return SendMessage(panel->HWindow, WM_COMMAND, IDC_SYNC_ERROR_RETURN, 0);
        if (wParam == VK_RETURN && GetDlgCtrlID(window) != IDC_SYNC_ERROR_PANE)
        { SendMessage(window, BM_CLICK, 0, 0); return 0; }
        if (wParam == VK_TAB && !(GetKeyState(VK_CONTROL) & 0x8000))
        {
            const auto pane = GetDlgCtrlID(window) == IDC_SYNC_ERROR_PANE ? window : GetParent(window);
            const auto retry = GetDlgItem(pane, IDC_SYNC_ERROR_RETRY), back = GetDlgItem(pane, IDC_SYNC_ERROR_RETURN);
            SetFocus(window == back && IsWindowEnabled(retry) ? retry : back);
            return 0;
        }
    }
    if (message == WM_PAINT && GetDlgCtrlID(window) == IDC_SYNC_ERROR_PANE)
    {
        PAINTSTRUCT paint{}; const auto dc = BeginPaint(window, &paint);
        const auto brush = DarkMode_ShouldUseDark() ? DarkMode_GetDialogCtlColorBrush(WM_CTLCOLORSTATIC, dc, window) : GetSysColorBrush(COLOR_WINDOW);
        FillRect(dc, &paint.rcPaint, brush); EndPaint(window, &paint); return 0;
    }
    if (message == WM_CTLCOLORSTATIC || message == WM_ERASEBKGND)
    {
        const auto dc = reinterpret_cast<HDC>(wParam);
        const auto dark = DarkMode_ShouldUseDark();
        const auto brush = dark ? DarkMode_GetDialogCtlColorBrush(WM_CTLCOLORSTATIC, dc, window) : GetSysColorBrush(COLOR_WINDOW);
        SetTextColor(dc, dark ? RGB(235,235,235) : GetSysColor(COLOR_WINDOWTEXT));
        SetBkMode(dc, TRANSPARENT);
        if (message == WM_CTLCOLORSTATIC) return reinterpret_cast<LRESULT>(brush);
        RECT rect{}; GetClientRect(window, &rect); FillRect(dc, &rect, brush); return TRUE;
    }
    return DefSubclassProc(window, message, wParam, lParam);
}
const wchar_t* TreeDropDirectory(POINTL& point, void* data, DWORD* effect, BOOL, BOOL& file, DWORD, int& type, int source)
{
    file = FALSE; type = idtttWindows;
    auto* panel = static_cast<CFilesWindow*>(data);
    return MainWindow->FolderTrees ? MainWindow->FolderTrees->DropDirectory(panel, point, effect, source) : nullptr;
}
void TreeDropEnd(BOOL, BOOL, void* data, BOOL, BOOL, int)
{
    auto* panel = static_cast<CFilesWindow*>(data);
    if (MainWindow->FolderTrees)
        MainWindow->FolderTrees->EndDrop(panel);
}
// Protect incoming drags before the base calls any shell/data-object code. Its
// EnterLeaveDrop(FALSE) happens at Drop entry, so it cannot delimit this interval.
class TreeDropTarget final : public CImpDropTarget
{
    HWND PanelWindow;
    unsigned DropDepth = 0;
    CFilesWindow* Panel() const
    {
        if (!MainWindow || !MainWindow->FolderTrees) return nullptr;
        for (auto* panel : {MainWindow->LeftPanel, MainWindow->RightPanel})
            if (panel && panel->HWindow == PanelWindow) return panel;
        return nullptr;
    }
    void Begin() { if (auto* panel = Panel()) MainWindow->FolderTrees->BeginTargetDrag(panel); }
    void End() { if (auto* panel = Panel()) MainWindow->FolderTrees->EndTargetDrag(panel); }
public:
    explicit TreeDropTarget(CFilesWindow* panel)
        : CImpDropTarget(MainWindow->HWindow, ::DoCopyMove, panel, TreeDropDirectory, panel,
            TreeDropEnd, panel, MouseConfirmDrop, &Configuration.CnfrmDragDrop, nullptr, nullptr,
            ::UseOwnRutine, ::DoDragDropOper, panel, nullptr, nullptr), PanelWindow(panel->HWindow) {}
    STDMETHOD(DragEnter)(IDataObject* object, DWORD keys, POINTL point, DWORD* effect) override
    {
        Begin();
        bool accepted = false;
        ScopeExit cleanup{[&]() { if (!accepted) End(); }};
        try
        {
            const auto result = CImpDropTarget::DragEnter(object, keys, point, effect);
            accepted = SUCCEEDED(result);
            return result;
        }
        catch (...) { if (effect) *effect = DROPEFFECT_NONE; return E_FAIL; }
    }
    STDMETHOD(DragLeave)() override
    {
        ScopeExit done{[&]() { if (!DropDepth) End(); }};
        try { return CImpDropTarget::DragLeave(); } catch (...) { return E_FAIL; }
    }
    STDMETHOD(Drop)(IDataObject* object, DWORD keys, POINTL point, DWORD* effect) override
    {
        Begin();
        ++DropDepth;
        ScopeExit done{[&]() { if (!--DropDepth) End(); }};
        try { return CImpDropTarget::Drop(object, keys, point, effect); }
        catch (...) { if (effect) *effect = DROPEFFECT_NONE; return E_FAIL; }
    }
};
}

struct CFolderTreeHost::Implementation
{
    struct Session
    {
        std::uint64_t Key, Lifetime;
        CFilesWindow* Owner;
        CFilesWindow* Files;
        std::uint32_t OwnerId, FilesId;
        tree::FolderTreeModel Model;
        tree::FollowController Follow;
        sally::input::TreeTypingCursor Search;
        tree::TreeSelectionValidation Validation;
        std::uint64_t SearchSequence = 0;
        std::map<std::uint64_t, std::uint64_t> BranchEpochs;
        std::uint64_t SelectionEpoch = 0;
        std::shared_ptr<tree::Listing> Accepted;
        std::wstring Error, BranchError;
        std::map<std::uint64_t, std::uint64_t> LoadingBranches;
        bool NeedsRender = false;
        bool EnsureSelectionVisible = false;
        bool PreserveSelectionVisible = false;
        std::optional<std::pair<int, bool>> PendingSort;
        struct TypingInput { std::wstring Text; unsigned Command; std::uint64_t Sequence; };
        std::vector<TypingInput> PendingTyping;
        bool ReplayingTyping = false;
        bool FilesPublished = false;
        bool NeedsPresentation = false;
        bool NeedsRefresh = false;
        Session(std::uint64_t key, std::uint64_t lifetime) : Key(key), Lifetime(lifetime), Follow(key, lifetime), Validation(key, lifetime) {}
    };
    struct Presenter
    {
        HWND Tree = nullptr, Sort = nullptr, SortTip = nullptr;
        std::wstring SortDescription;
        HWND ErrorPane = nullptr, ErrorHeading = nullptr, ErrorPath = nullptr, ErrorReason = nullptr, ErrorRetry = nullptr, ErrorReturn = nullptr;
        HWND ErrorTip = nullptr;
        std::wstring ErrorReturnDescription;
        bool ErrorShowing = false;
        std::optional<SynchronizationRequest> ErrorRequest;
        bool CaretOwned = false;
        int CaretHeight = 0;
        std::map<std::uint64_t, HTREEITEM> Items;
        std::uint64_t Pair = 0;
        HTREEITEM HoverItem = nullptr;
        std::uint64_t HoverSince = 0;
        int FolderIcon = -1;
        bool Rendering = false;
        bool SuppressedHorizontal = false;
    };
    struct DestinationMailbox
    {
        std::mutex Lock;
        bool Closed = false;
        std::map<std::pair<PanelTabSet::DestinationIdentity, std::wstring>, PanelLocation> Ready;
    };
    std::shared_ptr<DestinationMailbox> Destinations = std::make_shared<DestinationMailbox>();
    CMainWindow& Main;
    CFilesWindow* Panels[2];
    PanelTabPairs Pairs;
    PanelSynchronization Synchronization;
    std::set<PanelEndpoint> Registered;
    std::map<PanelEndpoint, std::pair<SynchronizationState, SynchronizationFailure>> PresentedStates;
    std::shared_ptr<tree::DirectoryReader> PanelReader;
    tree::FolderTreeService PanelService;
    PanelReadCoordinator SyncJobs;
    struct DeferredRead { PanelReadCoordinator::Attempt Attempt; tree::Listing Listing; };
    std::map<PanelEndpoint, DeferredRead> SyncReady;
    bool ApplyingSynchronization = false;
    CFilesWindow* SynchronizingPanel = nullptr;
    PanelEndpoint ApplyingEndpoint, RequiredPartner;
    bool ApplyingManual = false;
    std::optional<SynchronizationRequest> ApplyingRequest;
    std::uint64_t IntentEpoch = 1, ApplyingEpoch = 0;
    struct SynchronizationScope
    {
        Implementation& Host; bool Before; CFilesWindow* Panel; std::uint64_t Epoch;
        PanelEndpoint EndpointBefore, PartnerBefore; bool ManualBefore;
        std::optional<SynchronizationRequest> RequestCandidate, RequestBefore;
        static std::optional<SynchronizationRequest> CaptureRequest(Implementation& host, CFilesWindow* panel)
        {
            const auto endpoint = host.Endpoint(panel);
            const auto* value = host.Synchronization.Find(endpoint); const auto* link = host.Synchronization.LinkFor(endpoint);
            if (!value || !value->Desired || !link) return {};
            return SynchronizationRequest{endpoint, link->Key, link->Lifetime, link->Sequence, value->Generation, *value->Desired};
        }
        SynchronizationScope(Implementation& host, CFilesWindow* panel) : Host(host), Before(host.ApplyingSynchronization),
            Panel(host.SynchronizingPanel), Epoch(host.ApplyingEpoch), EndpointBefore(host.ApplyingEndpoint), PartnerBefore(host.RequiredPartner), ManualBefore(host.ApplyingManual), RequestCandidate(CaptureRequest(host, panel)), RequestBefore(std::move(host.ApplyingRequest))
        {
            host.ApplyingSynchronization = true; host.SynchronizingPanel = panel; host.ApplyingEpoch = host.IntentEpoch;
            host.ApplyingEndpoint = host.Endpoint(panel); host.RequiredPartner = host.Synchronization.Partner(host.ApplyingEndpoint).value_or(PanelEndpoint{});
            host.ApplyingManual = false;
            host.ApplyingRequest = std::move(RequestCandidate);
        }
        ~SynchronizationScope()
        {
            Host.ApplyingSynchronization = Before; Host.SynchronizingPanel = Panel; Host.ApplyingEpoch = Epoch;
            Host.ApplyingEndpoint = EndpointBefore; Host.RequiredPartner = PartnerBefore; Host.ApplyingManual = ManualBefore; Host.ApplyingRequest = std::move(RequestBefore);
        }
    };
    std::map<PanelEndpoint, SynchronizationRequest> ExplicitRetries;
    std::shared_ptr<tree::DirectoryReader> Reader;
    tree::FolderTreeService Service;
    std::map<std::uint64_t, std::unique_ptr<Session>> Sessions;
    std::vector<tree::Listing> DeferredResults;
    std::uint64_t TargetPair[2]{};
    unsigned DeferredDrives = 0;
    UINT DeferredClose = 0;
    WPARAM DeferredCloseLow = 0;
    LPARAM DeferredCloseHigh = 0;
    bool Protected() const { return Dragging || TargetPair[0] || TargetPair[1] || Panels[0]->PublishingBackend || Panels[1]->PublishingBackend; }
    void TraceToggle(const wchar_t* stage, CFilesWindow* panel, std::size_t index) const noexcept
    {
        try
        {
            if (!sally::commands::TraceFocusEnabled()) return;
            std::wstring text = L"tree toggle "; text += stage;
            text += L" side=" + std::to_wstring(Side(panel)) + L" index=" + std::to_wstring(index);
            text += L" count=" + std::to_wstring(panel->Tabs.Count()) + L" busy=" + std::to_wstring(Busy);
            text += L" dragging=" + std::to_wstring(Dragging) + L" targets=" + std::to_wstring(TargetPair[0]) + L"/" + std::to_wstring(TargetPair[1]);
            text += L" publishing=" + std::to_wstring(Panels[0]->PublishingBackend != FALSE) + L"/" + std::to_wstring(Panels[1]->PublishingBackend != FALSE);
            text += L" sessions=" + std::to_wstring(Sessions.size()) + L" epoch=" + std::to_wstring(IntentEpoch);
            if (index < panel->Tabs.Count())
                text += L" tab=" + std::to_wstring(panel->Tabs.At(index).Id) + L" role=" + std::to_wstring(static_cast<int>(panel->Tabs.At(index).Role));
            sally::commands::TraceFocus(text);
        }
        catch (...) {} // Optional diagnostics must not affect navigation or unwind.
    }

    Presenter Views[2];
    std::map<CFilesWindow*, BOOL> Prepared;
    bool Busy = false, Closed = false, Polling = false, OpeningOrdinary = false, Dragging = false, DeferredLayout = false;

    void UpdateDragGeometry()
    {
        for (auto& view : Views)
        {
            if (!view.Tree || !IsWindow(view.Tree)) continue;
            const auto style = GetWindowLongPtr(view.Tree, GWL_STYLE);
            if (Protected() && !view.SuppressedHorizontal && !(style & (WS_HSCROLL | TVS_NOHSCROLL)))
            {
                view.SuppressedHorizontal = true;
                SetWindowLongPtr(view.Tree, GWL_STYLE, style | TVS_NOHSCROLL);
            }
            else if (!Protected() && view.SuppressedHorizontal)
            {
                view.SuppressedHorizontal = false;
                SetWindowLongPtr(view.Tree, GWL_STYLE, style & ~static_cast<LONG_PTR>(TVS_NOHSCROLL));
                SetWindowPos(view.Tree, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            }
        }
    }

    void DrainDestinations() noexcept
    {
        try
        {
            std::map<std::pair<PanelTabSet::DestinationIdentity, std::wstring>, PanelLocation> completed;
            { std::lock_guard<std::mutex> lock(Destinations->Lock); completed.swap(Destinations->Ready); }
            for (auto& entry : completed)
                for (auto* panel : Panels)
                    if (panel->Tabs.DestinationSession() == entry.first.first)
                        panel->Tabs.RecordSuccessfulDestination(entry.first.second, std::move(entry.second));
        }
        catch (const std::bad_alloc&) {} // history is best effort; do not disrupt tree loading
    }

    explicit Implementation(CMainWindow& main)
        : Main(main), Panels{main.LeftPanel, main.RightPanel}, Pairs(Panels[0]->Tabs, Panels[1]->Tabs),
          PanelReader(tree::MakeWin32PanelReader()), PanelService(PanelReader, [window = main.HWindow]() { PostMessage(window, FolderTreeMessage(), 0, 0); }),
          Reader(tree::MakeWin32TreeReader()), Service(Reader, [window = main.HWindow]() { PostMessage(window, FolderTreeMessage(), 0, 0); })
    {
        SetTimer(Main.HWindow, FolderTreeTimer, 50, nullptr);
    }
    int Side(CFilesWindow* panel) const { return panel == Panels[0] ? 0 : panel == Panels[1] ? 1 : -1; }
    TabHandle Handle(CFilesWindow* panel, std::size_t at) const { return Pairs.Handle(Side(panel), at); }
    PanelEndpoint Endpoint(CFilesWindow* panel, std::uint32_t id = 0) const
    {
        if (!id) id = panel->Tabs.ActiveTab().Id;
        const auto at = panel->Tabs.IndexOf(id);
        return at == PanelTabSet::npos ? PanelEndpoint{} : PanelEndpoint{Side(panel), id, panel->Tabs.At(at).Lifetime};
    }
    static PanelLocation Location(const TabRecord& record) { return {record.Kind, record.Primary, record.Secondary}; }
    bool Compatible(PanelEndpoint target, const PanelLocation& location) const
    {
        const auto& set = Panels[target.Container]->Tabs;
        const auto at = set.IndexOf(target.Tab);
        return at != PanelTabSet::npos && (set.At(at).Role != TabRole::Tree ||
            (location.Kind == LocationKind::Disk && tree::IsLocalTreeLocation(location.Primary)));
    }
    void RegisterSynchronization()
    {
        std::set<PanelEndpoint> live;
        for (auto* panel : Panels)
            for (const auto& record : panel->Tabs.Records())
            {
                if (record.Primary.empty()) continue;
                const auto endpoint = Endpoint(panel, record.Id); live.insert(endpoint);
                Synchronization.Register(endpoint, record.Role == TabRole::Tree ? PanelPresentation::Tree : PanelPresentation::Files, Location(record));
                Synchronization.SetVisible(endpoint, panel->Tabs.ActiveTab().Id == record.Id);
                const auto key = (static_cast<std::uint64_t>(Side(panel) + 1) << 32) | record.Id;
                const auto search = Sessions.find(key);
                const bool typing = search != Sessions.end() && search->second->Search.Active;
                Synchronization.SetUserNavigating(endpoint, panel->PathNavigationDepth != 0 || panel->SwitchingTab || typing);
                if (const auto* link = Synchronization.LinkFor(endpoint); link && link->Key != record.PairKey)
                    Synchronization.Disconnect(endpoint);
            }
        for (const auto endpoint : Registered) if (!live.count(endpoint)) { Synchronization.Remove(endpoint); SyncReady.erase(endpoint); PresentedStates.erase(endpoint); ExplicitRetries.erase(endpoint); }
        Registered = std::move(live);
        for (auto job = SyncJobs.Jobs().begin(); job != SyncJobs.Jobs().end();)
        {
            const auto attempt = (job++)->second;
            if (!Synchronization.Current(attempt.Token))
            {
                PanelService.Cancel(attempt.Slot, attempt.Token.Receiver.Incarnation, true);
                SyncReady.erase(attempt.Token.Receiver);
                SyncJobs.Retire(attempt);
            }
        }
        for (auto session = Sessions.begin(); session != Sessions.end();)
        {
            const auto at = session->second->Owner->Tabs.IndexOf(session->second->OwnerId);
            if (at == PanelTabSet::npos || session->second->Owner->Tabs.At(at).Role != TabRole::Tree ||
                session->second->Owner->Tabs.At(at).Lifetime != session->second->Lifetime)
            {
                Service.Cancel(session->second->Key, session->second->Lifetime);
                session = Sessions.erase(session);
            }
            else ++session;
        }
        for (auto* panel : Panels)
            for (const auto& record : panel->Tabs.Records())
            {
                if (!record.PairKey || Synchronization.LinkFor(Endpoint(panel, record.Id))) continue;
                const auto mate = Pairs.Mate(Handle(panel, panel->Tabs.IndexOf(record.Id)));
                if (!mate) continue;
                const auto first = Endpoint(panel, record.Id), other = Endpoint(Panels[mate.Panel], mate.Id);
                if (Synchronization.Connect(first, other, Now(), record.SyncMarker, record.PairKey, false) != PanelSynchronization::Result::Ok) continue;
                for (auto endpoint : {first, other})
                {
                    const auto& set = Panels[endpoint.Container]->Tabs; const auto& saved = set.At(set.IndexOf(endpoint.Tab));
                    if (saved.PendingLocation)
                    {
                        const auto peer = Synchronization.Partner(endpoint);
                        const auto* accepted = peer ? Synchronization.Find(*peer) : nullptr;
                        const auto& opposite = Panels[peer->Container]->Tabs;
                        const auto& peerRecord = opposite.At(opposite.IndexOf(peer->Tab));
                        const auto* own = Synchronization.Find(endpoint);
                        const bool coherent = own && accepted && CoherentRestoredDemand(
                            own->Accepted, *saved.PendingLocation, accepted->Accepted, peerRecord.PendingLocation);
                        Synchronization.RestoreDesired(endpoint, *saved.PendingLocation, Now(), Compatible(endpoint, *saved.PendingLocation));
                        if (!coherent) {
                            const auto* current = Synchronization.Find(endpoint); const auto* link = Synchronization.LinkFor(endpoint);
                            SynchronizationRequest request{endpoint, link->Key, link->Lifetime, link->Sequence, current->Generation, *saved.PendingLocation};
                            Synchronization.Fail(request, SynchronizationFailure::ConflictingRestore);
                        }
                    }
                }
            }
        for (auto& entry : Sessions) UpdateValidationContext(*entry.second);
    }
    void UpdateValidationContext(Session& session)
    {
        const auto endpoint = Endpoint(session.Owner, session.OwnerId);
        const auto* value = Synchronization.Find(endpoint);
        const auto* link = Synchronization.LinkFor(endpoint);
        tree::TreeSelectionValidation::Context context;
        context.Visible = value && value->Visible && session.Owner->Tabs.ActiveTab().Id == session.OwnerId;
        // Desired also covers paused/failed navigation. Old accepted data must
        // not become a newer reverse intent while that destination is unresolved.
        context.NewerDemand = value && value->Desired.has_value();
        if (value) context.Generation = value->Generation;
        if (link) { context.Link = link->Key; context.Lifetime = link->Lifetime; context.Sequence = link->Sequence; }
        if (session.Validation.SetContext(context, Now()))
            Service.Cancel(session.Key, session.Lifetime, true);
    }
    void FailPanelReads() noexcept
    {
        SyncJobs.FailAll(Synchronization, [&](const auto& attempt) {
            PanelService.Cancel(attempt.Slot, attempt.Token.Receiver.Incarnation, true);
        });
        SyncReady.clear();
    }
    bool CaptureSynchronization()
    {
        bool changed = false;
        for (auto* panel : Panels)
            for (size_t i = 0; i < panel->Tabs.Count(); ++i)
            {
                auto& record = panel->Tabs.At(i); const auto endpoint = Endpoint(panel, record.Id);
                const auto* value = Synchronization.Find(endpoint); const auto* link = Synchronization.LinkFor(endpoint);
                if (!value) continue;
                const auto state = std::make_pair(value->State, value->Failure);
                const auto presented = PresentedStates.find(endpoint);
                const bool pendingEqual = record.PendingLocation.has_value() == value->Desired.has_value() &&
                    (!record.PendingLocation || SameNavigationLocation(*record.PendingLocation, *value->Desired));
                changed = changed || presented == PresentedStates.end() || presented->second != state ||
                    record.PairKey != (link ? link->Key : 0) || record.SyncMarker != (link ? link->Marker : 0) || !pendingEqual;
                PresentedStates[endpoint] = state;
                record.PairKey = link ? link->Key : 0; record.SyncMarker = link ? link->Marker : 0;
                if (!pendingEqual) record.PendingLocation = value->Desired;
            }
        return changed;
    }
    Session* Find(CFilesWindow* panel, std::uint32_t id = 0)
    {
        if (!id) id = panel->Tabs.ActiveTab().Id;
        const auto index = panel->Tabs.IndexOf(id);
        if (index == PanelTabSet::npos) return nullptr;
        auto& record = panel->Tabs.At(index);
        if (record.Role != TabRole::Tree) return nullptr;
        const auto key = (static_cast<std::uint64_t>(Side(panel) + 1) << 32) | record.Id;
        const auto found = Sessions.find(key);
        if (found != Sessions.end() && found->second->Lifetime == record.Lifetime) return found->second.get();
        auto session = std::make_unique<Session>(key, record.Lifetime);
        session->Owner = session->Files = panel; session->OwnerId = session->FilesId = record.Id;
        if (!SupportedTreeSort(record.SortType)) { record.SortType = stName; record.ReverseSort = false; }
        session->Model.SetSort(TreeOrder(record.SortType, record.ReverseSort), RegSetStrICmpW);
        session->Model.Reveal(record.Primary);
        session->Model.RestoreExpansion(record.ExpandedFolders);
        session->Follow.Select(record.Primary, Now(), true);
        session->Validation.Select(record.Primary, Now());
        auto* result = session.get(); Sessions[key] = std::move(session); return result;
    }
    void ApplySort(Session& session, int type, bool reverse)
    {
        const auto at = session.Owner->Tabs.IndexOf(session.OwnerId);
        if (at == PanelTabSet::npos || session.Owner->Tabs.At(at).Lifetime != session.Lifetime || !SupportedTreeSort(type)) return;
        session.Model.SetSort(TreeOrder(type, reverse), RegSetStrICmpW);
        auto& record = session.Owner->Tabs.At(at);
        record.SortType = type; record.ReverseSort = reverse;
        if (session.Owner->Tabs.ActiveTab().Id == session.OwnerId)
        {
            session.Owner->SortType = static_cast<CSortType>(type);
            session.Owner->ReverseSort = reverse ? TRUE : FALSE;
        }
        session.EnsureSelectionVisible = session.NeedsRender = true;
        IdleRefreshStates = TRUE;
    }
    void Fail(PairResult result)
    {
        if (result == PairResult::Ok) return;
        const auto message = result == PairResult::Full ? IDS_TAB_LIMIT :
            result == PairResult::NoMemory ? IDS_TREE_LOWMEM : IDS_TREE_UNAVAILABLE;
        const auto text = result == PairResult::Full ? FormatStrW(LoadStrW(message), static_cast<int>(PanelTabSet::kMaxTabs)) : std::wstring(LoadStrW(message));
        gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE), text.c_str());
    }
    bool Prepare(CFilesWindow* panel)
    {
        if (Prepared.count(panel)) return true;
        BOOL detach = FALSE;
        if (!panel->PrepareCloseCurrentPath(panel->HWindow, FALSE, TRUE, detach, FSTRYCLOSE_CHANGEPATH)) return false;
        Prepared[panel] = detach;
        return true;
    }
    void CancelPrepared()
    {
        for (const auto& item : Prepared)
            item.first->CloseCurrentPath(item.first->HWindow, TRUE, item.second, FALSE, FALSE, FALSE);
        Prepared.clear();
    }
    void Changed()
    {
        ++IntentEpoch;
        for (auto* panel : Panels)
        {
            ++panel->ActionGeneration;
            auto mutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(panel->HWindow));
            panel->UpdateTabStrip();
        }
        IdleRefreshStates = TRUE;
    }
    bool SwitchTargets(std::uint32_t first, std::uint32_t second, bool forceFirst = false, bool forceSecond = false)
    {
        const std::uint32_t targets[] = {first, second};
        const bool force[] = {forceFirst, forceSecond};
        const std::uint32_t previous[] = {Panels[0]->Tabs.ActiveTab().Id, Panels[1]->Tabs.ActiveTab().Id};
        for (int side = 0; side != 2; ++side)
            if ((targets[side] != previous[side] || force[side]) && !Prepare(Panels[side]))
            { CancelPrepared(); return false; }
        for (int side = 0; side != 2; ++side)
            if ((targets[side] != previous[side] || force[side]) &&
                !Panels[side]->SwitchToTab(Panels[side]->Tabs.IndexOf(targets[side]), TRUE, force[side]))
            {
                CancelPrepared();
                for (int restore = 0; restore != 2; ++restore)
                    if (Panels[restore]->Tabs.ActiveTab().Id != previous[restore])
                        Panels[restore]->SwitchToTab(Panels[restore]->Tabs.IndexOf(previous[restore]), TRUE);
                return false;
            }
        CancelPrepared();
        return true;
    }
    void Rollback(PanelTabSet&& first, PanelTabSet&& second)
    {
        CancelPrepared();
        first.RetainIdentityHighWater(Panels[0]->Tabs);
        second.RetainIdentityHighWater(Panels[1]->Tabs);
        Panels[0]->Tabs = std::move(first); Panels[1]->Tabs = std::move(second);
        for (auto at = Sessions.begin(); at != Sessions.end();)
        {
            bool live = false;
            for (auto* panel : Panels)
                for (const auto& tab : panel->Tabs.Records())
                    live = live || (tab.Role == TabRole::Tree && panel == at->second->Owner && tab.Id == at->second->OwnerId && tab.Lifetime == at->second->Lifetime);
            if (!live) { Service.Cancel(at->second->Key, at->second->Lifetime); at = Sessions.erase(at); }
            else ++at;
        }
        for (auto* panel : Panels)
        {
            const auto wanted = panel->Tabs.ActiveTab();
            if (!panel->SwitchToTab(panel->Tabs.Active(), TRUE, TRUE))
            {
                panel->Tabs.ActiveTab() = wanted;
                Fail(PairResult::Unsupported);
            }
        }
    }
    struct Transaction
    {
        Implementation& State;
        PanelTabSet Before[2];
        bool Changed = false;
        explicit Transaction(Implementation& state) : State(state), Before{state.Panels[0]->Tabs, state.Panels[1]->Tabs} {}
        void Restore()
        {
            Changed = false;
            State.Rollback(std::move(Before[0]), std::move(Before[1]));
        }
        ~Transaction()
        {
            if (Changed)
                try { Restore(); } catch (...) { OutputDebugStringW(L"Folder-tree backend rollback could not finish.\n"); }
        }
    };
    void Caret(CFilesWindow* panel, bool hide = false)
    {
        auto& view = Views[Side(panel)];
        GUITHREADINFO info{sizeof(info)};
        if (!GetGUIThreadInfo(GetCurrentThreadId(), &info)) return;
        auto release = [&]() {
            // A Files panel or another control may already own the thread caret.
            if (view.CaretOwned && info.hwndCaret == view.Tree) DestroyCaret();
            view.CaretOwned = false;
        };
        auto* session = !hide && panel->Tabs.ActiveTab().Role == TabRole::Tree ? Find(panel) : nullptr;
        if (!session || !session->Search.Active || !IsWindowVisible(view.Tree) || GetFocus() != view.Tree)
        { release(); return; }
        const auto found = view.Items.find(session->Search.Node);
        RECT label{}, client{};
        if (found == view.Items.end() || !TreeView_GetItemRect(view.Tree, found->second, &label, TRUE))
        { release(); return; }
        GetClientRect(view.Tree, &client);
        const auto dc = GetDC(view.Tree);
        if (!dc) { release(); return; }
        const auto font = SelectObject(dc, reinterpret_cast<HFONT>(SendMessage(view.Tree, WM_GETFONT, 0, 0)));
        RECT prefix{}; TEXTMETRICW metrics{};
        const auto& matched = session->Search.Matched;
        // Tree labels use formatted text, including linked fallback fonts. Raw
        // character extents can undercount supplementary/complex glyphs.
        DrawTextW(dc, matched.c_str(), static_cast<int>(matched.size()), &prefix, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        GetTextMetricsW(dc, &metrics);
        SelectObject(dc, font); ReleaseDC(view.Tree, dc);
        const int height = (std::max)(1, static_cast<int>(metrics.tmHeight));
        const int x = (std::min)(static_cast<int>(label.left + 2 + prefix.right - prefix.left), static_cast<int>(client.right) - CARET_WIDTH);
        const int y = static_cast<int>(label.top) + (static_cast<int>(label.bottom - label.top) - height) / 2;
        if (x < 0 || y < 0 || y + height > client.bottom || client.right < CARET_WIDTH)
        { release(); return; }
        if (!view.CaretOwned || info.hwndCaret != view.Tree || view.CaretHeight != height)
        {
            release();
            if (!CreateCaret(view.Tree, nullptr, CARET_WIDTH, height)) return;
            view.CaretOwned = true; view.CaretHeight = height;
            SetCaretPos(x, y); ShowCaret(view.Tree);
        }
        else SetCaretPos(x, y);
    }
    bool DeferTyping(Session& session, const std::wstring& text, unsigned command = 0)
    {
        if (Dragging || TargetPair[0] || TargetPair[1]) return false;
        if (!text.empty())
        {
            session.Search.Start(session.Model.FindPath(session.Model.Selected()), Configuration.TreeTypingFollow);
            session.Owner->QuickSearchMode = TRUE;
        }
        const bool wake = session.PendingTyping.empty();
        session.SearchSequence = Synchronization.ReserveSequence().value_or(0);
        session.PendingTyping.push_back({text, command, session.SearchSequence});
        ++session.Owner->ActionGeneration;
        if (wake) PostMessageW(Main.HWindow, FolderTreeMessage(), 0, 0);
        return true;
    }
    void EndSearch(Session& session)
    {
        if (!session.ReplayingTyping) session.PendingTyping.clear();
        Caret(session.Owner, true);
        session.Search.End();
        ++session.Owner->ActionGeneration;
        session.NeedsRender = session.EnsureSelectionVisible = true;
        session.Owner->QuickSearchMode = FALSE;
        session.Owner->QuickSearchAssembler.Reset();
        session.Owner->QuickSearch.clear();
        session.Owner->QuickSearchMask.clear();
    }
    const tree::Node* Cursor(const Session& session) const
    {
        return session.Model.Find(session.Search.Active ? session.Search.Node : session.Model.FindPath(session.Model.Selected()));
    }
    void Select(Session& session, const std::wstring& requestedPath, bool immediate, bool recovery = false, bool propagate = true, bool typing = false, std::uint64_t searchSequence = 0)
    {
        const std::wstring path = requestedPath;
        if (!typing && session.Search.Active)
            EndSearch(session);
        Service.Cancel(session.Key, session.Lifetime, true);
        session.Error.clear(); session.BranchError.clear();
        ++session.SelectionEpoch;
        session.Validation.Select(path, Now());
        session.Model.Reveal(path);
        session.Follow.Select(path, Now(), immediate, recovery);
        auto& owner = session.Owner->Tabs.At(session.Owner->Tabs.IndexOf(session.OwnerId));
        owner.Primary = session.Model.Selected();
        if (session.Owner->Tabs.ActiveTab().Id == session.OwnerId)
        {
            session.Owner->SetPath(owner.Primary.c_str());
            session.Owner->DirectoryLineSetText();
            session.Owner->StatusLine->SetText(owner.Primary.c_str());
            if (Main.GetActivePanel() == session.Owner)
            {
                Main.EditWindowSetDirectory();
                Main.SetWindowTitle();
                Main.UpdateDefaultDir(TRUE);
            }
            session.NeedsRender = true;
        }
        session.Owner->RepaintTabStrip();
        ++session.Owner->ActionGeneration;
        IdleRefreshStates = TRUE;
        if (propagate && Main.FolderTrees)
            Main.FolderTrees->NavigationCommitted(session.Owner, immediate, session.OwnerId, searchSequence ? searchSequence : session.Owner->PathNavigationDepth && session.Owner->PathIntentTab == session.OwnerId ? session.Owner->PathIntentSequence
                                                                                                                                                                                                                     : 0);
    }
    void Branch(Session& session, std::uint64_t nodeId)
    {
        auto* node = session.Model.Find(nodeId);
        if (Protected() && DeferredResults.size() >= 64) return;
        if (!node || session.LoadingBranches.count(nodeId) ||
            ((node->Loaded || node->Error != ERROR_SUCCESS) && !node->Dirty)) return;
        const auto request = session.Model.Prepare(nodeId, session.Key, session.Lifetime);
        // Allocate bookkeeping before admission. Queue refusal leaves demand intact.
        session.BranchEpochs[nodeId] = session.SelectionEpoch;
        const auto marker = session.LoadingBranches.emplace(nodeId, request.Generation);
        try
        {
            if (Service.Submit(request)) session.Model.Started(request);
            else session.LoadingBranches.erase(marker.first);
        }
        catch (...) { session.LoadingBranches.erase(marker.first); throw; }
    }
    bool Publish(CFilesWindow* panel, const tree::Listing& listing, bool filesOnly = true,
        int suggestedTopIndex = -1, const wchar_t* suggestedFocusName = nullptr, TabRecord* destination = nullptr,
        bool allowBackendTransition = false)
    {
        BusyGuard busy(Busy);
        BeginStopRefresh(); ScopeExit refresh{[]() noexcept { EndStopRefresh(); }};
        if (!panel->Is(ptDisk) && !allowBackendTransition) return false;
        auto* session = Find(panel);
        const auto recordId = destination ? destination->Id : panel->Tabs.ActiveTab().Id;
        auto wanted = destination ? *destination : panel->Tabs.ActiveTab();
        const bool moved = wanted.Kind != LocationKind::Disk || wanted.Primary != listing.Identity.Path;
        if (moved) { wanted.FocusedName.clear(); wanted.SelectedNames.clear(); wanted.TopIndex = 0; }
        if (suggestedTopIndex >= 0) wanted.TopIndex = suggestedTopIndex;
        if (suggestedFocusName) wanted.FocusedName = suggestedFocusName;
        wanted.Kind = LocationKind::Disk; wanted.Primary = listing.Identity.Path; wanted.Secondary.clear(); wanted.Dormant = false;
        auto history = panel->PathHistory->PreparePath(0, wanted.Primary.c_str(), nullptr);
        auto files = std::make_unique<CFilesArray>(); auto dirs = std::make_unique<CFilesArray>();
        auto icons = std::make_unique<CIconCache>();
        TDirectArray<CColumn> oldColumns(10, 5), oldTemplateColumns(10, 5), newColumns(10, 5), newTemplateColumns(10, 5);
        if (!oldColumns.IsGood() || !oldTemplateColumns.IsGood() || !newColumns.IsGood() || !newTemplateColumns.IsGood()) return false;
        const auto oldType = panel->GetPanelType(); const auto oldData = panel->PluginData; const DWORD oldValid = panel->ValidFileData;
        std::wstring oldPath = panel->PathW;
        const BOOL oldLossy = panel->PathIsLossy, oldSuppress = panel->SuppressAutoRefresh;
        const BOOL oldMonitor = panel->MonitorChanges, oldAutomatic = panel->AutomaticRefresh;
        const UINT oldDrive = panel->DriveType;
        const BOOL oldCompression = panel->FileBasedCompression, oldEncryption = panel->FileBasedEncryption, oldAcl = panel->SupportACLS;
        const BOOL oldSystem = panel->UseSystemIcons, oldThumbnails = panel->UseThumbnails, oldCacheValid = panel->IconCacheValid;
        const BOOL oldColumnsDisk = panel->ColumnsTemplateIsForDisk;
        const auto oldIconCallback = panel->GetPluginIconIndex;
        const BOOL oldCut = panel->CutToClipChanged, oldFocusNew = panel->FocusFirstNewItem, oldRenameNew = panel->RenameFirstNewItem;
        const BOOL oldNeedIcons = panel->NeedRefreshAfterIconsReading, oldOptimized = panel->InactWinOptimizedReading;
        const auto oldNumber = panel->NumberOfItemsInCurDir; const auto oldIconTime = panel->EndOfIconReadingTime;
        const BOOL oldStopThumb = panel->StopThumbnailLoading, oldSimple = panel->TemporarilySimpleIcons;
        const BOOL oldSortedLocale = panel->SortedWithRegSet, oldSortedNumbers = panel->SortedWithDetectNum;
        const int oldSelected = panel->SelectedCount, oldFocus = panel->GetCaretIndex(), oldTop = panel->ListBox->GetTopIndex();
        const int oldHiddenFiles = panel->HiddenFilesCount, oldHiddenDirs = panel->HiddenDirsCount;
        const auto oldHiddenReason = panel->HiddenDirsFilesReason;
        auto* oldFiles = panel->Files; auto* oldDirs = panel->Dirs; auto* oldIcons = panel->IconCache;
        const BOOL publishingBefore = panel->PublishingBackend, stagingBefore = panel->StagingPathChange, locationBefore = panel->PreparingNewLocation;
        panel->PublishingBackend = TRUE; panel->StagingPathChange = TRUE; panel->PreparingNewLocation = oldType != ptDisk || oldPath != listing.Identity.Path;
        ScopeExit publication{[&]() noexcept { panel->PublishingBackend = publishingBefore; panel->StagingPathChange = stagingBefore; panel->PreparingNewLocation = locationBefore; }};
        panel->SleepIconCacheThread();
        bool temporarilyBound = false;
        auto restore = [&]() noexcept {
            if (!temporarilyBound) return;
            panel->SleepIconCacheThread();
            panel->Files = oldFiles; panel->Dirs = oldDirs; panel->IconCache = oldIcons;
            panel->PathW.swap(oldPath); panel->PathIsLossy = oldLossy; panel->SuppressAutoRefresh = oldSuppress;
            panel->SetPanelType(oldType); panel->PluginData = oldData; panel->SetValidFileData(oldValid);
            panel->MonitorChanges = oldMonitor; panel->DriveType = oldDrive; panel->AutomaticRefresh = oldAutomatic;
            panel->FileBasedCompression = oldCompression; panel->FileBasedEncryption = oldEncryption; panel->SupportACLS = oldAcl;
            panel->UseSystemIcons = oldSystem; panel->UseThumbnails = oldThumbnails; panel->IconCacheValid = oldCacheValid; panel->GetPluginIconIndex = oldIconCallback;
            panel->Columns.Swap(oldColumns); panel->ColumnsTemplate.Swap(oldTemplateColumns); panel->ColumnsTemplateIsForDisk = oldColumnsDisk;
            panel->CutToClipChanged = oldCut; panel->FocusFirstNewItem = oldFocusNew; panel->RenameFirstNewItem = oldRenameNew;
            panel->NeedRefreshAfterIconsReading = oldNeedIcons; panel->InactWinOptimizedReading = oldOptimized;
            panel->NumberOfItemsInCurDir = oldNumber; panel->EndOfIconReadingTime = oldIconTime;
            panel->StopThumbnailLoading = oldStopThumb; panel->TemporarilySimpleIcons = oldSimple;
            panel->SortedWithRegSet = oldSortedLocale; panel->SortedWithDetectNum = oldSortedNumbers;
            panel->SelectedCount = oldSelected; panel->HiddenFilesCount = oldHiddenFiles; panel->HiddenDirsCount = oldHiddenDirs;
            panel->HiddenDirsFilesReason = oldHiddenReason;
            temporarilyBound = false;
            try {
                if (gChangeNotifier) {
                    if (oldMonitor) gChangeNotifier->ChangeWatch(panel, panel->PathW.c_str(), oldDrive == DRIVE_FIXED || oldDrive == DRIVE_REMOVABLE);
                    else gChangeNotifier->RemoveWatch(panel);
                }
                panel->DirectoryLine->SetHidden(oldHiddenFiles, oldHiddenDirs);
                panel->WakeupIconCacheThread();
            } catch (...) {}
        };
        ScopeExit rollback{[&]() noexcept { restore(); }};
        panel->Columns.Swap(oldColumns); panel->ColumnsTemplate.Swap(oldTemplateColumns);
        panel->Files = files.get(); panel->Dirs = dirs.get(); panel->IconCache = icons.get();
        panel->SetPanelType(ptDisk); panel->PluginData.Init(nullptr, nullptr, nullptr, nullptr, 0); panel->SetValidFileData(VALID_DATA_ALL);
        panel->ColumnsTemplateIsForDisk = FALSE;
        temporarilyBound = true;
        try {
            panel->SetPath(listing.Identity.Path.c_str());
            if (!panel->ReadDirectory(panel->HWindow, FALSE, &listing, filesOnly)) return false;
            panel->SleepIconCacheThread();
            if (ApplyingSynchronization && SynchronizingPanel == panel && !Main.FolderTrees->NavigationCurrent(panel)) return false;
        } catch (const std::bad_alloc&) { return false; }
        // Everything that needs the filesystem or allocation is now prepared.
        std::wstring preparedPath = panel->PathW;
        const BOOL loss = panel->PathIsLossy, suppress = panel->SuppressAutoRefresh, monitor = panel->MonitorChanges, automatic = panel->AutomaticRefresh;
        const UINT drive = panel->DriveType;
        const BOOL compression = panel->FileBasedCompression, encryption = panel->FileBasedEncryption, acl = panel->SupportACLS;
        const BOOL system = panel->UseSystemIcons, thumbnails = panel->UseThumbnails, cacheValid = panel->IconCacheValid;
        const int hiddenFiles = panel->HiddenFilesCount, hiddenDirs = panel->HiddenDirsCount;
        const auto hiddenReason = panel->HiddenDirsFilesReason;
        panel->Columns.Swap(newColumns); panel->ColumnsTemplate.Swap(newTemplateColumns);
        restore(); // provider close/detach callbacks must see the outgoing backend
        BOOL detach = FALSE;
        ScopeExit retirement{[&]() noexcept { panel->PreparedDetachedFS.reset(); }};
        if (oldType != ptDisk) {
            if (!panel->PrepareCloseCurrentPath(panel->HWindow, FALSE, TRUE, detach, FSTRYCLOSE_CHANGEPATH)) return false;
            panel->PrepareBackendRetirement(detach);
        }
        if (!Main.FolderTrees->NavigationCurrent(panel) || panel->Tabs.IndexOf(recordId) == PanelTabSet::npos) return false;
        int focus = -1, selected = 0;
        for (int i = 0; i < dirs->Count + files->Count; ++i) {
            auto& file = i < dirs->Count ? dirs->At(i) : files->At(i - dirs->Count);
            if (wanted.FocusedName == file.Name) focus = i;
            file.Selected = std::find(wanted.SelectedNames.begin(), wanted.SelectedNames.end(), file.Name) != wanted.SelectedNames.end();
            if (file.Selected) ++selected;
        }
        if (focus < 0 && !wanted.FocusedName.empty() && listing.ChildrenCasePolicy == tree::ChildNameCasePolicy::Insensitive)
            for (int i = 0; i < dirs->Count + files->Count; ++i)
                if (_wcsicmp(wanted.FocusedName.c_str(), (i < dirs->Count ? dirs->At(i) : files->At(i - dirs->Count)).Name) == 0)
                { focus = i; break; }
        panel->SleepIconCacheThread();
        if (oldType != ptDisk) panel->CloseCurrentPath(panel->HWindow, FALSE, detach, FALSE, FALSE, TRUE);
        // Irreversible transfer: owned values and prepared pointers only.
        panel->SetPanelType(ptDisk); panel->PluginData.Init(nullptr, nullptr, nullptr, nullptr, 0); panel->SetValidFileData(VALID_DATA_ALL);
        panel->Files = files.release(); panel->Dirs = dirs.release(); panel->IconCache = icons.release();
        panel->PathW.swap(preparedPath); panel->PathIsLossy = loss; panel->SuppressAutoRefresh = suppress;
        panel->MonitorChanges = monitor; panel->DriveType = drive; panel->AutomaticRefresh = automatic;
        panel->FileBasedCompression = compression; panel->FileBasedEncryption = encryption; panel->SupportACLS = acl;
        panel->UseSystemIcons = system; panel->UseThumbnails = thumbnails; panel->IconCacheValid = cacheValid;
        panel->Columns.Swap(newColumns); panel->ColumnsTemplate.Swap(newTemplateColumns); panel->ColumnsTemplateIsForDisk = TRUE;
        panel->SelectedCount = selected; panel->HiddenFilesCount = hiddenFiles; panel->HiddenDirsCount = hiddenDirs; panel->HiddenDirsFilesReason = hiddenReason;
        panel->TabListingAvailable = TRUE;
        if (panel->PreparingNewLocation) { panel->HiddenNames.Clear(); panel->OldSelection.Clear(); }
        if (destination) *destination = std::move(wanted); else panel->Tabs.At(panel->Tabs.IndexOf(recordId)) = std::move(wanted);
        panel->PathHistory->CommitPreparedPath(std::move(history));
        rollback.Active = false;
        delete oldFiles; delete oldDirs; delete oldIcons;
        ++panel->ActionGeneration;
        if (session) session->FilesPublished = false;
        try {
            if (gChangeNotifier) {
                if (monitor) gChangeNotifier->ChangeWatch(panel, panel->PathW.c_str(), drive == DRIVE_FIXED || drive == DRIVE_REMOVABLE);
                else gChangeNotifier->RemoveWatch(panel);
            }
            panel->DirectoryLineSetText(); panel->DirectoryLine->SetHidden(hiddenFiles, hiddenDirs);
            panel->RefreshListBox(0, destination ? destination->TopIndex : panel->Tabs.ActiveTab().TopIndex, focus, TRUE, FALSE);
            if (panel->TabStrip && panel->TabStrip->HWindow) InvalidateRect(panel->TabStrip->HWindow, nullptr, FALSE);
            if (Main.GetActivePanel() == panel) { Main.EditWindowSetDirectory(); Main.SetWindowTitle(); Main.UpdateDefaultDir(TRUE); }
            panel->WakeupIconCacheThread();
        } catch (const std::bad_alloc&) { OutputDebugStringW(L"Disk location accepted; deferred UI update.\n"); }
        return true;
    }
    void EnsureView(CFilesWindow* panel)
    {
        if (!panel->HWindow || !IsWindow(panel->HWindow)) return;
        auto& view = Views[Side(panel)];
        if (view.Tree) return;
        view.Tree = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"", WS_CHILD | WS_TABSTOP |
            TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT | TVS_SHOWSELALWAYS,
            0, 0, 0, 0, panel->HWindow, nullptr, HInstance, nullptr);
        SendMessage(view.Tree, WM_SETFONT, reinterpret_cast<WPARAM>(EnvFont), FALSE);
        if (view.Tree) SetWindowSubclass(view.Tree, TreeWindowProc, 1, reinterpret_cast<DWORD_PTR>(panel));
        if (view.Tree)
        {
            auto* target = new TreeDropTarget(panel);
            RegisterDragDrop(view.Tree, target); target->Release();
            SHFILEINFOW info{};
            const auto images = reinterpret_cast<HIMAGELIST>(SHGetFileInfoW(L"folder", FILE_ATTRIBUTE_DIRECTORY,
                &info, sizeof(info), SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_SMALLICON));
            if (images) TreeView_SetImageList(view.Tree, images, TVSIL_NORMAL);
            view.FolderIcon = info.iIcon;
        }
        DarkMode_ApplyListTreeThemeRecursive(panel->HWindow);
    }
    bool SelectionVisible(HWND window) const
    {
        RECT client{}, row{};
        const auto selected = TreeView_GetSelection(window);
        return selected && GetClientRect(window, &client) && client.bottom > client.top &&
               TreeView_GetItemRect(window, selected, &row, FALSE) && row.top >= client.top && row.bottom <= client.bottom;
    }
    void ApplySelectionVisibility(Session& session)
    {
        if ((!session.EnsureSelectionVisible && !session.PreserveSelectionVisible) || Closed || Protected()) return;
        const auto& record = session.Owner->Tabs.ActiveTab();
        auto& view = Views[Side(session.Owner)];
        RECT client{};
        if (record.Role != TabRole::Tree || record.Id != session.OwnerId || record.Lifetime != session.Lifetime ||
            view.Pair != session.Key || !IsWindowVisible(view.Tree) || !GetClientRect(view.Tree, &client) ||
            client.right <= client.left || client.bottom <= client.top) return;
        const auto selected = session.Search.Active ? session.Search.Node : session.Model.FindPath(session.Model.Selected());
        const auto found = view.Items.find(selected);
        if (found == view.Items.end() || TreeView_GetSelection(view.Tree) != found->second) return;
        BusyGuard busy(Busy), rendering(view.Rendering);
        const int horizontal = GetScrollPos(view.Tree, SB_HORZ);
        TreeView_EnsureVisible(view.Tree, found->second);
        // Background insertion must not undo an intentional horizontal pan.
        if (!session.EnsureSelectionVisible)
            SendMessage(view.Tree, WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, horizontal), 0);
        if (SelectionVisible(view.Tree))
            session.EnsureSelectionVisible = session.PreserveSelectionVisible = false;
    }
    void Render(Session& session)
    {
        BusyGuard busy(Busy);
        if (session.Owner->Tabs.ActiveTab().Id != session.OwnerId) return;
        EnsureView(session.Owner);
        auto& view = Views[Side(session.Owner)];
        if (!view.Tree) return;
        const bool same = view.Pair == session.Key;
        const bool selectionVisible = same && IsWindowVisible(view.Tree) && SelectionVisible(view.Tree);
        const auto top = same ? TreeView_GetFirstVisible(view.Tree) : nullptr;
        const int horizontal = GetScrollPos(view.Tree, SB_HORZ);
        view.Rendering = true;
        SendMessage(view.Tree, WM_SETREDRAW, FALSE, 0);
        ScopeExit redraw{[&]() {
            SendMessage(view.Tree, WM_SETREDRAW, TRUE, 0);
            view.Rendering = false;
            InvalidateRect(view.Tree, nullptr, FALSE);
            Caret(session.Owner);
        }};
        if (!same)
        {
            TreeView_DeleteAllItems(view.Tree);
            view.Items.clear();
            view.HoverItem = nullptr;
        }
        view.Pair = session.Key;
        if (!Protected())
        {
            std::set<HTREEITEM> retired;
            for (const auto& item : view.Items)
            {
                const auto* node = session.Model.Find(item.first);
                const auto parent = node ? view.Items.find(node->ParentId) : view.Items.end();
                const auto wantedParent = parent == view.Items.end() ? nullptr : parent->second;
                if (!node || (node->ParentId && parent == view.Items.end()) || TreeView_GetParent(view.Tree, item.second) != wantedParent)
                    retired.insert(item.second);
            }
            // Deleting a reparented/retired native parent also destroys its native
            // descendants. Forget all of those handles before rebuilding them.
            for (const auto& item : view.Items)
                for (auto parent = TreeView_GetParent(view.Tree, item.second); parent; parent = TreeView_GetParent(view.Tree, parent))
                    if (retired.count(parent)) { retired.insert(item.second); break; }
            std::vector<HTREEITEM> roots;
            for (auto item : retired)
                if (!retired.count(TreeView_GetParent(view.Tree, item))) roots.push_back(item);
            for (auto item : roots) TreeView_DeleteItem(view.Tree, item);
            for (auto item = view.Items.begin(); item != view.Items.end();)
                if (retired.count(item->second)) item = view.Items.erase(item);
                else ++item;
        }
        std::map<std::uint64_t, size_t> order;
        const auto add = [&](const auto& self, std::uint64_t id, HTREEITEM parent) -> void {
            const auto* node = session.Model.Find(id);
            if (!node) return;
            auto text = node->Path == tree::Root(node->Path) ? node->Path : node->Path.substr(node->Path.find_last_of(static_cast<wchar_t>(92)) + 1);
            TVINSERTSTRUCTW insert{};
            insert.hParent = parent; insert.hInsertAfter = TVI_LAST;
            insert.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_CHILDREN | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
            insert.item.pszText = text.data(); insert.item.lParam = static_cast<LPARAM>(id);
            insert.item.cChildren = !node->Loaded || !node->Children.empty() ? 1 : 0;
            insert.item.iImage = insert.item.iSelectedImage = view.FolderIcon;
            const auto old = view.Items.find(id);
            const auto item = old != view.Items.end() ? old->second : TreeView_InsertItem(view.Tree, &insert);
            if (!item) throw std::bad_alloc();
            if (old != view.Items.end()) { insert.item.hItem = item; TreeView_SetItem(view.Tree, &insert.item); }
            view.Items[id] = item;
            for (size_t at = 0; at < node->Children.size(); ++at)
            {
                order[node->Children[at]] = at;
                self(self, node->Children[at], item);
            }
            if (!Protected() && node->Children.size() > 1)
            {
                TVSORTCB sort{}; sort.hParent = item; sort.lParam = reinterpret_cast<LPARAM>(&order);
                sort.lpfnCompare = [](LPARAM left, LPARAM right, LPARAM context) -> int {
                    const auto& ranks = *reinterpret_cast<const std::map<std::uint64_t, size_t>*>(context);
                    const auto a = ranks.find(static_cast<std::uint64_t>(left)), b = ranks.find(static_cast<std::uint64_t>(right));
                    if (a == ranks.end() || b == ranks.end()) return 0;
                    return a->second < b->second ? -1 : a->second > b->second ? 1 : 0;
                };
                TreeView_SortChildrenCB(view.Tree, &sort, FALSE);
            }
            if (node->Expanded) TreeView_Expand(view.Tree, item, TVE_EXPAND);
            else if (!Protected()) TreeView_Expand(view.Tree, item, TVE_COLLAPSE);
        };
        add(add, session.Model.RootId(), TVI_ROOT);
        if (!Protected())
        {
            const auto displayed = session.Model.DisplayedNodes();
            if (session.Search.Active && std::find(displayed.begin(), displayed.end(), session.Search.Node) == displayed.end())
                EndSearch(session); // retired/hidden preview never becomes accepted navigation
            const auto selected = session.Search.Active ? session.Search.Node : session.Model.FindPath(session.Model.Selected());
            const auto found = view.Items.find(selected);
            const bool changed = found != view.Items.end() && TreeView_GetSelection(view.Tree) != found->second;
            if (changed) TreeView_SelectItem(view.Tree, found->second);
            if (top && std::any_of(view.Items.begin(), view.Items.end(), [&](const auto& item) { return item.second == top; }))
                TreeView_SelectSetFirstVisible(view.Tree, top);
            else if (!same)
            {
                const auto saved = view.Items.find(session.Model.FindPath(session.Owner->Tabs.ActiveTab().TreeTopFolder));
                if (saved != view.Items.end()) TreeView_SelectSetFirstVisible(view.Tree, saved->second);
            }
            SendMessage(view.Tree, WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, horizontal), 0);
            // Ancestor results can move an unchanged selected item below the
            // viewport. Preserve its visibility, not merely its native identity.
            session.EnsureSelectionVisible = session.EnsureSelectionVisible || changed;
            session.PreserveSelectionVisible = session.PreserveSelectionVisible || selectionVisible;
        }
        else
        {
            if (top) TreeView_SelectSetFirstVisible(view.Tree, top);
            SendMessage(view.Tree, WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, horizontal), 0);
            session.NeedsRender = true;
        }

    }
};

CFolderTreeHost::CFolderTreeHost(CMainWindow& main) : State(std::make_unique<Implementation>(main)) {}
CFolderTreeHost::~CFolderTreeHost() { Closing(); }
OperationDestination CFolderTreeHost::CaptureDestination(CFilesWindow* source, const std::wstring& family, unsigned supported, const std::function<bool(const PanelLocation&)>& eligible)
{
    if (State->Closed || State->Side(source) < 0) return {};
    if (const auto explicitDrop = ExplicitDestinationScope::Read(); explicitDrop && explicitDrop->Family == family)
    {
        auto result = *explicitDrop;
        result.Suggested.reset();
        return result;
    }
    State->DrainDestinations();
    const int side = 1 - State->Side(source);
    auto* opposite = State->Panels[side];
    opposite->CaptureActiveTab();
    opposite->Tabs.SeedOrdinaryRecency();
    OperationDestination result;
    result.Family = family;
    result.Suggested = ResolveDestination(opposite->Tabs, static_cast<DestinationPolicy>(NormalizeDestinationPolicy(Configuration.DestinationPolicy)),
        Configuration.FixedDestinationFolder, family, supported,
        [&](const PanelLocation& location) {
            if (location.Kind == LocationKind::Archive && family == L"copy-move")
            {
                const auto format = PackerFormatConfig.PackIsArchive(location.Primary.c_str());
                if (!format || !PackerFormatConfig.GetUsePacker(format - 1)) return false;
            }
            return !eligible || eligible(location);
        }, [&]() -> std::uint32_t {
            const auto mate = State->Pairs.Mate(State->Pairs.Handle(State->Side(source), source->Tabs.Active()));
            const auto* peer = State->Pairs.Resolve(mate);
            const auto& current = source->Tabs.ActiveTab();
            if (!peer || current.Kind != peer->Kind) return 0;
            // Exclude only this linked peer, never a fixed/history value or an unrelated tab.
            const auto equal = current.Kind == LocationKind::Disk ?
                _wcsicmp(current.Primary.c_str(), peer->Primary.c_str()) == 0 :
                current.Primary == peer->Primary && current.Secondary == peer->Secondary;
            return equal ? mate.Id : 0;
        }(), [&](std::uint32_t id) { return !HasErrorView(opposite, id); }).Location;
    const std::weak_ptr<Implementation::DestinationMailbox> weak = State->Destinations;
    auto consumed = std::make_shared<std::atomic<bool>>(false);
    const HWND window = State->Main.HWindow;
    const auto identity = opposite->Tabs.DestinationSession();
    result.Complete = [weak, consumed, identity, family, window](const PanelLocation& actual, bool fullSuccess) {
        if (!fullSuccess || actual.Primary.empty() || consumed->exchange(true)) return;
        if (const auto mailbox = weak.lock())
            try
            {
                std::lock_guard<std::mutex> lock(mailbox->Lock);
                const auto key = std::make_pair(identity, family);
                if (mailbox->Closed || (mailbox->Ready.size() >= 64 && !mailbox->Ready.count(key))) return;
                mailbox->Ready[key] = actual;
                PostMessage(window, FolderTreeMessage(), 0, 0);
            }
            catch (const std::bad_alloc&) {} // no history update on delivery failure
    };
    return result;
}

bool CFolderTreeHost::CommittingBackend() const { return State->Panels[0]->PublishingBackend || State->Panels[1]->PublishingBackend; }
bool CFolderTreeHost::Busy() const { return State->Busy || CommittingBackend(); }

void CFolderTreeHost::CaptureSaveSnapshot(std::vector<TabRecord> (&records)[2], std::size_t (&active)[2])
{
    BusyGuard guard(State->Busy);
    // No provider calls or nested message loop: take both physical containers in
    // one UI-thread turn, with accepted paths separate from pending demand.
    State->RegisterSynchronization(); State->CaptureSynchronization();
    for (int side = 0; side != 2; ++side)
    {
        auto* panel = State->Panels[side];
        Capture(panel);
        const int slot = panel == State->Main.LeftPanel ? 0 : 1;
        records[slot] = panel->Tabs.Records(); active[slot] = panel->Tabs.Active();
        for (auto& record : records[slot])
        {
            if (const auto* endpoint = State->Synchronization.Find(State->Endpoint(panel, record.Id)))
            {
                record.Kind = endpoint->Accepted.Kind; record.Primary = endpoint->Accepted.Primary;
                record.Secondary = endpoint->Accepted.Secondary; record.PendingLocation = endpoint->Desired;
            }
            if (record.Id != panel->Tabs.ActiveTab().Id || record.Role == TabRole::Tree || !panel->TabListingAvailable || !panel->ListBox || !panel->ViewTemplate) continue;
            auto& live = panel->Tabs.ActiveTab();
            live.ObserveFilesSettings(panel->ShowFoldersInPanel != FALSE, panel->GetViewTemplateIndex(), static_cast<int>(panel->SortType),
                                       panel->ReverseSort != FALSE, panel->FilterEnabled != FALSE, panel->Filter.GetMasksString());
            if (!live.TreeModeCleanup) record.AdoptTreeCompanion();
            record.ShowFolders = panel->ShowFoldersInPanel != FALSE;
            record.ViewTemplate = panel->GetViewTemplateIndex(); record.SortType = panel->SortType;
            record.ReverseSort = panel->ReverseSort != FALSE; record.FilterEnabled = panel->FilterEnabled != FALSE;
            record.Filter = panel->Filter.GetMasksString();
            record.SelectedNames.clear(); record.FocusedName.clear();
            const int focused = panel->GetCaretIndex();
            for (int i = 0; i < panel->Dirs->Count + panel->Files->Count; ++i)
            {
                const auto& item = i < panel->Dirs->Count ? panel->Dirs->At(i) : panel->Files->At(i - panel->Dirs->Count);
                if (i == focused) record.FocusedName = item.Name;
                if (item.Selected) record.SelectedNames.emplace_back(item.Name);
            }
            record.TopIndex = panel->ListBox->GetTopIndex();
        }
    }
}

std::pair<std::uint64_t, std::uint64_t> CFolderTreeHost::ActionCursor(CFilesWindow* panel) const
{
    const auto* session = State->Find(panel);
    const auto* node = session ? State->Cursor(*session) : nullptr;
    return {node ? node->Id : 0, session ? session->Search.Epoch : 0};
}
bool CFolderTreeHost::HasErrorView(CFilesWindow* panel, std::uint32_t tab) const
{
    if (!panel || State->Closed || State->Side(panel) < 0) return false;
    const auto* endpoint = State->Synchronization.Find(State->Endpoint(panel, tab));
    return endpoint && endpoint->HasFailedListing();
}
bool CFolderTreeHost::IsErrorControl(HWND window) const
{
    if (!window) return false;
    for (const auto& view : State->Views)
        if (view.ErrorShowing && (window == view.ErrorPane || IsChild(view.ErrorPane, window))) return true;
    return false;
}
std::wstring CFolderTreeHost::ErrorPath(CFilesWindow* panel, std::uint32_t tab) const
{
    if (!HasErrorView(panel, tab)) return {};
    return State->Synchronization.Find(State->Endpoint(panel, tab))->Desired->Primary;
}
std::wstring CFolderTreeHost::ErrorTitle(CFilesWindow* panel, std::uint32_t tab) const
{
    const auto path = ErrorPath(panel, tab);
    if (path.empty()) return {};
    TabRecord requested; requested.Kind = LocationKind::Disk; requested.Primary = path;
    return FormatStrW(LoadStrW(IDS_SYNC_FAILED_TITLE), DisplayTitle(requested).c_str());
}
bool CFolderTreeHost::ReturnFromError(CFilesWindow* panel, std::uint32_t tab)
{
    if (State->Busy || State->Protected() || panel->Tabs.ActiveTab().Id != tab) return false;
    const auto endpoint = State->Endpoint(panel, tab);
    auto& view = State->Views[State->Side(panel)];
    if (!view.ErrorRequest || view.ErrorRequest->Receiver != endpoint || !State->Synchronization.Current(*view.ErrorRequest)) return false;
    const auto* value = State->Synchronization.Find(endpoint);
    const auto partner = State->Synchronization.Partner(endpoint);
    if (!value || !State->Synchronization.ReturnToAccepted(endpoint, Now(), !partner || State->Compatible(*partner, value->Accepted))) return false;
    if (const auto* pending = State->SyncJobs.For(endpoint))
    {
        const auto job = *pending;
        State->PanelService.Cancel(job.Slot, job.Token.Receiver.Incarnation, true);
        State->SyncJobs.Retire(job);
    }
    State->SyncReady.erase(endpoint); State->ExplicitRetries.erase(endpoint);
    ++State->IntentEpoch;
    State->CaptureSynchronization(); State->Changed();
    for (auto* host : State->Panels) Layout(host);
    if (State->Endpoint(panel) == endpoint && State->Main.GetActivePanel() == panel && GetForegroundWindow() == State->Main.HWindow)
        State->Main.FocusPanel(panel);
    panel->RefreshDirectory();
    return true;
}
bool CFolderTreeHost::Typing(CFilesWindow* panel) const
{
    const auto* session = State->Find(panel);
    return session && session->Search.Active;
}
void CFolderTreeHost::UpdateTypingCaret(CFilesWindow* panel, bool hide)
{
    State->Caret(panel, hide);
}
std::wstring CFolderTreeHost::TreeError(CFilesWindow* panel, std::uint32_t tab) const
{
    const auto at = panel->Tabs.IndexOf(tab);
    if (at == PanelTabSet::npos) return {};
    for (const auto& entry : State->Sessions)
    {
        const auto& session = *entry.second;
        if (session.Owner == panel && session.OwnerId == tab && session.Lifetime == panel->Tabs.At(at).Lifetime)
            return session.Error.empty() ? session.BranchError : session.Error;
    }
    return {};
}
void CFolderTreeHost::FinishTyping(CFilesWindow* panel, bool commit, bool memoryOnly)
{
    auto* session = State->Find(panel);
    if (!session || !session->Search.Active)
        return;
    const auto* node = State->Cursor(*session);
    const auto path = node ? node->Path : std::wstring{};
    const auto sequence = session->SearchSequence;
    State->EndSearch(*session);
    ++panel->ActionGeneration;
    if (commit && !path.empty())
    {
        if (memoryOnly)
        {
            session->Model.Reveal(path);
            panel->Tabs.ActiveTab().Primary = path;
        }
        else
            State->Select(*session, path, true, false, true, false, sequence);
    }
    if (!memoryOnly)
    {
        session->NeedsRender = true;
        Layout(panel);
    }
}
bool CFolderTreeHost::Type(CFilesWindow* panel, const std::wstring& text)
{
    return TypeInput(panel, text, std::nullopt);
}
bool CFolderTreeHost::TypeInput(CFilesWindow* panel, const std::wstring& text, std::optional<std::uint64_t> sequence)
{
    auto* session = State->Find(panel);
    if (!session) return false;
    if (State->Busy || State->Protected() || (!sequence && (session->ReplayingTyping || !session->PendingTyping.empty())))
        return State->DeferTyping(*session, text);
    auto& cursor = session->Search;
    const auto before = cursor.Active ? cursor.Node : session->Model.FindPath(session->Model.Selected());
    const bool starting = !cursor.Active;
    cursor.Start(session->Model.FindPath(session->Model.Selected()), Configuration.TreeTypingFollow);
    if (starting || !text.empty())
        session->SearchSequence = sequence ? *sequence : State->Synchronization.ReserveSequence().value_or(0);
    const auto nodes = session->Model.DisplayedNodes();
    if (nodes.empty())
    {
        State->EndSearch(*session);
        return true;
    }
    const auto at = std::find(nodes.begin(), nodes.end(), cursor.Node);
    const int current = at == nodes.end() ? 0 : static_cast<int>(at - nodes.begin());
    int found = current;
    auto find = [&](bool next, bool skip)
    {
        return sally::input::FindTypingMatch(nodes.size(), current, next, skip, false, text, cursor.Query, cursor.Matched, found, [&](std::size_t i)
                                             {
                const auto& path = session->Model.Find(nodes[i])->Path;
                const auto offset = path.find_last_of(L'\\');
                const wchar_t* name = nodes[i] == session->Model.RootId() ? path.c_str() : path.c_str() + offset + 1;
                return sally::input::TypingSearchEntry{name, wcschr(name, L'.') != nullptr, false}; }, [](const std::wstring& mask)
                                             { return PrepareQSMask(mask.c_str()); }, [](const wchar_t* name, bool extension, const std::wstring& mask, bool whole, int& offset)
                                             { return AgreeQSMask(name, extension, mask.c_str(), whole, offset) != FALSE; });
    };
    find(true, false) || find(false, true);
    cursor.Move(nodes[found]);
    if (before != cursor.Node)
        session->SearchSequence = sequence ? *sequence : State->Synchronization.ReserveSequence().value_or(0);
    panel->QuickSearchMode = TRUE;
    panel->QuickSearchMask = cursor.Query;
    panel->QuickSearch = cursor.Matched;
    ++panel->ActionGeneration;
    session->EnsureSelectionVisible = session->NeedsRender = true;
    if (cursor.Follow == sally::input::TreeTypingFollow::Delayed && session->Model.Selected() != session->Model.Find(cursor.Node)->Path)
        State->Select(*session, session->Model.Find(cursor.Node)->Path, false, false, true, true, session->SearchSequence);
    State->Render(*session);
    Layout(panel);
    return true;
}
bool CFolderTreeHost::TypingCommand(CFilesWindow* panel, unsigned command)
{
    return TypingCommandInput(panel, command, std::nullopt);
}
bool CFolderTreeHost::TypingCommandInput(CFilesWindow* panel, unsigned command, std::optional<std::uint64_t> sequence)
{
    auto* session = State->Find(panel);
    if (!session || !session->Search.Active)
        return false;
    if (State->Busy || State->Protected() || (!sequence && (session->ReplayingTyping || !session->PendingTyping.empty())))
        return State->DeferTyping(*session, {}, command);
    auto& cursor = session->Search;
    const auto previousNode = cursor.Node;
    const auto previousQuery = cursor.Query;
    const auto previousMatch = cursor.Matched;
    if (command == CM_PANEL_SEARCH_FINISH)
    {
        FinishTyping(panel);
        return true;
    }
    if (command == CM_PANEL_SEARCH_ERASE)
        sally::input::EraseTypingCharacter(cursor.Query);
    else if (command == CM_PANEL_SEARCH_LEFT)
    {
        sally::input::ShortenTypingMatch(cursor.Query, cursor.Matched, IsQSWildChar);
    }
    else if (command == CM_PANEL_SEARCH_COMPLETE)
    {
        if (const auto* node = State->Cursor(*session))
        {
            const auto name = node->Id == session->Model.RootId() ? node->Path : node->Path.substr(node->Path.find_last_of(L'\\') + 1);
            const auto added = sally::input::NextTypingCharacter(name, cursor.Matched.size());
            cursor.Query += added;
            cursor.Matched += added;
        }
    }
    else if (command >= CM_PANEL_SEARCH_PREVIOUS && command <= CM_PANEL_SEARCH_PAGEDOWN)
    {
        const auto nodes = session->Model.DisplayedNodes();
        if (nodes.empty())
        {
            FinishTyping(panel, false);
            return true;
        }
        const auto at = std::find(nodes.begin(), nodes.end(), cursor.Node);
        int index = at == nodes.end() ? 0 : static_cast<int>(at - nodes.begin());
        bool next = command == CM_PANEL_SEARCH_NEXT || command == CM_PANEL_SEARCH_FIRST || command == CM_PANEL_SEARCH_PAGEDOWN;
        bool skip = true;
        if (command == CM_PANEL_SEARCH_FIRST)
        {
            index = 0;
            skip = false;
        }
        if (command == CM_PANEL_SEARCH_LAST)
        {
            index = static_cast<int>(nodes.size()) - 1;
            skip = false;
        }
        const bool page = command == CM_PANEL_SEARCH_PAGEUP || command == CM_PANEL_SEARCH_PAGEDOWN;
        const int limit = index + (next ? 1 : -1) * (std::max)(1, static_cast<int>(TreeView_GetVisibleCount(State->Views[State->Side(panel)].Tree)) - 2);
        int found = index;
        for (;;)
        {
            const bool matched = sally::input::FindTypingMatch(nodes.size(), index, next, skip, false, L"", cursor.Query, cursor.Matched, found, [&](std::size_t i)
                                                               {
                    const auto& path = session->Model.Find(nodes[i])->Path;
                    const auto* name = nodes[i] == session->Model.RootId() ? path.c_str() : path.c_str() + path.find_last_of(L'\\') + 1;
                    return sally::input::TypingSearchEntry{name, wcschr(name, L'.') != nullptr, false}; }, [](const std::wstring& mask)
                                                               { return PrepareQSMask(mask.c_str()); }, [](const wchar_t* name, bool extension, const std::wstring& mask, bool whole, int& offset)
                                                               { return AgreeQSMask(name, extension, mask.c_str(), whole, offset) != FALSE; });
            if (!matched)
                break;
            cursor.Move(nodes[found]);
            index = found;
            skip = true;
            if (!page || (next ? index > limit : index < limit))
                break;
        }
    }
    else
        return false;
    if (cursor.Node != previousNode || cursor.Query != previousQuery || cursor.Matched != previousMatch)
        session->SearchSequence = sequence ? *sequence : State->Synchronization.ReserveSequence().value_or(0);
    return TypeInput(panel, L"", sequence);
}

std::uint64_t CFolderTreeHost::BeginNavigation(CFilesWindow* panel)
{
    if (State->Closed || (State->ApplyingSynchronization && State->SynchronizingPanel == panel && !panel->ExternalNavigationIntent) || panel->SwitchingTab) return 0;
    ++State->IntentEpoch;
    State->RegisterSynchronization();
    const auto id = State->Endpoint(panel);
    State->Synchronization.SetUserNavigating(id, true);
    panel->PathIntentTab = id.Tab; panel->PathIntentIncarnation = id.Incarnation;
    return State->Synchronization.ReserveSequence().value_or(0);
}

bool CFolderTreeHost::NavigationCurrent(CFilesWindow* panel) const
{
    if (State->ApplyingSynchronization && State->SynchronizingPanel == panel && !panel->ExternalNavigationIntent)
        return (State->ApplyingManual || !State->ApplyingRequest ? State->ApplyingEpoch == State->IntentEpoch : State->Synchronization.Current(*State->ApplyingRequest)) && State->Endpoint(panel) == State->ApplyingEndpoint &&
            (!State->RequiredPartner || State->Endpoint(State->Panels[State->RequiredPartner.Container], State->RequiredPartner.Tab) == State->RequiredPartner);
    // ChangePath retains its intent fields for the commit notification after
    // leaving the navigation scope. They cannot veto later independent work
    // (for example leaving a tree after switching tabs or selecting a folder).
    // External modal navigation reserves an active intent even at depth zero.
    if ((!panel->PathNavigationDepth && !panel->ExternalNavigationIntent && !panel->ExternalIntentReserved) ||
        !panel->PathIntentSequence || panel->SwitchingTab) return true;
    const auto id = State->Endpoint(panel);
    if (id.Tab != panel->PathIntentTab || id.Incarnation != panel->PathIntentIncarnation) return false;
    const auto* link = State->Synchronization.LinkFor(id); const auto* endpoint = State->Synchronization.Find(id);
    return (!endpoint || endpoint->CommittedSequence <= panel->PathIntentSequence) && (!link || link->Sequence <= panel->PathIntentSequence);
}

void CFolderTreeHost::NavigationCommitted(CFilesWindow* panel, bool immediate, std::uint32_t tab, std::uint64_t sequence, bool passive)
try
{
    if ((State->ApplyingSynchronization && State->SynchronizingPanel == panel && !panel->ExternalNavigationIntent) || State->Closed || panel->SwitchingTab) return;
    if (!tab) tab = panel->Tabs.ActiveTab().Id;
    if (tab == panel->Tabs.ActiveTab().Id) panel->CaptureActiveTab(FALSE);
    const auto at = panel->Tabs.IndexOf(tab); if (at == PanelTabSet::npos) return;
    const auto endpoint = State->Endpoint(panel, tab);
    const auto location = State->Location(panel->Tabs.At(at));
    const auto* prior = State->Synchronization.Find(endpoint);
    const bool changed = prior && !SameNavigationLocation(prior->Accepted, location);
    if (changed && !passive && (!State->ApplyingSynchronization || panel->ExternalNavigationIntent))
        panel->Tabs.At(at).AdoptTreeCompanion();
    State->RegisterSynchronization();
    if (!State->Synchronization.LinkFor(endpoint) && sequence && (!passive || changed))
    { State->Synchronization.Committed(endpoint, location, Now(), true, immediate, sequence); return; }
    const auto* accepted = State->Synchronization.Find(endpoint);
    if (!accepted || (passive && SameNavigationLocation(accepted->Accepted, location))) return;
    if (sequence) { const auto* link = State->Synchronization.LinkFor(endpoint); if (link && link->Sequence == sequence) return; }
    if (SameNavigationLocation(accepted->Accepted, location) && !accepted->Desired)
    {
        const auto peer = State->Synchronization.Partner(endpoint);
        if (!peer || !State->Synchronization.Find(*peer)->Desired) return;
    }
    const auto other = State->Synchronization.Partner(endpoint);
    State->Synchronization.Committed(endpoint, location, Now(), !other || State->Compatible(*other, location), immediate, sequence);
    State->CaptureSynchronization();
    for (auto* p : State->Panels) { p->RepaintTabStrip(); Layout(p); }
}
catch (const std::bad_alloc&) { State->Fail(PairResult::NoMemory); }

bool CFolderTreeHost::Synchronize(CFilesWindow* panel, std::uint32_t source, std::uint32_t chosen)
try
{
    if (State->Busy || State->Protected()) return false;
    State->RegisterSynchronization();
    auto* opposite = State->Panels[1 - State->Side(panel)];
    const auto sourceAt = panel->Tabs.IndexOf(source), chosenAt = opposite->Tabs.IndexOf(chosen);
    if (sourceAt == PanelTabSet::npos || chosenAt == PanelTabSet::npos) return false;
    const auto target = State->Location(opposite->Tabs.At(chosenAt));
    const auto endpoint = State->Endpoint(panel, source), partner = State->Endpoint(opposite, chosen);
    if (State->Synchronization.Partner(endpoint) == std::optional<PanelEndpoint>(partner)) return true;
    if (!State->Compatible(endpoint, target)) return false;
    auto epoch = State->IntentEpoch;
    auto synchronized = State->Synchronization;
    if (synchronized.Connect(endpoint, partner, Now()) != PanelSynchronization::Result::Ok ||
        !synchronized.Committed(endpoint, target, Now())) return false;
    if (sourceAt != panel->Tabs.Active())
    {
        if (!Switch(panel, sourceAt) || State->IntentEpoch != epoch + 1) return false;
        ++epoch; // this successful activation is the one expected local mutation
    }
    if (State->IntentEpoch != epoch || State->Endpoint(panel, source) != endpoint || State->Endpoint(opposite, chosen) != partner) return false;
    const auto chosenLocation = State->Location(opposite->Tabs.At(opposite->Tabs.IndexOf(chosen)));
    if (!SameNavigationLocation(chosenLocation, target)) return false;
    Implementation::SynchronizationScope applying(*State, panel);
    State->RequiredPartner = partner; State->ApplyingManual = true;
    const BOOL strictBefore = panel->StrictPathNavigation; panel->StrictPathNavigation = TRUE;
    ScopeExit strict{[&]() noexcept { panel->StrictPathNavigation = strictBefore; }};
    bool success = false;
    if (panel->Tabs.ActiveTab().Role == TabRole::Tree)
        success = target.Kind == LocationKind::Disk && Navigate(panel, target.Primary);
    else if (target.Kind == LocationKind::Disk)
    {
        std::atomic<bool> cancelled{false};
        tree::Request request{0, 0, 0, 0, target.Primary, true, false, true};
        auto listing = State->PanelReader->Read(request, cancelled);
        success = listing.Error == ERROR_SUCCESS && State->Publish(panel, listing, !panel->ShowFoldersInPanel, -1, nullptr, nullptr, true);
    }
    else
    {
        int reason = CHPPFR_CANNOTCLOSEPATH;
        if (target.Kind == LocationKind::Archive) success = panel->ChangePathToArchive(target.Primary.c_str(), target.Secondary.c_str(), -1, nullptr, FALSE, nullptr, TRUE, &reason) != FALSE;
        else if (target.Kind == LocationKind::PluginFS) success = panel->ChangePathToPluginFS(target.Primary.c_str(), target.Secondary.c_str(), -1, nullptr, FALSE, 3, nullptr, TRUE, &reason) != FALSE;
        else success = panel->ChangePathToDisk(panel->HWindow, target.Primary.c_str(), -1, nullptr, nullptr, TRUE, FALSE, FALSE, &reason) != FALSE;
        success = success && reason == CHPPFR_SUCCESS;
    }
    if (!success) return false;
    if (panel->Tabs.ActiveTab().Role == TabRole::Browser) panel->CaptureActiveTab(FALSE);
    if (State->IntentEpoch != epoch || State->Endpoint(panel, source) != endpoint || State->Endpoint(opposite, chosen) != partner ||
        !SameNavigationLocation(State->Location(opposite->Tabs.At(opposite->Tabs.IndexOf(chosen))), chosenLocation)) return false;
    State->Synchronization = std::move(synchronized);
    State->CaptureSynchronization(); State->Changed();
    for (auto* p : State->Panels) Layout(p);
    return true;
}
catch (const std::bad_alloc&) { State->Fail(PairResult::NoMemory); return false; }

bool CFolderTreeHost::StopSynchronization(CFilesWindow* panel, std::uint32_t tab)
{
    if (State->Busy || State->Protected()) return false;
    ++State->IntentEpoch;
    State->RegisterSynchronization(); State->Synchronization.Disconnect(State->Endpoint(panel, tab));
    State->CaptureSynchronization(); State->Changed();
    for (auto* p : State->Panels) Layout(p);
    return true;
}

bool CFolderTreeHost::CanRetrySynchronization(CFilesWindow* panel, std::uint32_t tab, bool requireFocus) const
{
    const auto* value = State->Synchronization.Find(State->Endpoint(panel, tab));
    return value && value->Desired && value->Failure != SynchronizationFailure::Incompatible && value->Failure != SynchronizationFailure::ConflictingRestore &&
        (value->State == SynchronizationState::Paused || value->State == SynchronizationState::Unavailable) &&
        panel->Tabs.ActiveTab().Id == tab && (!requireFocus || State->Main.GetActivePanel() == panel);
}

bool CFolderTreeHost::RetrySynchronization(CFilesWindow* panel, std::uint32_t tab)
{
    if (State->Busy || State->Protected() || !CanRetrySynchronization(panel, tab)) return false;
    const auto endpoint = State->Endpoint(panel, tab);
    if (!State->Synchronization.Retry(endpoint, Now())) return false;
    const auto request = State->Synchronization.Due(endpoint, Now());
    if (!request) return false;
    State->ExplicitRetries[endpoint] = *request; return true;
}

unsigned CFolderTreeHost::SynchronizationMarker(CFilesWindow* panel, std::uint32_t tab) const
{
    const auto at = panel->Tabs.IndexOf(tab);
    return at == PanelTabSet::npos ? 0 : panel->Tabs.At(at).SyncMarker;
}

SynchronizationState CFolderTreeHost::SynchronizationStatus(CFilesWindow* panel, std::uint32_t tab) const
{
    const auto id = State->Endpoint(panel, tab);
    const auto* endpoint = State->Synchronization.Find(id);
    if (!endpoint) return SynchronizationState::Unlinked;
    const auto partner = State->Synchronization.Partner(id);
    const auto* peer = partner ? State->Synchronization.Find(*partner) : nullptr;
    // Both ends display the same relationship state. State enum order is severity.
    const auto rank = [](SynchronizationState state) {
        return state == SynchronizationState::Unavailable ? 4 : state == SynchronizationState::Paused ? 3 :
            state == SynchronizationState::Following ? 2 : state == SynchronizationState::Ready ? 1 : 0;
    };
    return peer && rank(peer->State) > rank(endpoint->State) ? peer->State : endpoint->State;
}

std::wstring CFolderTreeHost::SynchronizationDescription(CFilesWindow* panel, std::uint32_t tab) const
{
    const auto endpoint = State->Endpoint(panel, tab);
    const auto* value = State->Synchronization.Find(endpoint);
    const auto partner = State->Synchronization.Partner(endpoint);
    if (!value || !partner) return {};
    const auto& other = State->Panels[partner->Container]->Tabs;
    const auto at = other.IndexOf(partner->Tab); if (at == PanelTabSet::npos) return {};
    const auto status = SynchronizationStatus(panel, tab);
    const auto text = status == SynchronizationState::Following ? IDS_SYNC_FOLLOWING :
        status == SynchronizationState::Paused ? IDS_SYNC_PAUSED :
        status == SynchronizationState::Unavailable ? IDS_SYNC_UNAVAILABLE : IDS_SYNC_READY;
    auto label = DisplayTitle(other.At(at));
    auto description = FormatStrW(LoadStrW(text), label.c_str());
    const auto* peer = State->Synchronization.Find(*partner);
    const auto* failure = value->Failure != SynchronizationFailure::None ? value : peer;
    if (failure && failure->Failure != SynchronizationFailure::None)
    {
        const auto reason = failure->Failure == SynchronizationFailure::NoMemory ? IDS_TREE_LOWMEM :
            failure->Failure == SynchronizationFailure::Incompatible ? IDS_SYNC_REASON_LOCAL :
            failure->Failure == SynchronizationFailure::InteractionRequired ? IDS_SYNC_REASON_INTERACTION :
            failure->Failure == SynchronizationFailure::Unavailable ? IDS_SYNC_REASON_UNAVAILABLE : IDS_SYNC_REASON_REJECTED;
        std::wstring instruction;
        if (failure->Failure == SynchronizationFailure::InteractionRequired)
        {
            const auto& receiver = State->Panels[failure->Identity.Container]->Tabs;
            const auto receiverAt = receiver.IndexOf(failure->Identity.Tab);
            if (receiverAt != PanelTabSet::npos) instruction += DisplayTitle(receiver.At(receiverAt)) + L": ";
        }
        instruction += LoadStrW(reason);
        description = instruction + L" \u2014 " + description;
    }
    return description + L" \u2014 " + FullLocation(other.At(at));
}

bool CFolderTreeHost::SetSynchronizationMarker(CFilesWindow* panel, std::uint32_t tab, unsigned marker)
{
    if (State->Busy || State->Protected()) return false;
    if (!State->Synchronization.SetMarker(State->Endpoint(panel, tab), marker)) return false;
    State->CaptureSynchronization(); State->Changed(); return true;
}

bool CFolderTreeHost::DragProtected() const { return State->Protected(); }
bool CFolderTreeHost::DeferClose(UINT message, WPARAM low, LPARAM high)
{
    if (!State->Protected()) return false;
    if (!State->DeferredClose || message != WM_CLOSE)
    { State->DeferredClose = message; State->DeferredCloseLow = low; State->DeferredCloseHigh = high; }
    return true;
}

bool CFolderTreeHost::OpeningOrdinary() const { return State->OpeningOrdinary; }
std::wstring CFolderTreeHost::ActionFolderPath(CFilesWindow* panel) const
{
    auto* session = State->Find(panel);
    const auto* node = session ? State->Cursor(*session) : nullptr;
    return node ? node->Path : std::wstring{};
}
bool CFolderTreeHost::TakePrepared(CFilesWindow* panel, BOOL& detach)
{
    const auto found = State->Prepared.find(panel);
    if (found == State->Prepared.end()) return false;
    detach = found->second;
    State->Prepared.erase(found);
    return true;
}
bool CFolderTreeHost::HasListing(CFilesWindow* panel) const
{
    auto* session = State->Find(panel);
    return session && session->FilesPublished;
}

bool CFolderTreeHost::EnterBackend(CFilesWindow* panel, const TabRecord& record)
{
    if (record.Role == TabRole::Browser && record.PairKey)
    {
        State->RegisterSynchronization();
        const auto endpoint = State->Endpoint(panel, record.Id);
        const auto* value = State->Synchronization.Find(endpoint);
        const auto* link = State->Synchronization.LinkFor(endpoint);
        const auto accepted = State->Location(record);
        const bool hadDesired = value && value->Desired;
        const bool attemptDesired = hadDesired && value->State == SynchronizationState::Following;
        const auto target = attemptDesired ? *value->Desired : accepted;
        std::optional<SynchronizationRequest> demand;
        if (attemptDesired && link)
            demand = SynchronizationRequest{endpoint, link->Key, link->Lifetime, link->Sequence, value->Generation, target};
        auto fail = [&](SynchronizationFailure reason) {
            if (!demand && !hadDesired) {
                State->Synchronization.RestoreDesired(endpoint, target, Now(), true);
                const auto* current = State->Synchronization.Find(endpoint); const auto* relationship = State->Synchronization.LinkFor(endpoint);
                if (current && relationship) demand = SynchronizationRequest{endpoint, relationship->Key, relationship->Lifetime, relationship->Sequence, current->Generation, target};
            }
            if (demand) State->Synchronization.Fail(*demand, reason);
        };
        auto read = [&](const PanelLocation& location) {
            tree::Listing listing; listing.Error = ERROR_NOT_SUPPORTED;
            if (location.Kind == LocationKind::Disk) {
                std::atomic<bool> cancelled{false}; tree::Request work{0, 0, 0, 0, location.Primary, true, false, true};
                listing = State->PanelReader->Read(work, cancelled);
            }
            return listing;
        };
        auto listing = read(target);
        const bool desiredFailed = listing.Error != ERROR_SUCCESS;
        bool showingAccepted = false;
        if (desiredFailed && accepted.Kind == LocationKind::Disk && !SameNavigationLocation(accepted, target)) {
            listing = read(accepted); showingAccepted = listing.Error == ERROR_SUCCESS;
        }
        if (listing.Error == ERROR_SUCCESS) {
            auto restored = record;
            if (State->Publish(panel, listing, !record.ShowFolders, -1, nullptr, &restored, true)) {
                panel->Tabs.At(panel->Tabs.IndexOf(record.Id)) = std::move(restored);
                if (showingAccepted) fail(target.Kind == LocationKind::Disk ? SynchronizationFailure::Unavailable : SynchronizationFailure::InteractionRequired);
                else if (demand) State->Synchronization.Acknowledge(*demand);
                State->CaptureSynchronization(); return true;
            }
            // Refusing to leave the outgoing backend keeps the outgoing tab active.
            if (panel->GetPanelType() != ptDisk) return false;
        }
        // Restoring B's own provider is ordinary explicit activation. A pending C
        // never inherits this consent; it remains quiet and paused below.
        if (accepted.Kind != LocationKind::Disk) {
            const BOOL strictBefore = panel->StrictPathNavigation; panel->StrictPathNavigation = TRUE;
            ScopeExit strict{[&]() noexcept { panel->StrictPathNavigation = strictBefore; }};
            const auto bindingBefore = panel->BindingTabId; panel->BindingTabId = record.Id;
            ScopeExit binding{[&]() noexcept { panel->BindingTabId = bindingBefore; }};
            int reason = CHPPFR_CANNOTCLOSEPATH; bool restored = false;
            if (accepted.Kind == LocationKind::Archive)
                restored = panel->ChangePathToArchive(accepted.Primary.c_str(), accepted.Secondary.c_str(), -1, nullptr, FALSE, nullptr, TRUE, &reason) != FALSE;
            else if (accepted.Kind == LocationKind::PluginFS)
                restored = panel->ChangePathToPluginFS(accepted.Primary.c_str(), accepted.Secondary.c_str(), -1, nullptr, FALSE, 3, nullptr, TRUE, &reason) != FALSE;
            if (restored && reason == CHPPFR_SUCCESS) {
                if (demand) fail(target.Kind == LocationKind::Disk ? SynchronizationFailure::Unavailable : SynchronizationFailure::InteractionRequired);
                State->CaptureSynchronization(); return true;
            }
            if (reason == CHPPFR_CANNOTCLOSEPATH) return false;
        }
        std::wstring unavailablePath = FullLocation(record);
        BOOL detach = FALSE;
        if (!panel->PrepareCloseCurrentPath(panel->HWindow, FALSE, TRUE, detach, FSTRYCLOSE_CHANGEPATH)) return false;
        ScopeExit retirement{[&]() noexcept { panel->PreparedDetachedFS.reset(); }};
        panel->PrepareBackendRetirement(detach);
        const BOOL before = panel->PublishingBackend; panel->PublishingBackend = TRUE;
        ScopeExit publication{[&]() noexcept { panel->PublishingBackend = before; }};
        panel->SleepIconCacheThread(); panel->CloseCurrentPath(panel->HWindow, FALSE, detach, FALSE, FALSE, TRUE);
        panel->SetPanelType(ptDisk); panel->SetValidFileData(VALID_DATA_ALL);
        panel->UseSystemIcons = panel->UseThumbnails = FALSE;
        panel->Dirs->DestroyMembers(); panel->Files->DestroyMembers(); panel->SelectedCount = 0;
        panel->PathW.swap(unavailablePath); panel->MonitorChanges = FALSE; panel->AutomaticRefresh = FALSE;
        DetachDirectory(panel);
        panel->TabListingAvailable = FALSE;
        panel->DirectoryLineSetText(); panel->RefreshListBox(0, 0, -1, FALSE, FALSE);
        fail(target.Kind == LocationKind::Disk ? SynchronizationFailure::Unavailable : SynchronizationFailure::InteractionRequired);
        State->CaptureSynchronization(); return true;
    }
    BOOL detach = FALSE;
    const auto prepared = State->Prepared.find(panel);
    if (prepared != State->Prepared.end()) { detach = prepared->second; State->Prepared.erase(prepared); }
    else if (!panel->PrepareCloseCurrentPath(panel->HWindow, FALSE, TRUE, detach, FSTRYCLOSE_CHANGEPATH)) return false;
    panel->SleepIconCacheThread();
    panel->CloseCurrentPath(panel->HWindow, FALSE, detach, FALSE, FALSE, TRUE);
    panel->SetPanelType(ptDisk);
    panel->Dirs->DestroyMembers(); panel->Files->DestroyMembers(); panel->SelectedCount = 0; panel->FocusedIndex = 0;
    panel->Tabs.At(panel->Tabs.IndexOf(record.Id)).FocusedName.clear();
    panel->Tabs.At(panel->Tabs.IndexOf(record.Id)).SelectedNames.clear();
    panel->SetPath(record.Primary.c_str());
    panel->DirectoryLineSetText();
    panel->DirectoryLine->SetSize(CQuadWord(-1, -1)); // no capacity value from the previous backend
    panel->SetValidFileData(VALID_DATA_ALL);
    panel->UseSystemIcons = panel->UseThumbnails = FALSE;
    panel->BuildColumnsTemplate();
    panel->CopyColumnsTemplateToColumns();
    panel->RefreshListBox(0, 0, -1, FALSE, FALSE);
    if (auto* session = State->Find(panel, record.Id))
    {
        if (record.Role == TabRole::OwnedFiles) session->FilesPublished = false;
        else session->NeedsRender = true;
    }
    return true;
}

void CFolderTreeHost::Capture(CFilesWindow* panel)
{
    auto* session = State->Find(panel);
    if (!session) return;
    auto& record = panel->Tabs.ActiveTab();
    if (record.Role == TabRole::Tree)
    {
        record.Primary = session->Model.Selected();
        record.SortType = SupportedTreeSort(panel->SortType) ? panel->SortType : stName;
        record.ReverseSort = SupportedTreeSort(panel->SortType) && panel->ReverseSort != FALSE;
        record.ExpandedFolders = session->Model.ExpandedPaths();
        auto& view = State->Views[State->Side(panel)];
        const auto item = TreeView_GetFirstVisible(view.Tree);
        TVITEMW data{}; data.mask = TVIF_PARAM; data.hItem = item;
        if (item && TreeView_GetItem(view.Tree, &data))
            if (const auto* node = session->Model.Find(static_cast<std::uint64_t>(data.lParam))) record.TreeTopFolder = node->Path;
    }
    else
    {
        if (!session->FilesPublished) return;
        record.SelectedNames.clear();
        for (int i = 0; i < panel->Files->Count; ++i)
            if (panel->Files->At(i).Selected) record.SelectedNames.emplace_back(panel->Files->At(i).Name);
    }
}

bool CFolderTreeHost::Switch(CFilesWindow* panel, std::size_t index, bool revealPartner)
try
{
    if (State->Busy || State->Protected() || index >= panel->Tabs.Count()) return false;
    BusyGuard guard(State->Busy);
    const auto target = State->Handle(panel, index), mate = State->Pairs.Mate(target);
    const auto role = panel->Tabs.At(index).Role;
    const bool reveal = mate && revealPartner;
    if (reveal)
    {
        if (index != panel->Tabs.Active() && !State->Prepare(panel)) { State->CancelPrepared(); return false; }
        auto* other = State->Panels[mate.Panel];
        if (other->Tabs.ActiveTab().Id != mate.Id && !State->Prepare(other)) { State->CancelPrepared(); return false; }
    }
    std::uint32_t targets[] = {State->Panels[0]->Tabs.ActiveTab().Id, State->Panels[1]->Tabs.ActiveTab().Id};
    targets[State->Side(panel)] = target.Id;
    if (reveal) targets[mate.Panel] = mate.Id;
    const bool ok = State->SwitchTargets(targets[0], targets[1]);
    if (ok) { Activated(panel); if (reveal) Activated(State->Panels[mate.Panel]); }
    State->CancelPrepared();
    State->Changed();
    return ok;
}
catch (const std::bad_alloc&)
{
    State->CancelPrepared();
    State->Fail(PairResult::NoMemory);
    return false;
}

bool CFolderTreeHost::ShowPartner(CFilesWindow* panel, std::uint32_t tabId)
{
    const auto index = panel->Tabs.IndexOf(tabId);
    if (index == PanelTabSet::npos) return false;
    const auto mate = State->Pairs.Mate(State->Handle(panel, index));
    if (!mate || !Switch(panel, index, true)) return false;
    State->Main.FocusPanel(State->Panels[mate.Panel]);
    return true;
}

bool CFolderTreeHost::RefreshPresentation(CFilesWindow* panel)
{
    auto* session = State->Find(panel);
    if (!session) return false;
    if (!State->Protected())
    {
        State->ApplySort(*session, panel->Tabs.ActiveTab().SortType, panel->Tabs.ActiveTab().ReverseSort);
        session->NeedsRender = true; State->Render(*session); Layout(panel);
    }
    else session->NeedsPresentation = true;
    return true;
}

void CFolderTreeHost::ApplyTreeFilesShowFolders(bool showFolders)
{
    const auto changed = State->Pairs.SetTreeFilesShowFolders(showFolders);
    for (int side = 0; side != 2; ++side)
        if (changed[side])
        {
            State->Panels[side]->ShowFoldersInPanel = showFolders ? TRUE : FALSE;
            State->Panels[side]->RepaintTabStrip();
        }
    // The configuration apply handler refreshes both visible panels after this
    // policy update. Hidden tabs retain it and load only when activated.
}

bool CFolderTreeHost::ChangeSort(CFilesWindow* panel, int type, bool reverse, bool force)
try
{
    if (panel->Tabs.ActiveTab().Role != TabRole::Tree) return false;
    if (!SupportedTreeSort(type) || panel->SwitchingTab || State->Closed || (State->Busy && !State->Protected())) return true;
    auto* session = State->Find(panel);
    if (!session) return true;
    const bool protectedNow = State->Protected();
    if (!protectedNow) session->PendingSort.reset();
    const auto before = session->PendingSort.value_or(std::make_pair(static_cast<int>(panel->SortType), panel->ReverseSort != FALSE));
    if (!force && before.first == type && !reverse) return true;
    const bool newReverse = before.first != type ? false : reverse ? !before.second : before.second;
    if (protectedNow)
    {
        session->PendingSort = std::make_pair(type, newReverse);
        return true;
    }
    session->PendingSort.reset();
    State->ApplySort(*session, type, newReverse);
    State->Render(*session); session->NeedsRender = false;
    Layout(panel);
    return true;
}
catch (const std::bad_alloc&)
{
    if (auto* session = State->Find(panel)) { session->Error = LoadStrW(IDS_TREE_LOWMEM); Layout(panel); }
    return true;
}

void CFolderTreeHost::SortMenu(CFilesWindow* panel)
try
{
    if (panel->Tabs.ActiveTab().Role != TabRole::Tree) return;
    const auto endpoint = State->Endpoint(panel);
    const auto type = panel->SortType;
    const auto order = TreeOrder(type, panel->ReverseSort != FALSE);
    auto& view = State->Views[State->Side(panel)];
    const HWND trigger = panel->TabStrip ? GetDlgItem(panel->TabStrip->HWindow, IDC_TREE_SORT) : nullptr;
    view.Sort = trigger;
    if (!trigger || !IsWindow(trigger)) return;
    const auto typingHold = State->Main.NamedActions ? State->Main.NamedActions->HoldPaletteFocus() : std::shared_ptr<void>{};
    // The button already received focus before BN_CLICKED. Even a rejected
    // command must restore the typing caret instead of stranding focus here.
    ScopeExit restoreFocus{[&]() {
        if (State->Endpoint(panel) == endpoint && panel->Tabs.ActiveTab().Role == TabRole::Tree &&
            GetForegroundWindow() == State->Main.HWindow && State->Main.GetActivePanel() == panel &&
            IsWindow(trigger) && view.Sort == trigger && (GetFocus() == trigger || GetFocus() == view.Tree))
            SetFocus(Typing(panel) && IsWindow(view.Tree) ? view.Tree : trigger);
    }};
    if (State->Busy || State->Protected()) return;
    State->Main.FocusPanel(panel); SetFocus(trigger);
    CMenuPopup menu;
    auto add = [&](unsigned id, std::wstring text, bool checked, bool enabled = true) {
        MENU_ITEM_INFO item{};
        item.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STRING | MENU_MASK_STATE;
        item.Type = MENU_TYPE_STRING | MENU_TYPE_RADIOCHECK; item.ID = id; item.String = text.data();
        item.State = (checked ? MENU_STATE_CHECKED : 0) | (enabled ? 0 : MENU_STATE_GRAYED);
        menu.InsertItem(0xffffffff, TRUE, &item);
    };
    auto separator = [&]() { MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_TYPE; item.Type = MENU_TYPE_SEPARATOR; menu.InsertItem(0xffffffff, TRUE, &item); };
    auto caption = [&](unsigned resource, const wchar_t* action) {
        std::wstring value = LoadStrW(resource);
        if (State->Main.NamedActions)
        {
            const auto shortcut = State->Main.NamedActions->ShortcutText(action, L"core.main");
            if (!shortcut.empty()) value += L'\t' + shortcut;
        }
        return value;
    };
    add(1, caption(IDS_COLUMN_NAME_NAME, L"core.activename"), type == stName);
    add(2, caption(IDS_TREE_SORT_DATE, L"core.activetime"), type == stTime);
    separator();
    add(3, LoadStrW(type == stTime ? IDS_TREE_SORT_OLDEST : IDS_TREE_SORT_AZ), !order.Descending);
    add(4, LoadStrW(type == stTime ? IDS_TREE_SORT_NEWEST : IDS_TREE_SORT_ZA), order.Descending);
    separator(); add(5, LoadStrW(IDS_TREE_SORT_SIZE), false, false);
    RECT rect{}; GetWindowRect(trigger, &rect);
    const auto command = menu.Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTALIGN | MENU_TRACK_RIGHTBUTTON,
        rect.right, rect.bottom, panel->HWindow, &rect);
    // Track pumps messages. Apply only to the same live Tree incarnation, and
    // never restore focus into a replacement tab or another foreground window.
    if (State->Endpoint(panel) != endpoint || panel->Tabs.ActiveTab().Role != TabRole::Tree || State->Protected() || State->Busy) return;
    if (command == 1 || command == 2) ChangeSort(panel, command == 1 ? stName : stTime, false);
    else if (command == 3 || command == 4)
    {
        if (auto* session = State->Find(panel))
        {
            const bool descending = command == 4;
            session->PendingSort.reset();
            State->ApplySort(*session, type, type == stTime ? descending != (Configuration.SortNewerOnTop != FALSE) : descending);
            State->Render(*session); session->NeedsRender = false; Layout(panel);
        }
    }
}
catch (const std::bad_alloc&)
{
    if (auto* session = State->Find(panel)) { session->Error = LoadStrW(IDS_TREE_LOWMEM); Layout(panel); }
}

bool CFolderTreeHost::IsTreeMode(CFilesWindow* panel, std::size_t index) const
{
    return index < panel->Tabs.Count() && static_cast<bool>(State->Pairs.PlanTreeExit(State->Handle(panel, index)));
}

unsigned CFolderTreeHost::ToggleLabelResource(CFilesWindow* panel, std::size_t index) const
{
    return IsTreeMode(panel, index) ? IDS_TREE_RETURN_FILES : IDS_TREE_TOGGLE;
}

bool CFolderTreeHost::Toggle(CFilesWindow* panel, std::size_t index)
try
{
    State->TraceToggle(L"request", panel, index);
    const auto reject = [&](const wchar_t* reason) { State->TraceToggle(reason, panel, index); return false; };
    if (State->Busy) return reject(L"busy");
    if (State->Protected()) return reject(L"protected");
    if (index >= panel->Tabs.Count()) return reject(L"missing-index");
    const auto origin = State->Handle(panel, index);
    for (auto* current : State->Panels) current->CaptureActiveTab();
    if (!State->Pairs.Resolve(origin)) return reject(L"stale-origin");
    index = panel->Tabs.IndexOf(origin.Id);
    const auto exit = State->Pairs.PlanTreeExit(origin);
    if (exit)
    {
        auto* owner = State->Panels[exit.Tree.Panel];
        auto* opposite = State->Panels[1 - exit.Tree.Panel];
        const auto ownerAt = owner->Tabs.IndexOf(exit.Tree.Id);
        const auto record = owner->Tabs.At(ownerAt);
        auto* session = State->Find(owner, record.Id);
        if (!session) return reject(L"missing-session");
        const auto* cursor = State->Cursor(*session);
        const auto selected = cursor ? cursor->Path : session->Model.Selected();
        const auto key = session->Key, lifetime = session->Lifetime;
        const auto epoch = State->IntentEpoch;
        tree::Request request{key, lifetime, 1, 0, selected, true, false, true};
        std::atomic<bool> cancelled{false};
        const auto listing = State->PanelReader->Read(request, cancelled);
        if (listing.Error != ERROR_SUCCESS || listing.Cancelled)
        {
            gPrompter->ShowError(LoadStrW(IDS_ERRORCHANGINGDIR), GetErrorTextOwned(listing.Cancelled ? ERROR_CANCELLED : listing.Error).c_str());
            return reject(L"exit-listing-failed");
        }
        if (State->IntentEpoch != epoch || State->Pairs.Resolve(exit.Tree) == nullptr) return reject(L"superseded-exit");
        const bool visible = owner->Tabs.ActiveTab().Id == exit.Tree.Id;
        const HWND treeFocus = State->Views[exit.Tree.Panel].Tree;
        const bool returnFocus = visible && State->Main.GetActivePanel() == owner && GetFocus() == treeFocus;
        auto staged = std::array<PanelTabSet, 2>{State->Panels[0]->Tabs, State->Panels[1]->Tabs};
        staged[exit.Tree.Panel].At(ownerAt).Primary = listing.Identity.Path;
        PanelTabPairs transaction(staged[0], staged[1]);
        if (transaction.LeaveTree(exit.Tree) != PairResult::Ok) return reject(L"exit-plan-refused");
        auto converted = staged[exit.Tree.Panel].At(ownerAt);
        converted.Dormant = !visible;
        const auto* peer = exit.Companion ? State->Pairs.Resolve(exit.Companion) : nullptr;
        const auto companion = peer ? std::optional<TabRecord>(*peer) : std::nullopt;
        {
            BusyGuard guard(State->Busy);
            ScopeExit restorePresentation{[&]() noexcept {
                if (visible)
                    try { owner->ApplyTabSettings(record, FALSE); } catch (...) {}
            }};
            if (visible)
            {
                owner->ApplyTabSettings(converted, FALSE);
                if (!State->Publish(owner, listing, !converted.ShowFolders, -1, nullptr, &converted))
                    return reject(L"exit-publication-failed");
            }
            staged[exit.Tree.Panel].At(ownerAt) = std::move(converted);
            if (visible) State->EndSearch(*session);
            State->Service.Cancel(key, lifetime);
            State->Sessions.erase(key);
            State->Panels[0]->Tabs = std::move(staged[0]);
            State->Panels[1]->Tabs = std::move(staged[1]);
            restorePresentation.Active = false;
            ++owner->ActionGeneration;
            State->RegisterSynchronization();
            Activated(owner); Activated(opposite); State->Changed();
        }
        if (exit.CleanupCompanion && companion)
        {
            auto at = opposite->Tabs.IndexOf(exit.Companion.Id);
            const auto runtime = opposite->TabRuntime.find(exit.Companion.Id);
            const bool parked = runtime != opposite->TabRuntime.end() && runtime->second.ParkedFS != nullptr;
            if (at != PanelTabSet::npos && !parked)
            {
                bool mayClose = true;
                if (opposite->Tabs.ActiveTab().Id == exit.Companion.Id)
                {
                    const auto previous = exit.ReturnTab ? opposite->Tabs.IndexOf(exit.ReturnTab.Id) : PanelTabSet::npos;
                    mayClose = previous != PanelTabSet::npos && opposite->Tabs.At(previous).Lifetime == exit.ReturnTab.Lifetime &&
                               opposite->SwitchToTab(previous);
                }
                at = opposite->Tabs.IndexOf(exit.Companion.Id);
                if (mayClose && at != PanelTabSet::npos)
                {
                    const auto& now = opposite->Tabs.At(at);
                    // Switching can pump backend callbacks. Revalidate the exact
                    // tab and user settings before using its normal close path.
                    if (now.Lifetime == exit.Companion.Lifetime && now.Kind == LocationKind::Disk && now.Role == TabRole::Browser &&
                        !now.Locked && !now.PairKey && now.Primary == companion->Primary && now.Title == companion->Title &&
                        now.LightColor == companion->LightColor && now.DarkColor == companion->DarkColor &&
                        now.ViewTemplate == companion->ViewTemplate && now.SortType == companion->SortType &&
                        now.ReverseSort == companion->ReverseSort && now.FilterEnabled == companion->FilterEnabled &&
                        now.Filter == companion->Filter && now.ShowFolders == companion->ShowFolders)
                        opposite->CloseTab(at);
                }
            }
        }
        // Hiding the Tree control can clear keyboard focus before Activated()
        // can recognize it. Restore only that initiating Files panel, while no
        // different control/window has taken focus during callback-capable work.
        if (returnFocus && State->Main.GetActivePanel() == owner && owner->Tabs.ActiveTab().Id == exit.Tree.Id &&
            GetForegroundWindow() == State->Main.HWindow)
        {
            const HWND focus = GetFocus();
            if (!focus || focus == treeFocus || focus == owner->HWindow || focus == State->Main.HWindow)
                SetFocus(owner->GetListBoxHWND());
        }
        State->TraceToggle(L"left-tree", panel, index);
        return true;
    }
    const auto record = panel->Tabs.At(index);
    if (record.Role == TabRole::OwnedFiles) return reject(L"owned-files");
    if (record.Kind != LocationKind::Disk || !tree::IsLocalTreeLocation(record.Primary)) return reject(L"unsupported-location");

    BusyGuard guard(State->Busy);
    for (auto* p : State->Panels) p->CaptureActiveTab();
    auto* opposite = State->Panels[1 - State->Side(panel)];
    if (!State->Prepare(opposite) || (index != panel->Tabs.Active() && !State->Prepare(panel))) { State->CancelPrepared(); return reject(L"prepare-backend-failed"); }
    Implementation::Transaction transaction(*State);
    const auto oldA = panel->Tabs.ActiveTab().Id, oldB = opposite->Tabs.ActiveTab().Id;
    const auto result = State->Pairs.Convert(State->Handle(panel, index), nullptr, Configuration.TreeFilesShowFolders != FALSE);
    if (result != PairResult::Ok) { State->CancelPrepared(); State->Fail(result); return reject(L"conversion-refused"); }
    transaction.Changed = true;
    const auto ownerIndex = panel->Tabs.IndexOf(record.Id);
    const auto mate = State->Pairs.Mate(State->Handle(panel, ownerIndex));
    State->Find(panel, record.Id);
    panel->Tabs.Activate(panel->Tabs.IndexOf(oldA)); opposite->Tabs.Activate(opposite->Tabs.IndexOf(oldB));
    const auto ownerSide = State->Side(panel);
    std::uint32_t targets[2]; targets[ownerSide] = record.Id; targets[1 - ownerSide] = mate.Id;
    const bool okB = State->SwitchTargets(targets[0], targets[1], ownerSide == 0 && oldA == record.Id, ownerSide == 1 && oldA == record.Id);
    if (!okB) transaction.Restore();
    transaction.Changed = false;
    Activated(panel); Activated(opposite);
    State->Changed();
    State->TraceToggle(okB ? L"entered-tree" : L"switch-targets-failed", panel, index);
    return okB;
}
catch (const std::bad_alloc&)
{
    State->TraceToggle(L"allocation-failed", panel, index);
    State->CancelPrepared();
    State->Fail(PairResult::NoMemory);
    return false;
}

bool CFolderTreeHost::Duplicate(CFilesWindow*, std::size_t) { return false; }

bool CFolderTreeHost::Close(CFilesWindow* panel, std::size_t index)
{
    if (State->Busy || State->Protected()) return true;
    return false; // ordinary native close checks run before the coordinator prunes the endpoint
}

bool CFolderTreeHost::Reopen(CFilesWindow*) { return false; }

void CFolderTreeHost::Activated(CFilesWindow* panel)
{
    State->RegisterSynchronization();
    panel->Tabs.RecordCommittedActivation();
    auto* session = State->Find(panel);
    if (session)
    {
        if (panel->Tabs.ActiveTab().Role == TabRole::Tree) panel->StatusLine->SetText(session->Model.Selected().c_str());
        if (panel->Tabs.ActiveTab().Role == TabRole::Tree)
        {
            if (session->NeedsRender || State->Views[State->Side(panel)].Pair != session->Key)
            {
                session->NeedsRender = false;
                State->Render(*session);
            }
        }
        else if (session->Accepted && !session->FilesPublished) State->Publish(panel, *session->Accepted);
    }
    Layout(panel);
    if (State->Main.GetActivePanel() == panel)
    {
        const HWND focus = GetFocus();
        const auto& view = State->Views[State->Side(panel)];
        if (focus == panel->ListBox->HWindow || (view.Tree && focus == view.Tree)) SetFocus(panel->GetListBoxHWND());
    }
}

bool CFolderTreeHost::NavigateFilesDisk(CFilesWindow* panel, const std::wstring& input, int top, const wchar_t* focus)
{
    if (State->Protected()) return false;
    std::wstring path = input; int error = 0;
    if (!SalGetFullNameW(path, &error, panel->GetPathW())) return false;
    std::atomic<bool> cancelled{false};
    tree::Request request{0, 0, 0, 0, path, true, false, true};
    const auto listing = State->PanelReader->Read(request, cancelled);
    if (listing.Error != ERROR_SUCCESS)
    {
        if (!State->ApplyingSynchronization) gPrompter->ShowError(LoadStrW(IDS_ERRORCHANGINGDIR), GetErrorTextOwned(listing.Error).c_str());
        return false;
    }
    if (!NavigationCurrent(panel)) return false;
    panel->RefreshPathHistoryData();
    return State->Publish(panel, listing, !panel->ShowFoldersInPanel, top, focus, nullptr, true);
}

bool CFolderTreeHost::Navigate(CFilesWindow* panel, const std::wstring& input, bool immediate,
    int suggestedTopIndex, const wchar_t* suggestedFocusName)
{
    auto* session = State->Find(panel);
    if (!session || State->Busy || State->Protected()) return false;
    std::wstring path;
    path = input;
    int error = 0;
    if (!SalGetFullNameW(path, &error, panel->GetPathW())) return false;
    path = tree::Normalize(path);
    if (path.empty() || !tree::IsLocalTreeLocation(path)) return false;
    // Explicit navigation (including synchronous SDK callers) validates the
    // requested folder before reporting success. Tree cursor following stays async.
    std::atomic<bool> cancel{false};
    tree::Request request{session->Key, session->Lifetime, 0, 0, path, true, false, false, true};
    auto listing = State->Reader->Read(request, cancel);
    if (listing.Error != ERROR_SUCCESS)
    {
        if (!State->ApplyingSynchronization)
            gPrompter->ShowError(LoadStrW(IDS_ERRORCHANGINGDIR), GetErrorTextOwned(listing.Error).c_str());
        return false;
    }
    if (!NavigationCurrent(panel)) return false;
    // Tree owns only its selected path. The validated listing never enters the
    // hidden flat panel or its file selection/focus state.
    auto history = panel->PathHistory->PreparePath(0, path.c_str(), nullptr);
    const BOOL stagingBefore = panel->StagingPathChange;
    panel->StagingPathChange = TRUE;
    ScopeExit staging{[&]() noexcept { panel->StagingPathChange = stagingBefore; }};
    State->Select(*session, path, immediate);
    panel->PathHistory->CommitPreparedPath(std::move(history));
    return true;
}

bool CFolderTreeHost::OpenOrdinary(CFilesWindow* panel, const std::function<bool()>& action)
{
    if (State->Protected()) return false;
    if (State->Busy || panel->Tabs.IsFull()) { State->Fail(PairResult::Full); return false; }
    const auto original = panel->Tabs.ActiveTab().Id;
    panel->CaptureActiveTab();
    auto record = panel->Tabs.ActiveTab();
    record.Title.clear(); record.FocusedName.clear(); record.SelectedNames.clear(); record.TopIndex = 0;
    ClearColors(record);
    const auto at = panel->Tabs.InsertAfterActive(record, Configuration.TabsOpenAtEnd != FALSE);
    if (at == PanelTabSet::npos) return false;
    const auto candidate = panel->Tabs.At(at).Id;
    bool entered;
    {
        BusyGuard busy(State->Busy);
        BusyGuard empty(State->OpeningOrdinary);
        entered = panel->SwitchToTab(at, TRUE) != FALSE;
    }
    if (entered && action()) { Activated(panel); State->Changed(); return true; }
    if (panel->Tabs.ActiveTab().Id == original || panel->SwitchToTab(panel->Tabs.IndexOf(original)))
    {
        DropRuntime(panel, candidate);
        panel->Tabs.Discard(panel->Tabs.IndexOf(candidate));
    }
    State->Changed();
    return false;
}

bool CFolderTreeHost::Refresh(CFilesWindow* panel)
{
    auto* session = State->Find(panel);
    if (!session)
    {
        // The synchronization coordinator owns this endpoint's next read. A
        // passive refresh of the old folder (e.g. after rename HandsOff) must not
        // recover to its parent and publish a newer reverse navigation intent.
        const auto* endpoint = State->Synchronization.Find(State->Endpoint(panel));
        return !panel->SwitchingTab && endpoint && (endpoint->HasActiveReadDemand() || endpoint->HasFailedListing());
    }
    if (State->Protected() || session->Owner->Tabs.ActiveTab().Id != session->OwnerId)
    {
        session->NeedsRefresh = true;
        return true;
    }
    session->NeedsRefresh = false;
    State->Service.Cancel(session->Key, session->Lifetime);
    session->LoadingBranches.clear();
    session->BranchError.clear();
    State->ApplySort(*session, panel->Tabs.ActiveTab().SortType, panel->Tabs.ActiveTab().ReverseSort);
    session->Model.DirtyAll();
    State->Select(*session, session->Model.Selected(), true, false, false, session->Search.Active);
    return true;
}

void CFolderTreeHost::PollSynchronization()
{
    // A lost completion invalidates every admitted/deferred transport attempt.
    // Retire before Drain or Submit so late cancelled results cannot erase Retry.
    if (State->PanelService.TakeDeliveryFailure()) State->FailPanelReads();
    if (State->Busy || State->Protected() || State->ApplyingSynchronization) return;
    for (auto* panel : State->Panels) if (panel->PathNavigationDepth || panel->SwitchingTab) return;
    State->RegisterSynchronization();
    auto publish = [&](const PanelReadCoordinator::Attempt& attempt, tree::Listing& listing) {
        if (!PanelReadCoordinator::Matches(attempt, listing, State->Synchronization)) return;
        const auto& request = attempt.Token;
        if (listing.Cancelled || listing.Error != ERROR_SUCCESS)
        {
            State->Synchronization.Fail(request, listing.Error == ERROR_NOT_ENOUGH_MEMORY ?
                SynchronizationFailure::NoMemory : SynchronizationFailure::Unavailable, listing.Error);
            State->SyncJobs.Retire(attempt); return;
        }
        auto* panel = State->Panels[request.Receiver.Container];
        if (panel->Tabs.ActiveTab().Id != request.Receiver.Tab || !panel->Is(ptDisk))
        { State->SyncReady[request.Receiver] = {attempt, std::move(listing)}; return; }
        Implementation::SynchronizationScope applying(*State, panel);
        PanelLocation actual{LocationKind::Disk, listing.Identity.Path, {}};
        panel->RefreshPathHistoryData();
        if (State->Publish(panel, listing, !panel->ShowFoldersInPanel))
            State->Synchronization.Acknowledge(request, std::move(actual));
        else State->Synchronization.Fail(request, SynchronizationFailure::Rejected);
        State->SyncJobs.Retire(attempt);
    };
    for (auto& listing : State->PanelService.Drain())
    {
        const auto* found = State->SyncJobs.Match(listing, State->Synchronization);
        if (!found) { State->SyncJobs.RejectMalformed(listing, State->Synchronization); continue; }
        const auto attempt = *found;
        publish(attempt, listing);
    }
    for (const auto endpoint : State->Registered)
    {
        const auto request = State->Synchronization.Due(endpoint, Now());
        if (!request) continue;
        auto* panel = State->Panels[endpoint.Container];
        if (panel->Tabs.ActiveTab().Id != endpoint.Tab) continue;
        const auto authorization = State->ExplicitRetries.find(endpoint);
        const bool interactive = authorization != State->ExplicitRetries.end() &&
            State->Synchronization.Current(authorization->second) && authorization->second.Generation == request->Generation;
        if (authorization != State->ExplicitRetries.end()) State->ExplicitRetries.erase(authorization);
        if (panel->Tabs.ActiveTab().Role == TabRole::Tree)
        {
            Implementation::SynchronizationScope applying(*State, panel);
            const bool ok = request->Location.Kind == LocationKind::Disk && Navigate(panel, request->Location.Primary);
            if (ok)
            {
                auto actual = State->Location(panel->Tabs.ActiveTab());
                const auto* session = State->Find(panel);
                const auto requestedNode = session ? session->Model.FindPath(request->Location.Primary) : 0;
                const bool equivalent = requestedNode && requestedNode == session->Model.FindPath(actual.Primary);
                if (!State->Synchronization.Acknowledge(*request, std::move(actual), equivalent))
                    State->Synchronization.Fail(*request, SynchronizationFailure::Rejected);
            }
            else State->Synchronization.Fail(*request, SynchronizationFailure::Unavailable);
        }
        else if (request->Location.Kind == LocationKind::Disk && panel->Is(ptDisk))
        {
            const auto ready = State->SyncReady.find(endpoint);
            if (ready != State->SyncReady.end())
            {
                auto deferred = std::move(ready->second); State->SyncReady.erase(ready);
                if (PanelReadCoordinator::Matches(deferred.Attempt, deferred.Listing, State->Synchronization))
                { publish(deferred.Attempt, deferred.Listing); continue; }
            }
            if (State->SyncJobs.For(endpoint)) continue;
            // Prepare owns the full token before queue admission. Every attempt,
            // including Retry, gets a fresh dispatch even if its demand is equal.
            try
            {
                const auto attempt = State->SyncJobs.Prepare(*request);
                if (!attempt) { State->Synchronization.Fail(*request, SynchronizationFailure::NoMemory); continue; }
                try
                {
                    if (!State->PanelService.Submit(attempt->Work())) State->SyncJobs.Retire(*attempt);
                }
                catch (...) { State->SyncJobs.Retire(*attempt); throw; }
            }
            catch (const std::bad_alloc&) { State->Synchronization.Fail(*request, SynchronizationFailure::NoMemory); }
        }
        else if (interactive)
        {
            Implementation::SynchronizationScope applying(*State, panel);
            const BOOL strictBefore = panel->StrictPathNavigation; panel->StrictPathNavigation = TRUE;
            ScopeExit strict{[&]() noexcept { panel->StrictPathNavigation = strictBefore; }};
            int reason = CHPPFR_CANNOTCLOSEPATH; bool ok = false;
            const auto& location = request->Location;
            if (location.Kind == LocationKind::Disk) ok = panel->ChangePathToDisk(panel->HWindow, location.Primary.c_str(), -1, nullptr, nullptr, TRUE, FALSE, FALSE, &reason) != FALSE;
            else if (location.Kind == LocationKind::Archive) ok = panel->ChangePathToArchive(location.Primary.c_str(), location.Secondary.c_str(), -1, nullptr, FALSE, nullptr, TRUE, &reason) != FALSE;
            else if (location.Kind == LocationKind::PluginFS) ok = panel->ChangePathToPluginFS(location.Primary.c_str(), location.Secondary.c_str(), -1, nullptr, FALSE, 3, nullptr, TRUE, &reason) != FALSE;
            panel->CaptureActiveTab(FALSE);
            if (ok && reason == CHPPFR_SUCCESS && SameNavigationLocation(State->Location(panel->Tabs.ActiveTab()), location))
                State->Synchronization.Acknowledge(*request, State->Location(panel->Tabs.ActiveTab()));
            else State->Synchronization.Fail(*request, SynchronizationFailure::Rejected);
        }
        else State->Synchronization.Fail(*request, SynchronizationFailure::InteractionRequired);
    }
    if (State->CaptureSynchronization())
        for (auto* panel : State->Panels) { panel->RepaintTabStrip(); Layout(panel); }
}

void CFolderTreeHost::Poll()
try
{
    if (State->Closed) return;
    if (State->Main.NamedActions && State->Main.NamedActions->OwnsPaletteFocus())
        return;
    for (auto* panel : State->Panels)
        if (Typing(panel) && panel->TabStrip && GetDlgItem(panel->TabStrip->HWindow, IDC_TREE_SORT) &&
            GetFocus() == GetDlgItem(panel->TabStrip->HWindow, IDC_TREE_SORT))
            return; // includes the mouse-down/up interval before the sort menu opens
    State->DrainDestinations();
    if ((State->Busy && !State->Protected()) || State->ApplyingSynchronization || State->Polling || StopRefresh || SnooperSuspended) return;
    BusyGuard poll(State->Polling);
    State->RegisterSynchronization();
    // Native synchronous callbacks may deliver typing while the linked panel is
    // publishing. Replay owned inputs in order once that transaction is complete.
    std::vector<std::pair<std::uint64_t, std::uint64_t>> pendingTyping;
    if (!State->Busy && !State->Protected())
        for (const auto& entry : State->Sessions)
            if (!entry.second->PendingTyping.empty()) pendingTyping.emplace_back(entry.first, entry.second->Lifetime);
    for (const auto& pending : pendingTyping)
    {
        const auto found = State->Sessions.find(pending.first);
        if (found == State->Sessions.end() || found->second->Lifetime != pending.second) continue;
        auto& session = *found->second;
        auto input = std::move(session.PendingTyping);
        session.PendingTyping.clear();
        BusyGuard replay(session.ReplayingTyping);
        for (const auto& event : input)
        {
            const auto& tab = session.Owner->Tabs.ActiveTab();
            if (tab.Role != TabRole::Tree || tab.Id != session.OwnerId || tab.Lifetime != session.Lifetime) break;
            const auto* link = State->Synchronization.LinkFor(State->Endpoint(session.Owner, session.OwnerId));
            if (link && link->Sequence > event.Sequence)
            {
                State->EndSearch(session);
                continue; // a newer committed navigation supersedes this input
            }
            session.SearchSequence = event.Sequence;
            if (event.Command) TypingCommandInput(session.Owner, event.Command, event.Sequence);
            else TypeInput(session.Owner, event.Text, event.Sequence);
        }
    }
    State->RegisterSynchronization();
    for (auto& entry : State->Sessions)
    {
        auto& session = *entry.second;
        const auto* link = State->Synchronization.LinkFor(State->Endpoint(session.Owner, session.OwnerId));
        if (session.Search.Active && link && link->Sequence > session.SearchSequence)
            State->EndSearch(session);
    }
    PollSynchronization();
    if (!State->Protected())
    {
        if (const auto closing = std::exchange(State->DeferredClose, 0u))
        {
            PostMessage(State->Main.HWindow, closing, State->DeferredCloseLow, State->DeferredCloseHigh);
            return;
        }
        const auto drives = std::exchange(State->DeferredDrives, 0u);
        if (drives) DeviceChanged(drives);
        for (auto& item : State->Sessions)
            if (item.second->NeedsRefresh && item.second->Owner->Tabs.ActiveTab().Id == item.second->OwnerId)
                Refresh(item.second->Owner);
    }
    if (!State->Protected() && State->DeferredLayout)
    {
        State->DeferredLayout = false;
        for (auto* panel : State->Panels) Layout(panel);
    }
    const bool treeDeliveryFailed = State->Service.TakeDeliveryFailure();
    if (treeDeliveryFailed)
        for (auto& item : State->Sessions)
        {
            item.second->Follow.Stop(); item.second->Validation.Stop();
            item.second->LoadingBranches.clear();
            item.second->Error = LoadStrW(IDS_TREE_LOWMEM);
            State->Service.Cancel(item.second->Key, item.second->Lifetime);
        }
    auto results = State->Service.Drain();
    if (treeDeliveryFailed) { results.clear(); State->DeferredResults.clear(); }
    if (!State->Protected() && !State->DeferredResults.empty())
    {
        for (auto& deferred : State->DeferredResults) results.push_back(std::move(deferred));
        State->DeferredResults.clear();
    }
    for (auto& result : results)
    {
        const auto found = State->Sessions.find(result.Identity.Pair);
        if (found == State->Sessions.end() || found->second->Lifetime != result.Identity.Lifetime) continue;
        auto& session = *found->second;
        if (State->Protected())
        {
            const auto& view = State->Views[State->Side(session.Owner)];
            const auto* node = session.Model.Find(result.Identity.Branch);
            const auto native = view.Items.find(result.Identity.Branch);
            const bool hover = !result.Identity.Files && node && !node->Loaded && node->Children.empty() && node->Expanded &&
                view.Pair == session.Key && native != view.Items.end() && native->second == view.HoverItem;
            if (!hover)
            {
                auto& deferred = State->DeferredResults;
                auto previous = std::find_if(deferred.begin(), deferred.end(), [&](const auto& value) {
                    return value.Identity.Pair == result.Identity.Pair && value.Identity.Lifetime == result.Identity.Lifetime &&
                        value.Identity.Files == result.Identity.Files && value.Identity.Branch == result.Identity.Branch;
                });
                if (previous == deferred.end()) deferred.push_back(std::move(result));
                else if (previous->Identity.Generation <= result.Identity.Generation) *previous = std::move(result);
                continue;
            }
        }
        if (result.Identity.Files)
        {
            State->UpdateValidationContext(session);
            const auto outcome = session.Validation.Complete(result, Now());
            if (outcome == tree::TreeSelectionValidation::Outcome::Stale)
                continue;
            if (outcome == tree::TreeSelectionValidation::Outcome::Recovered)
            {
                if (sally::commands::TraceFocusEnabled())
                    sally::commands::TraceFocus(L"tree validation recovery " + session.Model.Selected() + L" -> " + result.Identity.Path);
                State->Select(session, result.Identity.Path, true, true);
            }
            else if (outcome == tree::TreeSelectionValidation::Outcome::Failed)
                session.Error = result.Identity.Path + L": " + GetErrorTextOwned(result.Error);
            else if (outcome == tree::TreeSelectionValidation::Outcome::Healthy) session.Error.clear();
            Layout(session.Owner);
        }
        else
        {
            const auto loading = session.LoadingBranches.find(result.Identity.Branch);
            if (loading != session.LoadingBranches.end() && loading->second == result.Identity.Generation)
                session.LoadingBranches.erase(loading);
            if (session.Model.Complete(result, Configuration.NotHiddenSystemFiles != FALSE, RegSetStrICmpW))
            {
                for (auto pending = session.LoadingBranches.begin(); pending != session.LoadingBranches.end();)
                {
                    const auto* node = session.Model.Find(pending->first);
                    if (!node || node->Generation != pending->second) pending = session.LoadingBranches.erase(pending);
                    else ++pending;
                }
                if (session.Model.Selected() != session.Follow.Desired())
                    State->Select(session, session.Model.Selected(), true, session.Follow.IsRecovering(), false);
                if (result.Error != ERROR_SUCCESS && !result.Cancelled &&
                    session.BranchEpochs[result.Identity.Branch] == session.SelectionEpoch)
                    session.BranchError = result.Identity.Path + L": " + GetErrorTextOwned(result.Error);
                State->Render(session);
                Layout(session.Owner); Layout(session.Files);
            }
        }
    }
    for (auto& item : State->Sessions)
    {
        auto& session = *item.second;
        if (!State->Protected())
        {
            if (const auto pending = std::exchange(session.PendingSort, std::nullopt))
            {
                State->ApplySort(session, pending->first, pending->second);
            }
            const auto at = session.Owner->Tabs.IndexOf(session.OwnerId);
            if (at != PanelTabSet::npos)
            {
                const auto& record = session.Owner->Tabs.At(at);
                if (session.Model.Sorting() != TreeOrder(record.SortType, record.ReverseSort))
                    State->ApplySort(session, record.SortType, record.ReverseSort);
            }
        }
        if (session.NeedsRender && !State->Protected()) { session.NeedsRender = false; State->Render(session); Layout(session.Owner); }
        State->UpdateValidationContext(session);
        if (!State->Protected())
            if (auto request = session.Validation.Due(Now()))
                if (State->Service.Submit(*request)) session.Validation.Started(*request);
        if (!State->Protected() && session.Owner->Tabs.ActiveTab().Id == session.OwnerId)
            for (const auto id : session.Model.BranchDemand()) State->Branch(session, id);
    }
}
catch (const std::bad_alloc&)
{
    State->FailPanelReads();
    State->DeferredResults.clear();
    for (auto& item : State->Sessions)
    {
        auto& session = *item.second;
        session.Validation.Stop();
        session.PendingSort.reset();
        session.LoadingBranches.clear(); session.BranchEpochs.clear();
        session.Follow.Stop();
        State->Service.Cancel(session.Key, session.Lifetime);
        try { session.Error = LoadStrW(IDS_TREE_LOWMEM); Layout(session.Owner); Layout(session.Files); } catch (...) {}
    }
}

void CFolderTreeHost::Layout(CFilesWindow* panel)
{
    // A loading/error notice must not move a physical hovered row while OLE
    // still uses the cursor position as its destination.
    if (State->Protected()) { State->DeferredLayout = true; return; }
    auto& view = State->Views[State->Side(panel)];
    const bool treeMode = panel->Tabs.ActiveTab().Role == TabRole::Tree;
    if (treeMode) State->EnsureView(panel);
    if (!panel->ListBox || !panel->ListBox->HWindow) return;
    RECT rect;
    GetClientRect(panel->HWindow, &rect);
    rect.top = panel->GetTabStripHeight() + (panel->DirectoryLine->HWindow ? panel->DirectoryLine->GetNeededHeight() : 3);
    if (panel->StatusLine->HWindow) rect.bottom -= panel->StatusLine->GetNeededHeight();
    view.Sort = panel->TabStrip ? GetDlgItem(panel->TabStrip->HWindow, IDC_TREE_SORT) : nullptr;
    if (view.Tree && reinterpret_cast<HFONT>(SendMessage(view.Tree, WM_GETFONT, 0, 0)) != EnvFont)
        SendMessage(view.Tree, WM_SETFONT, reinterpret_cast<WPARAM>(EnvFont), TRUE);
    if (treeMode && panel->TabStrip && panel->TabStrip->HWindow)
    {
        if (!IsWindow(view.Sort))
        {
            if (IsWindow(view.SortTip)) DestroyWindow(view.SortTip);
            view.Sort = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 0, 0, panel->TabStrip->HWindow, reinterpret_cast<HMENU>(IDC_TREE_SORT), HInstance, nullptr);
            view.SortTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, panel->HWindow, nullptr, HInstance, nullptr);
            TOOLINFOW tip{}; tip.cbSize = sizeof(tip); tip.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            tip.hwnd = panel->TabStrip->HWindow; tip.uId = reinterpret_cast<UINT_PTR>(view.Sort); tip.lpszText = const_cast<wchar_t*>(L"");
            SendMessageW(view.SortTip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tip));
            SendMessageW(view.SortTip, TTM_SETMAXTIPWIDTH, 0, 600);
            SendMessage(view.Sort, WM_SETFONT, reinterpret_cast<WPARAM>(EnvFont), FALSE);
        }
        const auto& record = panel->Tabs.ActiveTab();
        const auto order = TreeOrder(record.SortType, record.ReverseSort);
        const bool modified = order.Key == tree::SortKey::Modified;
        const std::wstring direction = LoadStrW(modified ? (order.Descending ? IDS_TREE_SORT_NEWEST : IDS_TREE_SORT_OLDEST) :
            (order.Descending ? IDS_TREE_SORT_ZA : IDS_TREE_SORT_AZ));
        const std::wstring criterion = LoadStrW(modified ? IDS_TREE_SORT_DATE : IDS_COLUMN_NAME_NAME);
        view.SortDescription = FormatStrW(LoadStrW(IDS_TREE_SORT_HINT), criterion.c_str(), direction.c_str());
        auto label = std::wstring(LoadStrW(modified ? IDS_TREE_SORT_MODIFIED : IDS_COLUMN_NAME_NAME));
        label += order.Descending ? L" \u2193" : L" \u2191";
        SetWindowTextW(view.Sort, label.c_str()); // accessible text; the badge draws A/calendar plus its arrow
        const auto badge = panel->TabStrip->TreeSortBounds();
        MoveWindow(view.Sort, badge.left, badge.top, (std::max)(0L, badge.right - badge.left), (std::max)(0L, badge.bottom - badge.top), TRUE);
        TOOLINFOW tip{}; tip.cbSize = sizeof(tip); tip.hwnd = panel->TabStrip->HWindow;
        tip.uId = reinterpret_cast<UINT_PTR>(view.Sort); tip.lpszText = view.SortDescription.data();
        SendMessageW(view.SortTip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&tip));
        ShowWindow(view.Sort, badge.right > badge.left ? SW_SHOWNA : SW_HIDE);
    }
    else if (IsWindow(view.Sort)) ShowWindow(view.Sort, SW_HIDE);
    if (view.Tree)
    {
        MoveWindow(view.Tree, rect.left, rect.top, rect.right - rect.left, (std::max)(0L, rect.bottom - rect.top), TRUE);
        ShowWindow(view.Tree, treeMode ? SW_SHOWNA : SW_HIDE);
    }
    const auto endpoint = State->Endpoint(panel);
    const auto* failedEndpoint = State->Synchronization.Find(endpoint);
    const auto failedState = failedEndpoint ? *failedEndpoint : SynchronizationEndpoint{};
    const auto* failed = &failedState;
    const auto* currentLink = State->Synchronization.LinkFor(endpoint);
    const bool error = !treeMode && currentLink && failed->HasFailedListing();
    const bool wasError = view.ErrorShowing;
    const bool errorFocus = view.ErrorPane && (GetFocus() == view.ErrorPane || IsChild(view.ErrorPane, GetFocus()));
    const auto linkState = currentLink ? *currentLink : SynchronizationLink{};
    const auto* link = &linkState;
    const bool frameChanged = error && (!view.ErrorRequest || view.ErrorRequest->Receiver != endpoint ||
        view.ErrorRequest->Generation != failed->Generation || view.ErrorRequest->Sequence != link->Sequence);
    if (wasError != error || frameChanged)
    {
        ++panel->ActionGeneration;
        auto changed = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(panel->HWindow));
        IdleRefreshStates = TRUE;
        IdleCheckClipboard = TRUE;
        if (error && panel->QuickSearchMode) panel->EndQuickSearch();
    }
    view.ErrorShowing = error;
    if (error)
    {
        view.ErrorRequest = SynchronizationRequest{endpoint, link->Key, link->Lifetime, link->Sequence, failed->Generation, *failed->Desired};
        if (!IsWindow(view.ErrorPane))
        {
            view.ErrorPane = CreateWindowExW(WS_EX_CONTROLPARENT, L"STATIC", L"", WS_CHILD | WS_TABSTOP | WS_CLIPCHILDREN,
                0,0,0,0,panel->HWindow,reinterpret_cast<HMENU>(IDC_SYNC_ERROR_PANE),HInstance,nullptr);
            SetWindowSubclass(view.ErrorPane, SynchronizationErrorProc, 1, reinterpret_cast<DWORD_PTR>(panel));
            auto text = [&](unsigned id, DWORD style) { return CreateWindowExW(0,L"STATIC",L"",WS_CHILD | WS_VISIBLE | SS_NOPREFIX | style,
                0,0,0,0,view.ErrorPane,reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),HInstance,nullptr); };
            view.ErrorHeading = text(IDC_SYNC_ERROR_HEADING, SS_LEFT);
            view.ErrorPath = text(IDC_SYNC_ERROR_PATH, SS_PATHELLIPSIS);
            view.ErrorReason = text(IDC_SYNC_ERROR_REASON, SS_LEFT);
            auto button = [&](unsigned id) {
                const auto control = CreateWindowExW(0,L"BUTTON",L"",WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | BS_MULTILINE,
                    0,0,0,0,view.ErrorPane,reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),HInstance,nullptr);
                SetWindowSubclass(control, SynchronizationErrorProc, 1, reinterpret_cast<DWORD_PTR>(panel)); return control;
            };
            view.ErrorRetry = button(IDC_SYNC_ERROR_RETRY); view.ErrorReturn = button(IDC_SYNC_ERROR_RETURN);
            view.ErrorTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, view.ErrorPane, nullptr, HInstance, nullptr);
            TOOLINFOW tip{}; tip.cbSize = sizeof(tip); tip.hwnd = view.ErrorPane;
            tip.uId = reinterpret_cast<UINT_PTR>(view.ErrorReturn); tip.uFlags = TTF_IDISHWND | TTF_SUBCLASS; tip.lpszText = const_cast<wchar_t*>(L"");
            SendMessageW(view.ErrorTip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tip));
            DarkMode_ApplyListTreeThemeRecursive(view.ErrorPane);
        }
        TabRecord requested; requested.Kind = LocationKind::Disk; requested.Primary = failed->Desired->Primary;
        const auto heading = FormatStrW(LoadStrW(IDS_SYNC_FAILED_HEADING), DisplayTitle(requested).c_str());
        auto reason = failed->ReadError ? GetErrorTextOwned(failed->ReadError) :
            std::wstring(LoadStrW(failed->Failure == SynchronizationFailure::NoMemory ? IDS_TREE_LOWMEM : failed->Failure == SynchronizationFailure::Rejected ? IDS_SYNC_REASON_REJECTED : IDS_SYNC_REASON_UNAVAILABLE));
        if (failed->State == SynchronizationState::Following)
            reason = FormatStrW(LoadStrW(IDS_TREE_LOADING), failed->Desired->Primary.c_str());
        while (!reason.empty() && (reason.back() == L'\r' || reason.back() == L'\n')) reason.pop_back();
        const auto back = FormatStrW(LoadStrW(IDS_SYNC_RETURN_FOLDER), DisplayTitle(panel->Tabs.ActiveTab()).c_str());
        std::wstring buttonBack;
        for (auto ch : back) { if (ch == L'&') buttonBack += L'&'; buttonBack += ch; }
        SetWindowTextW(view.ErrorHeading, heading.c_str()); SetWindowTextW(view.ErrorPath, failed->Desired->Primary.c_str());
        SetWindowTextW(view.ErrorReason, reason.c_str()); SetWindowTextW(view.ErrorRetry, LoadStrW(IDS_TREE_RETRY)); SetWindowTextW(view.ErrorReturn, buttonBack.c_str());
        for (auto control : {view.ErrorHeading,view.ErrorPath,view.ErrorReason,view.ErrorRetry,view.ErrorReturn})
            SendMessage(control,WM_SETFONT,reinterpret_cast<WPARAM>(EnvFont),TRUE);
        const bool retryEnabled = CanRetrySynchronization(panel,panel->Tabs.ActiveTab().Id,false);
        const bool retryFocused = GetFocus() == view.ErrorRetry;
        EnableWindow(view.ErrorRetry, retryEnabled);
        if (retryFocused && !retryEnabled) SetFocus(view.ErrorReturn);
        MoveWindow(view.ErrorPane, rect.left, rect.top, rect.right-rect.left, (std::max)(0L,rect.bottom-rect.top),TRUE);
        HDC dc = GetDC(view.ErrorPane);
        if (dc)
        {
            const auto font = SelectObject(dc,EnvFont);
            const int gap = (std::max)(8,EnvFontCharHeight/2), margin = gap*2;
            const int width = (std::max)(0,(std::min)(static_cast<int>(rect.right-rect.left)-2*margin,EnvFontCharHeight*32));
            const int x = (static_cast<int>(rect.right-rect.left)-width)/2;
            auto height = [&](const std::wstring& value) { RECT r{0,0,width,0}; DrawTextW(dc,value.c_str(),static_cast<int>(value.size()),&r,DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX); return static_cast<int>(r.bottom)+4; };
            const int h1=height(heading),hp=EnvFontCharHeight+6,h2=height(reason);
            SIZE retrySize{},backSize{}; GetTextExtentPoint32W(dc,LoadStrW(IDS_TREE_RETRY),static_cast<int>(wcslen(LoadStrW(IDS_TREE_RETRY))),&retrySize);
            GetTextExtentPoint32W(dc,back.c_str(),static_cast<int>(back.size()),&backSize);
            const int retryWidth=retrySize.cx+2*gap, backWidth=backSize.cx+2*gap;
            const bool stacked=retryWidth+backWidth+gap>width;
            const auto caption = stacked && backWidth > width ? std::wstring(LoadStrW(IDS_SYNC_RETURN)) : back;
            if (caption != back)
            {
                std::wstring escaped; for (auto ch : caption) { if (ch == L'&') escaped += L'&'; escaped += ch; }
                SetWindowTextW(view.ErrorReturn, escaped.c_str());
            }
            RECT buttonText{0,0,(std::max)(1,width-2*gap),0};
            DrawTextW(dc,caption.c_str(),static_cast<int>(caption.size()),&buttonText,DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
            const int hb = stacked ? (std::max)(EnvFontCharHeight+14,static_cast<int>(buttonText.bottom)+14) : EnvFontCharHeight+14;
            const int total=h1+hp+h2+4*gap+(stacked?2*hb+gap:hb);
            int y=(std::max)(0,(static_cast<int>(rect.bottom-rect.top)-total)/2);
            MoveWindow(view.ErrorHeading,x,y,width,h1,TRUE); y+=h1+gap;
            MoveWindow(view.ErrorPath,x,y,width,hp,TRUE); y+=hp+gap;
            MoveWindow(view.ErrorReason,x,y,width,h2,TRUE); y+=h2+2*gap;
            MoveWindow(view.ErrorRetry,x,y,stacked?width:retryWidth,hb,TRUE);
            MoveWindow(view.ErrorReturn,stacked?x:x+retryWidth+gap,stacked?y+hb+gap:y,stacked?width:backWidth,hb,TRUE);
            SelectObject(dc,font); ReleaseDC(view.ErrorPane,dc);
            view.ErrorReturnDescription = FormatStrW(LoadStrW(IDS_SYNC_RETURN_FOLDER), failed->Accepted.Primary.c_str());
            TOOLINFOW tip{}; tip.cbSize = sizeof(tip); tip.hwnd = view.ErrorPane;
            tip.uId = reinterpret_cast<UINT_PTR>(view.ErrorReturn); tip.lpszText = view.ErrorReturnDescription.data();
            SendMessageW(view.ErrorTip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&tip));
        }
        panel->DirectoryLine->SetText(failed->Desired->Primary.c_str());
        panel->StatusLine->SetText(reason.c_str());
        ShowWindow(view.ErrorPane,SW_SHOWNA);
    }
    else
    {
        view.ErrorRequest.reset();
        if (IsWindow(view.ErrorPane)) ShowWindow(view.ErrorPane,SW_HIDE);
        if (wasError) panel->DirectoryLineSetText();
    }
    MoveWindow(panel->ListBox->HWindow, rect.left, rect.top, rect.right - rect.left, (std::max)(0L, rect.bottom - rect.top), TRUE);
    EnableWindow(panel->ListBox->HWindow, !error);
    ShowWindow(panel->ListBox->HWindow, treeMode || error ? SW_HIDE : SW_SHOWNA);
    if ((errorFocus && !error) || (error && GetFocus() == panel->ListBox->HWindow))
        if (State->Main.GetActivePanel() == panel && GetForegroundWindow() == State->Main.HWindow) State->Main.FocusPanel(panel);
    if (wasError != error || frameChanged) State->Main.SetWindowTitle();
    panel->RepaintTabStrip();
    // Render always hands off to Layout. Consume reveal intent only after the
    // final geometry is installed, including a reused control's changed size.
    if (treeMode)
        if (auto* session = State->Find(panel)) State->ApplySelectionVisibility(*session);
    State->Caret(panel);
}

void CFolderTreeHost::DeviceChanged(unsigned driveMask)
{
    if (State->Protected()) { State->DeferredDrives |= driveMask; return; }
    if (State->Busy || State->Closed) return;
    for (const auto endpoint : State->Registered)
    {
        const auto* value = State->Synchronization.Find(endpoint);
        if (!value || value->State != SynchronizationState::Unavailable || !value->Desired || value->Desired->Kind != LocationKind::Disk) continue;
        const auto& path = value->Desired->Primary;
        if (path.size() > 1 && path[1] == L':')
        {
            const auto drive = towupper(path[0]);
            if (drive >= L'A' && drive <= L'Z' && (driveMask & (1u << (drive - L'A')))) State->Synchronization.Retry(endpoint, Now());
        }
    }
    for (auto& item : State->Sessions)
    {
        auto& session = *item.second;
        const auto root = tree::Root(session.Model.Selected());
        if (!root.empty() && (driveMask & (1u << (root[0] - L'A'))))
        {
            State->Service.Cancel(session.Key, session.Lifetime);
            session.LoadingBranches.clear(); session.Model.DirtyAll();
            session.BranchError.clear();
            State->Select(session, session.Model.Selected(), true, false, false);
        }
    }
}

HWND CFolderTreeHost::FocusWindow(CFilesWindow* panel) const
{
    const auto& view = State->Views[State->Side(panel)];
    if (HasErrorView(panel) && view.ErrorPane)
    {
        const auto focus = GetFocus();
        if (IsChild(view.ErrorPane, focus) && IsWindowEnabled(focus)) return focus;
        return IsWindowEnabled(view.ErrorRetry) ? view.ErrorRetry : view.ErrorReturn;
    }
    return panel->Tabs.ActiveTab().Role == TabRole::Tree ? view.Tree : nullptr;
}

bool CFolderTreeHost::Notify(CFilesWindow* panel, NMHDR* header, LRESULT& result)
{
    auto& view = State->Views[State->Side(panel)];
    if (!header || header->hwndFrom != view.Tree) return false;
    result = 0;
    if (State->Protected() && header->code == TVN_SELCHANGINGW) { result = TRUE; return true; }
    if (State->Protected() && header->code == TVN_ITEMEXPANDINGW)
    {
        const auto* change = reinterpret_cast<NMTREEVIEWW*>(header);
        if (!(change->action & TVE_EXPAND) || !view.HoverItem || change->itemNew.hItem != view.HoverItem || Now() - view.HoverSince < 700)
        { result = TRUE; return true; }
    }
    if (view.Rendering || (State->Protected() && header->code != TVN_ITEMEXPANDINGW) || (State->Busy && !(State->Protected() && header->code == TVN_ITEMEXPANDINGW))) return true;
    auto* session = State->Find(panel);
    if (!session) return true;
    if (header->code == TVN_BEGINDRAGW || header->code == TVN_BEGINRDRAGW)
    {
        const auto* change = reinterpret_cast<NMTREEVIEWW*>(header);
        const auto* node = session->Model.Find(static_cast<std::uint64_t>(change->itemNew.lParam));
        if (!node || node->Path == tree::Root(node->Path)) return true;
        const auto path = node->Path;
        // Shell data-object creation may pump COM/window messages too. Preserve
        // the native source item throughout setup, not only inside DoDragDrop.
        BusyGuard busy(State->Busy), drag(State->Dragging);
        State->UpdateDragGeometry();
        ScopeExit geometry{[&]() { State->Dragging = drag.Previous; State->UpdateDragGeometry(); }};
        ReleaseCapture(); // hand the TreeView's mouse tracking over to OLE
        if (sally::commands::TraceFocusEnabled()) sally::commands::TraceFocus(L"tree drag source=" + path);
        IDataObject* object = nullptr;
        if (SUCCEEDED(sally::clipboard::CreateShellSelectionDataObject(tree::Parent(path), {path}, &object)))
        {
            auto* source = new CImpIDropSource(FALSE);
            DWORD effect = DROPEFFECT_NONE;
            {
                auto* previousSource = DropSourcePanel;
                ScopeExit restoreSource{[&]() { DropSourcePanel = previousSource; }};
                DropSourcePanel = panel;
                if (sally::commands::TraceFocusEnabled()) sally::commands::TraceFocus(L"tree OLE entry mouse=" + std::to_wstring(GetAsyncKeyState(VK_LBUTTON) & 0x8000));
                const auto result = DoDragDrop(object, source, DROPEFFECT_COPY | DROPEFFECT_MOVE, &effect);
                if (sally::commands::TraceFocusEnabled()) sally::commands::TraceFocus(L"tree drag result=" + std::to_wstring(result));
            }
            if (sally::commands::TraceFocusEnabled()) sally::commands::TraceFocus(L"tree drag ended effect=" + std::to_wstring(effect));
            for (auto* p : State->Panels) EndDrop(p);
            source->Release(); object->Release();
            MainWindow->PostChangeOnPathNotificationW(tree::Parent(path).c_str(), TRUE);
        }
    }
    else if (header->code == TVN_SELCHANGEDW)
    {
        const auto* change = reinterpret_cast<NMTREEVIEWW*>(header);
        if (const auto* node = session->Model.Find(static_cast<std::uint64_t>(change->itemNew.lParam)))
        {
            const auto path = node->Path;
            State->Select(*session, path, false);
        }
    }
    else if (header->code == TVN_ITEMEXPANDINGW)
    {
        const auto* change = reinterpret_cast<NMTREEVIEWW*>(header);
        auto* node = session->Model.Find(static_cast<std::uint64_t>(change->itemNew.lParam));
        if (node)
        {
            node->Expanded = (change->action & TVE_EXPAND) != 0;
            if (!node->Expanded && session->Search.Active)
            {
                auto* cursor = State->Cursor(*session);
                while (cursor && cursor->Id != node->Id)
                    cursor = session->Model.Find(cursor->ParentId);
                if (cursor)
                {
                    const auto path = node->Path;
                    State->EndSearch(*session);
                    State->Select(*session, path, false);
                }
            }
            if (node->Expanded)
                State->Branch(*session, node->Id);
        }
    }
    return true;
}

void CFolderTreeHost::BeginTargetDrag(CFilesWindow* panel)
{
    const auto side = State->Side(panel);
    auto* session = State->Find(panel);
    if (side < 0 || !session || State->TargetPair[side]) return;
    EndDrop(panel);
    State->TargetPair[side] = session->Key;
    State->UpdateDragGeometry();
}

void CFolderTreeHost::EndTargetDrag(CFilesWindow* panel)
{
    const auto side = State->Side(panel);
    if (side < 0) return;
    EndDrop(panel);
    State->TargetPair[side] = 0;
    State->UpdateDragGeometry();
    PostMessage(State->Main.HWindow, FolderTreeMessage(), 0, 0);
}

void CFolderTreeHost::EndDrop(CFilesWindow* panel)
{
    const auto side = State->Side(panel);
    if (side < 0) return;
    auto& view = State->Views[side];
    view.HoverItem = nullptr; view.HoverSince = 0;
    if (view.Tree) TreeView_SelectDropTarget(view.Tree, nullptr);
}

const wchar_t* CFolderTreeHost::DropDirectory(CFilesWindow* panel, POINTL point, DWORD* effect, int sourceType)
{
    *effect &= DROPEFFECT_COPY | DROPEFFECT_MOVE;
    if ((State->Busy && !State->Protected()) || sourceType != 0 || panel->Tabs.ActiveTab().Role != TabRole::Tree)
    { *effect = DROPEFFECT_NONE; return nullptr; }
    auto* session = State->Find(panel);
    auto& view = State->Views[State->Side(panel)];
    POINT local{point.x, point.y}; ScreenToClient(view.Tree, &local);
    TVHITTESTINFO hit{}; hit.pt = local;
    if (!session || !TreeView_HitTest(view.Tree, &hit) || !(hit.flags & TVHT_ONITEM))
    { *effect = DROPEFFECT_NONE; view.HoverItem = nullptr; TreeView_SelectDropTarget(view.Tree, nullptr); return nullptr; }
    const bool changedHover = view.HoverItem != hit.hItem;
    if (changedHover)
    {
        view.HoverItem = hit.hItem; view.HoverSince = Now();
        if (sally::commands::TraceFocusEnabled()) sally::commands::TraceFocus(L"tree drag hovered item=" + std::to_wstring(reinterpret_cast<std::uintptr_t>(hit.hItem)));
    }
    else if (Now() - view.HoverSince >= 700)
    {
        const auto top = TreeView_GetFirstVisible(view.Tree);
        TreeView_Expand(view.Tree, hit.hItem, TVE_EXPAND);
        if (top) TreeView_SelectSetFirstVisible(view.Tree, top);
    }
    TVITEMW item{}; item.mask = TVIF_PARAM; item.hItem = hit.hItem;
    TreeView_GetItem(view.Tree, &item);
    const auto* node = session->Model.Find(static_cast<std::uint64_t>(item.lParam));
    if (changedHover && sally::commands::TraceFocusEnabled())
        sally::commands::TraceFocus(L"tree drop target=" + (node ? node->Path : L"<retired>") +
            L" error=" + std::to_wstring(node ? node->Error : 0) + L" effect=" + std::to_wstring(*effect));
    if (!node || node->Error || ((node->Attributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        !tree::IsPlaceholder(node->Attributes, node->ReparseTag) && !node->Loaded))
    { *effect = DROPEFFECT_NONE; return nullptr; }
    panel->DropPathW = node->Path;
    TreeView_SelectDropTarget(view.Tree, hit.hItem);
    return panel->DropPathW.c_str();
}

bool CFolderTreeHost::Command(CFilesWindow* panel, unsigned command)
{
    if (State->Protected()) return true;
    if ((command == CM_ACTIVE_AS_OTHER || command == CM_LEFT_AS_OTHER || command == CM_RIGHT_AS_OTHER) &&
        (HasErrorView(State->Panels[0]) || HasErrorView(State->Panels[1]))) return true;
    if (command == IDC_SYNC_ERROR_RETURN || command == CM_TAB_SYNC_RETURN)
    { ReturnFromError(panel,panel->Tabs.ActiveTab().Id); return true; }
    if (command == IDC_SYNC_ERROR_RETRY)
    {
        auto& view = State->Views[State->Side(panel)];
        if (view.ErrorRequest && State->Synchronization.Current(*view.ErrorRequest))
        {
            State->Main.FocusPanel(panel);
            RetrySynchronization(panel,panel->Tabs.ActiveTab().Id); Layout(panel);
        }
        return true;
    }
    if (HasErrorView(panel))
    {
        if (command == CM_ACTIVEREFRESH || command == CM_LEFTREFRESH || command == CM_RIGHTREFRESH)
        { State->Main.FocusPanel(panel); RetrySynchronization(panel,panel->Tabs.ActiveTab().Id); Layout(panel); return true; }
        if (RequiresReadableListing(command)) return true;
    }
    if (command == IDC_TREE_SORT) { SortMenu(panel); return true; }
    if (command == IDC_TREE_RETRY)
    {
        if (CanRetrySynchronization(panel, panel->Tabs.ActiveTab().Id, false) && State->Main.GetActivePanel() != panel)
            State->Main.ChangePanel(); // an explicit click on this endpoint authorizes foreground Retry
        if (RetrySynchronization(panel, panel->Tabs.ActiveTab().Id)) return true;
        auto* session = State->Find(panel);
        if (!session) return false;
        return Refresh(panel);
    }
    if (command >= CM_PANEL_SEARCH_FINISH && command <= CM_PANEL_SEARCH_COMPLETE)
        return panel->PerformTypingCommand(command);
    if (panel->Tabs.ActiveTab().Role != TabRole::Tree) return false;
    auto* session = State->Find(panel);
    if (!session) return false;
    if (command == CM_OPEN || command == CM_PANEL_TREE_EXPAND || command == CM_PANEL_TREE_COLLAPSE)
    {
        const auto* node = State->Cursor(*session);
        if (!node)
            return true;
        const auto id = node->Id;
        const bool expand = command != CM_PANEL_TREE_COLLAPSE;
        const auto target = expand && node->Expanded && !node->Children.empty() ? node->Children.front() : !expand && !node->Expanded && node->ParentId ? node->ParentId
                                                                                                                                                        : id;
        const auto path = session->Model.Find(target)->Path;
        const bool searching = session->Search.Active;
        const auto searchSequence = searching ? session->SearchSequence : 0;
        if (searching)
            State->EndSearch(*session);
        if (target != session->Model.FindPath(session->Model.Selected()) || searching)
            State->Select(*session, path, true, false, true, false, searchSequence);
        if (target == id)
        {
            auto* current = session->Model.Find(id);
            if (expand && (!current->Loaded || !current->Children.empty()))
            {
                current->Expanded = true;
                State->Branch(*session, id);
            }
            else if (!expand)
                current->Expanded = false;
        }
        session->NeedsRender = session->EnsureSelectionVisible = true;
        State->Render(*session);
        Layout(panel);
        return true;
    }
    // Sorting preserves the provisional typing cursor and never publishes it.
    switch (command)
    {
    case CM_ACTIVENAME:
    case CM_LEFTNAME:
    case CM_RIGHTNAME:
        panel->ChangeSortType(stName, TRUE);
        return true;
    case CM_ACTIVETIME:
    case CM_LEFTTIME:
    case CM_RIGHTTIME:
        panel->ChangeSortType(stTime, TRUE);
        return true;
    }
    if (UnsupportedTreeSortCommand(command))
        return true;
    if (PanelSubjectCommand(command))
    {
        if (State->Busy || State->Protected()) return true;
        FinishTyping(panel);
        const auto path = ActionFolderPath(panel);
        if (path.empty())
            return true;
        if (path == tree::Root(path) && !RootSubjectCommandAllowed(command))
        {
            gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE), LoadStrW(IDS_TREE_ROOTOP));
            return true;
        }
        // Shared folder controllers are dispatched by the ordinary panel handler.
        return false;
    }
    // A newer explicit navigation supersedes preview without publishing an
    // intermediate matched folder to the linked panel or history.
    switch (command)
    {
    case CM_ACTIVEROOTDIR:
    case CM_LROOTDIR:
    case CM_RROOTDIR:
    case CM_ACTIVEBACK:
    case CM_ACTIVEFORWARD:
    case CM_LBACK:
    case CM_LFORWARD:
    case CM_RBACK:
    case CM_RFORWARD:
    case CM_ACTIVE_CHANGEDIR:
    case CM_ACTIVE_AS_OTHER:
    case CM_LEFT_AS_OTHER:
    case CM_RIGHT_AS_OTHER:
        FinishTyping(panel, false);
        return false;
    case CM_ACTIVEPARENTDIR:
    case CM_LPARENTDIR:
    case CM_RPARENTDIR:
    {
        const auto parent = tree::Parent(ActionFolderPath(panel));
        FinishTyping(panel, false);
        if (!parent.empty())
            Navigate(panel, parent, true);
        return true;
    }
    }
    // Path/location/tab commands adopt the search cursor before the existing controller.
    if (command != CM_TAB_TREE && command != CM_COMMAND_PALETTE && command != CM_MENU && command != CM_ACTIVEREFRESH &&
        command != CM_LEFTREFRESH && command != CM_RIGHTREFRESH && command != CM_CONTEXTMENU)
        FinishTyping(panel);
    return false;
}

void CFolderTreeHost::ContextMenu(CFilesWindow* panel, POINT screen, bool mouse)
{
    if (State->Busy || State->Protected()) return;
    auto& view = State->Views[State->Side(panel)];
    MainWindow->FocusPanel(panel);
    POINT local = screen; ScreenToClient(view.Tree, &local);
    TVHITTESTINFO hit{}; hit.pt = local;
    if (mouse && TreeView_HitTest(view.Tree, &hit) && (hit.flags & TVHT_ONITEM)) TreeView_SelectItem(view.Tree, hit.hItem);
    ShellAction(panel, saContextMenu, TRUE, mouse);
}

void CFolderTreeHost::Restore(bool sameSaveGeneration)
{
    const TabRecord before[] = {State->Panels[0]->Tabs.ActiveTab(), State->Panels[1]->Tabs.ActiveTab()};
    State->Pairs.ValidateRestoredPairs(sameSaveGeneration);
    for (auto* panel : State->Panels)
    {
        for (const auto& record : panel->Tabs.Records())
            if (record.Role == TabRole::Tree) State->Find(panel, record.Id);
        if (panel->Tabs.ActiveTab().Role != TabRole::Browser || panel->Tabs.ActiveTab().PairKey)
        {
            panel->ApplyTabSettings(panel->Tabs.ActiveTab(), FALSE);
            EnterBackend(panel, panel->Tabs.ActiveTab());
        }
        else
        {
            const auto side = State->Side(panel);
            const auto& active = panel->Tabs.ActiveTab();
            if (active.Id != before[side].Id || active.Role != before[side].Role ||
                (active.Kind == LocationKind::Disk && _wcsicmp(active.Primary.c_str(), panel->GetPathW()) != 0))
                panel->SwitchToTab(panel->Tabs.Active(), TRUE, TRUE);
        }
        Activated(panel);
    }
}

void CFolderTreeHost::Reconcile(const std::wstring& oldPath, const std::wstring& newPath, bool created,
    CFilesWindow* creationOwner, std::uint32_t creationTab)
{
    for (auto& item : State->Sessions)
    {
        auto& session = *item.second;
        const auto previousSelection = session.Model.Selected();
        auto selected = previousSelection;
        const auto* changedNode = session.Model.Find(session.Model.FindPath(oldPath));
        const auto oldIdentity = changedNode ? changedNode->Path : oldPath;
        const auto map = [&](const std::wstring& path)
        {
            if (!created && !newPath.empty() && path.size() >= oldIdentity.size() &&
                path.compare(0, oldIdentity.size(), oldIdentity) == 0 &&
                (path.size() == oldIdentity.size() || path[oldIdentity.size()] == L'\\'))
                return newPath + path.substr(oldIdentity.size());
            return path;
        };
        auto expansion = session.Model.ExpandedPaths();
        for (auto& path : expansion)
            path = map(path);
        selected = map(selected);
        if (sally::commands::TraceFocusEnabled())
            sally::commands::TraceFocus(L"tree reconcile old=" + oldPath + L" new=" + newPath + L" selected=" + selected);
        const bool selectCreated = created && session.Owner == creationOwner && session.OwnerId == creationTab &&
                                   selected == oldPath && Configuration.TreeSelectNewFolder;
        if (selectCreated)
            selected = newPath;
        // Model refresh and filesystem rebasing must not replace a newer
        // pending navigation. Selecting this Tree's own F7 result is explicit.
        const auto identity = State->Endpoint(session.Owner, session.OwnerId);
        const auto* endpoint = State->Synchronization.Find(identity);
        const bool pendingNavigation = endpoint && endpoint->Desired.has_value();
        if (pendingNavigation && selected != previousSelection && !selectCreated)
        {
            const auto accepted = endpoint->Accepted;
            const auto selectedId = session.Model.FindPath(previousSelection);
            // Enumeration may have corrected a saved spelling. Resolve both
            // paths before Clear, under the provider's per-directory case policy.
            const auto acceptedId = session.Model.FindPath(accepted.Primary);
            if (accepted.Kind != LocationKind::Disk || !accepted.Secondary.empty() || !selectedId || acceptedId != selectedId ||
                !State->Synchronization.RebaseAccepted(identity, accepted, {LocationKind::Disk, selected, {}}))
            {
                session.Error = accepted.Primary + L": " + LoadStrW(IDS_TREE_UNAVAILABLE);
                session.NeedsRender = true;
                continue; // retain the accepted model and the valid pending read
            }
        }
        State->Service.Cancel(session.Key, session.Lifetime);
        session.Model.Clear();
        session.Model.Reveal(selected);
        session.Model.RestoreExpansion(expansion);
        if (created && selected == oldPath) { session.Model.Reveal(newPath); session.Model.Reveal(selected); }
        session.Model.DirtyAll(); session.LoadingBranches.clear();
        State->Select(session, selected, true, false, selectCreated || (selected != previousSelection && !pendingNavigation));
    }
}

void CFolderTreeHost::Closing()
{
    if (!State || State->Closed) return;
    for (auto* panel : State->Panels)
        if (panel && (panel == State->Main.LeftPanel || panel == State->Main.RightPanel) && panel->Tabs.Count())
            FinishTyping(panel, true, true);
    State->Closed = true;
    {
        std::lock_guard<std::mutex> lock(State->Destinations->Lock);
        State->Destinations->Closed = true;
        State->Destinations->Ready.clear();
    }
    KillTimer(State->Main.HWindow, FolderTreeTimer);
    State->Service.Close();
    State->PanelService.Close();
    for (auto& view : State->Views)
    {
        if (view.Tree && IsWindow(view.Tree)) RevokeDragDrop(view.Tree);
        if (view.SortTip && IsWindow(view.SortTip)) DestroyWindow(view.SortTip);
        if (view.ErrorTip && IsWindow(view.ErrorTip)) DestroyWindow(view.ErrorTip);
        if (view.ErrorPane && IsWindow(view.ErrorPane)) DestroyWindow(view.ErrorPane);
        view.ErrorShowing = false; view.ErrorRequest.reset();
    }
}

CFolderTreeHost& CMainWindow::GetFolderTrees()
{
    if (!FolderTrees) FolderTrees = std::make_unique<CFolderTreeHost>(*this);
    return *FolderTrees;
}
