// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
#include "favorite_settings.h"
namespace sally::zip_actions
{
inline constexpr unsigned PaletteCommand = 61000;
inline constexpr unsigned FavoriteCommandFirst = 30000;
struct Definition { const wchar_t* Context; const wchar_t* Id; unsigned Command, Label; bool Popup; };
const Definition* Command(const wchar_t*, unsigned);
plugin_actions::ActionCallGate& Calls();
class DialogActions
{
public:
    plugin_actions::DialogActionWindow Window;
    using Native = std::function<INT_PTR(unsigned)>;
    bool Initialize(HWND, const wchar_t*, Native, plugin_actions::DialogActionWindow::Availability,
        plugin_actions::DialogActionWindow::Snapshot extra = {});
    bool Route(unsigned);
    bool Continuation(bool keepGuard = false);
    void Invalidate() { Window.Invalidate(); }
    bool Busy() const { return Executing || Window.Interacting(); }
    bool Message(UINT, WPARAM, LPARAM);
    bool HandleKey(const MSG& message) { return Window.HandleMessage(message); }
    unsigned TrackMenu(HMENU, UINT, int, int);
    void SetFavorites(FavoriteSnapshot);
    bool PublishFavorites();
    bool FavoriteAvailable(unsigned) const;
    void RefreshMenu(HMENU);
    plugin_actions::ActionState::Fields Snapshot();
private:
    std::optional<plugin_actions::DialogActionIdentity> Lookup(unsigned) const;
    std::optional<plugin_actions::DialogActionIdentity> Adapter(std::uint64_t) const;
    SallyActionStatusV1 Execute(unsigned);
    HWND Owner = nullptr;
    std::wstring Context;
    Native Run;
    plugin_actions::DialogActionWindow::Availability Available;
    plugin_actions::DialogActionWindow::Snapshot Extra;
    bool Executing = false, Rejected = false, MenuActive = false, MenuPending = false, MenuCaptured = false, MenuDelivered = false, FavoritesReady = false;
    SallyActionOriginV1 MenuOrigin{};
    std::optional<std::uint64_t> Ticket;
    std::map<HWND, std::uint64_t> EditSelections;
    bool PreserveSelections = false;
    std::vector<Favorite> MenuFavorites;
    std::uint64_t FavoriteGeneration = 0;
};
}
