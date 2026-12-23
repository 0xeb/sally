// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
#include "../shared/actions/MainTargetOrigin.h"
#include <atomic>
namespace sally::diskmap_actions
{
inline constexpr unsigned PaletteCommand = 61000, DirectoryParent = 61001, DirectoryPanel = 61002;
inline constexpr unsigned PaletteLabel = 4090;
struct Definition { const wchar_t* Id; unsigned Command, Label; };
const Definition* Find(unsigned command);
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
plugin_actions::ActionCallGate& Calls();
struct Preferences
{
    std::uint64_t Generation = 1;
    BOOL CloseConfirmation = TRUE, ShowFolders = TRUE, ShowTooltip = TRUE;
    int PathFormat = 2;
};
Preferences ReadPreferences();
bool PublishPreferences(const Preferences&);
void SetPreference(unsigned command, int value);
UINT_PTR NewSourceIdentity() noexcept;
UINT NativeCloseMessage() noexcept;
struct RequestSource
{
    const UINT_PTR Identity = NewSourceIdentity();
    plugin_actions::MainTargetOrigin Destination;
    std::atomic<bool> Alive{true};
    std::atomic<std::uint64_t> Generation{1};
};
struct PanelRequest { std::wstring Path; bool Directory = false; };
inline constexpr unsigned PanelRequestFirst = 700000, PanelRequestLast = 799999;
void SetThreadSource(const std::shared_ptr<RequestSource>&);
#ifdef SAL_POSIX_PLUGIN
void SetWindowSource(HWND window, const std::shared_ptr<RequestSource>&);
class WindowSourceScope
{
public:
    explicit WindowSourceScope(HWND window);
    ~WindowSourceScope();
    WindowSourceScope(const WindowSourceScope&) = delete;
    WindowSourceScope& operator=(const WindowSourceScope&) = delete;

private:
    std::weak_ptr<RequestSource> Previous;
};
#endif
unsigned QueuePanelRequest(std::wstring path, bool directory);
std::optional<PanelRequest> TakePanelRequest(unsigned);
bool PostPanelRequest(unsigned);
void ClosePanelRequests();

}
