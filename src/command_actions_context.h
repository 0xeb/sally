// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "common/commands/ActionDispatcher.h"
#include "command_actions_palette.h"
#include <string_view>

class CMenuPopup;
struct IContextMenu2;
namespace sally::commands
{
class MainActionTargets;
inline constexpr UINT ContextActionDispatchMessage = WM_APP + 0x104c;
struct NativeContextCallbacks
{
    std::function<std::wstring()> Context;
    std::function<std::array<std::uint64_t, 8>()> CaptureState;
    std::function<Availability(const Action&, const Origin&)> Query;
    std::function<bool(const Action&, const Origin&)> Execute;
    std::function<std::shared_ptr<const Origin>()> CaptureContinuationTarget;
};

// Built-in window contexts share the central dispatcher/generation. Construct,
// invoke and stop on the window's actual UI thread. Menu/toolbar hooks capture
// origin before posting; no callback or native pointer crosses the message queue.
class NativeActionContext
{
public:
    NativeActionContext(std::shared_ptr<ActionDispatcher> dispatcher, HWND window,
        const std::wstring& family, NativeContextCallbacks callbacks);
    ~NativeActionContext();
    NativeActionContext(const NativeActionContext&) = delete;
    NativeActionContext& operator=(const NativeActionContext&) = delete;
    Origin Capture();
    // Validation-only identity for a nested context; it cannot select a target
    // or replace the complete origin required by normal action execution.
    Origin RevisionIdentity() const;
    std::uint64_t InputRevision() const;
    using PalettePresenter = std::function<NativePaletteResult(HWND, const std::vector<NativePaletteItem>&, const std::vector<std::wstring>&, const NativePaletteLifetime&)>;
    using MessagePoster = std::function<bool(HWND, UINT, WPARAM, LPARAM)>;
    void EnablePalette(std::shared_ptr<MainActionTargets> targets, PalettePresenter presenter = {}, MessagePoster editorPoster = {});
    Availability Query(const std::wstring& id, const Origin& origin);
    DispatchResult Invoke(const std::wstring& id, const Origin& origin);
    // Owner-thread scope for a native continuation that pumps messages (for
    // example a shell menu). Keep through provider cleanup to defer owner close.
    std::shared_ptr<void> HoldContinuation();
    bool InvokeShortcut(Chord chord, bool protectedInput = false);
    bool Translate(const MSG& message);
    bool RouteCommand(WPARAM command, LPARAM parameter);
    bool HandleMessage(UINT message, WPARAM command, LPARAM parameter);
    bool DeferClose(UINT message, WPARAM command, LPARAM parameter);
    bool Active() const;
    void InvalidateSource();
    // Construct on the owner; the immutable notification may then be called
    // from a data worker. It captures no window/controller/DLL callback pointer.
    std::function<void()> SourceInvalidator() const;
    void Stop();
    std::wstring ShortcutText(unsigned command) const;
    std::wstring ShortcutText(const std::wstring& action) const;
    // Owner-thread dynamic menu IDs are only transport labels. They are mapped
    // to owned identities before queueing, and never accept unscoped raw posts.
    bool ReplaceMenuCommands(unsigned first, unsigned lastExclusive, const std::vector<std::wstring>& actions);
    void UpdateMenu(CMenuPopup& menu);
    void UpdateShellMenu(CMenuPopup& menu, IContextMenu2* provider, const Origin& origin,
        const wchar_t* (*actionForVerb)(std::wstring_view));
private:
    struct Impl;
    std::shared_ptr<Impl> State;
    friend bool PostContextActionCommand(HWND, WPARAM, LPARAM, ActionSource);
    friend std::wstring ContextActionShortcutText(HWND, unsigned);
    friend std::shared_ptr<void> HoldContextActionMenu(HWND);
    friend void CaptureContextActionMenuModifiers(HWND, unsigned);
    friend void InvalidateContextActionSource(HWND, bool, bool);
    friend HWND ContextActionFocus(HWND);
};

// Internal menu-loop scopes pin the owning context and its opening origin until
// result posting and native cleanup finish. Never recapture a changed target at
// selection or teardown. Selection modifiers are supplied by the input handler.
std::shared_ptr<void> HoldContextActionMenu(HWND window);
void CaptureContextActionMenuModifiers(HWND window, unsigned modifiers);
void InvalidateContextActionSource(HWND window, bool semantic = true, bool focused = false);
HWND ContextActionFocus(HWND window);
bool TrackActionTextComposition(HWND focus);
bool ActionTextComposing(HWND focus);
std::uintptr_t ActionTextFocusToken(HWND focus);
bool PostContextActionCommand(HWND window, WPARAM command, LPARAM parameter, ActionSource source);
std::wstring ContextActionShortcutText(HWND window, unsigned command);
}
