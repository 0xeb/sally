// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#pragma push_macro("new")
#undef new
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
#include "../shared/actions/MainPanelOrigin.h"
#pragma pop_macro("new")

namespace sally::ftp_actions
{
inline constexpr unsigned Palette = 61900, PaletteLabel = 50990, DetectionCommandBase = 62000;
inline constexpr UINT MoveBookmarkMessage = WM_APP + 0x38, InsertScriptMessage = WM_APP + 0x39;
plugin_actions::ActionCallGate& Calls();
bool RegisterUiThread() noexcept;
bool UiThreadsDrained(DWORD timeout) noexcept;
class ConnectionPanelScope
{
    int Previous;
public:
    explicit ConnectionPanelScope(int panel);
    ~ConnectionPanelScope();
    ConnectionPanelScope(const ConnectionPanelScope&) = delete;
};
// Main-thread filesystem popup continuation. Only an opaque, one-use integer
// crosses the historical SDK post-command boundary; no FS pointer is borrowed.
class FilesystemMenu
{
    struct Frame;
    std::shared_ptr<Frame> State;
public:
    FilesystemMenu(CPluginFSInterface* filesystem, int panel);
    int Defer(unsigned nativeCommand);
    void Labels(HMENU menu) const;
    bool ApplyTransferMode(unsigned nativeCommand);
};
bool DeliverFilesystemCommand(unsigned command);
void ReapFilesystemCommands(std::uint64_t now);
void CaptureTargetPanelPath();
void PostTargetPanelPath();
bool DeliverTargetPanelPath(unsigned command);
void ClearTargetPanelPaths() noexcept;
void ReapTargetPanelPaths(std::uint64_t now);
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
class DialogActions
{
    struct Frame;
    std::shared_ptr<Frame> State;
    static LRESULT CALLBACK Input(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    static bool Initialize(const std::shared_ptr<Frame>&);
    static void FormatMenuLabels(const std::shared_ptr<Frame>&, HMENU);
    static BOOL CALLBACK AttachChild(HWND, LPARAM);
    static BOOL CALLBACK DetachChild(HWND, LPARAM);
public:
    DialogActions();
    ~DialogActions();
    bool Admitted() const;
    bool Attach(HWND window, unsigned resource, bool page = false);
    void Close() noexcept;
    bool Connected() const;
    static bool RequiresBridge(HWND owner);
    bool Route(unsigned command);
    void SetAvailability(std::function<bool(unsigned)> policy);
    void SetMenuResource(std::function<unsigned()> resource);
    void SetSnapshot(plugin_actions::DialogActionWindow::Snapshot snapshot);
    class Continuation
    {
        std::shared_ptr<Frame> Owner;
        std::uint64_t Generation = 0;
        plugin_actions::ActionState::Fields Fields;
        std::shared_ptr<plugin_actions::DialogActionWindow> Commands;
        std::optional<std::uint64_t> Ticket;
        friend class DialogActions;
    public:
        Continuation() = default;
        Continuation(Continuation&&) noexcept;
        Continuation(const Continuation&) = delete;
        ~Continuation();
        bool Current() const noexcept;
        bool Valid();
    };
    Continuation Checkpoint(bool modal = true) const;
    static Continuation ParentCheckpoint(HWND parent);
    class Menu
    {
        std::shared_ptr<Frame> Owner;
        std::shared_ptr<plugin_actions::DialogActionWindow> Commands;
        SallyActionOriginV1 Origin{};
        bool Required = false, Captured = false, PriorExecuting = false, Entered = false, Ended = false;
        friend class DialogActions;
        explicit Menu(std::shared_ptr<Frame>);
    public:
        Menu(Menu&&) = delete;
        Menu(const Menu&) = delete;
        ~Menu();
        explicit operator bool() const;
        void Labels(HMENU);
        bool Finish(unsigned command);
    };
    static Menu BeginMenu(HWND owner);

};
}

// The lease lasts through the native owner's complete C++ frame, including
// protected/default-only dialogs that intentionally have no executable catalogue.
class CActionDialog : public CDialog
{
protected:
    sally::ftp_actions::DialogActions Actions;
    std::optional<sally::ftp_actions::DialogActions::Continuation> ParentOrigin;
    void GuardParent() { ParentOrigin.emplace(sally::ftp_actions::DialogActions::ParentCheckpoint(Parent)); }
    void NotifDlgJustCreated() override { Actions.SetAvailability([this](unsigned) { return !ParentOrigin || ParentOrigin->Current(); }); Actions.Attach(HWindow, ResID); }
public:
    using CDialog::CDialog;
    BOOL ValidateData() override
    {
        if (!Actions.Admitted() || (ParentOrigin && !ParentOrigin->Current()) || !CDialog::ValidateData()) return FALSE;
        return Actions.Admitted() && (!ParentOrigin || ParentOrigin->Current());
    }
    BOOL TransferData(CTransferType type) override
    {
        if (type == ttDataFromWindow && (!Actions.Admitted() || (ParentOrigin && !ParentOrigin->Current()))) return FALSE;
        return CDialog::TransferData(type);
    }
    INT_PTR Execute() { if (!Actions.Admitted()) return IDCANCEL; GuardParent(); return CDialog::Execute(); }
    HWND Create() { if (!Actions.Admitted()) return nullptr; GuardParent(); return CDialog::Create(); }
};
