// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/commands/ActionDispatcher.h"
#include "plugins/shared/spl_actions.h"
#include "common/OperationDestination.h"
#include "common/PanelActionSubject.h"
#include "command_actions_palette.h"
#include "common/commands/PluginActionLifetime.h"
#include "common/commands/PluginActionMetadata.h"

namespace sally::commands
{
inline constexpr UINT PluginActionWakeMessage = WM_APP + 0x1049;
inline constexpr UINT PluginActionBindingsMessage = WM_APP + 0x104a;
inline constexpr UINT PluginActionMetadataMessage = WM_APP + 0x104b;
inline constexpr UINT PluginActionEditMessage = WM_APP + 0x104e;
UINT PluginActionFocusMessage();

// Host-only native adapter. Its C table is optional beside the frozen SDK 109.
// Source publication stays on the main owner; window callbacks/queued execution
// stay on each registered window's actual thread. No shared runtime DLL/hook.
class NativePluginActionService
{
public:
    using SourcePublisher = std::function<bool(const PluginActionSource&)>;
    using PalettePresenter = std::function<NativePaletteResult(HWND, const std::vector<NativePaletteItem>&,
        const std::vector<std::wstring>&, const NativePaletteLifetime&)>;
    using ShortcutEditor = std::function<bool(HWND, const std::wstring&)>;
    using MessagePoster = std::function<bool(HWND, UINT, WPARAM, LPARAM)>;
    NativePluginActionService(std::shared_ptr<ActionDispatcher> dispatcher, HWND main,
        SourcePublisher publisher, std::uint16_t language, MessagePoster poster = {});
    ~NativePluginActionService();
    NativePluginActionService(const NativePluginActionService&) = delete;
    NativePluginActionService& operator=(const NativePluginActionService&) = delete;

    // Connect runs only after the successful legacy connection. Registering in
    // this transaction does not admit actions before both commits have finished.
    using TargetPoster = std::function<bool(int, std::shared_ptr<const Origin>, std::uint64_t, std::uint64_t)>;
    bool Connect(const std::wstring& owner, const std::wstring& resourcePath, HMODULE module,
        const std::shared_ptr<PluginActionLifetime>& lifetime, TargetPoster targetPoster = {}, const std::wstring& displayName = {});
    // Built-in worker windows use the same owner-thread palette/editor service.
    // Their existing core catalogue identities stay unchanged; no DLL/export or
    // resource discovery is synthesized and the executable is never unmapped.
    bool BuiltinConnection(const std::wstring& family, SallyActionHostV1& host, std::uint64_t& connection);
    // Host-only conversion for a live built-in dialog posting an owned main
    // continuation. Never admits a DLL endpoint or a different/reused window.
    std::optional<Origin> DecodeBuiltinOrigin(HWND window, const SallyActionOriginV1& encoded);
    bool InvalidateBuiltinEndpoint(HWND window, std::uint64_t token);
    void Commit(std::uint64_t connection);
    void BeginQuiesce(std::uint64_t connection);
    bool Drain(std::uint64_t connection);
    void Restore(std::uint64_t connection);
    bool Disconnect(std::uint64_t connection);
    bool HasLiveWindows(std::uint64_t connection) const;
    void NotifyBindingsChanged();
    void DeliverMetadata();
    // Rejects new publication; off-owner callers wait for active publications.
    // A publisher stopping reentrantly on its owner must keep its captures alive
    // until it returns. CoreActionHost pins its state for exactly that interval.
    void StopPublishing();
    // Host-only presentation injection; the default is the shared native palette.
    void SetPalettePresenter(PalettePresenter presenter);
    void SetShortcutEditor(ShortcutEditor editor);
    struct MainMenuCapture
    {
        Origin Source;
        std::uint64_t PolicyRevision = 0;
        std::vector<std::uint8_t> BindingPolicy;
    };
    struct MainPanelCapture
    {
        std::uint32_t Panel = 0;
        std::wstring PluginOwner;
        bool ItemContext = true;
        std::shared_ptr<const PanelActionSubject> Subject;
        HWND NativeMenu = nullptr;
        std::uintptr_t NativeMenuCookie = 0;
        bool MenuBarLoop = false;
        bool AllowNativeMenuSelection = false;
        Origin Identity;
        std::uint64_t PolicyRevision = 0;
        std::vector<std::uint8_t> BindingPolicy;
    };
    struct MainMenuTransport
    {
        std::function<std::optional<MainMenuCapture>()> Capture;
        std::function<DispatchResult(const std::wstring&, const MainMenuCapture&)> Invoke;
        std::function<std::shared_ptr<const Origin>()> CaptureTarget;
        std::function<std::optional<MainPanelCapture>(std::uint32_t, const std::wstring&)> CapturePanel;
        std::function<SallyActionStatusV1(const MainPanelCapture&, SallyActionMainPanelCallbackV1, void*)> InvokePanel;
        std::function<std::optional<sally::tabs::OperationDestination>(std::uint32_t, const std::wstring&, unsigned, const std::wstring&)> CaptureDestination;
    };
    void SetMainMenuTransport(MainMenuTransport transport);
    // Host-only native presentation transport; empty callbacks use Win32.
    // Return requests always validate the owning endpoint/window on its thread.
    struct EditorActivation
    {
        std::function<HWND()> Foreground;
        std::function<void(HWND)> Activate;
    };
    void SetEditorActivation(EditorActivation activation);

private:
    struct Impl;
    std::shared_ptr<Impl> State;
};
}
