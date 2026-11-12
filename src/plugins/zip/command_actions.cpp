// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "common.h"
#include "zip.rh2"
#include "lang/lang.rh"
#include "command_actions.h"
#include "../shared/actions/DynamicActionPublisher.h"
#include <algorithm>
#include <cwchar>
#include <exception>
namespace sally::zip_actions
{
namespace
{
const Definition Entries[] = {
    {L"preview", L"preview.about", 122, IDS_ACTION_PREVIEW_ABOUT, false},
    {L"preview", L"preview.website", 119, IDS_ACTION_PREVIEW_WEBSITE, false},
    {L"pack", L"pack.advanced", IDC_ADVANCED, IDS_ACTION_PACK_ADVANCED, false},
    {L"pack", L"pack.configuration", IDC_CONFIG, IDS_ACTION_PACK_CONFIGURATION, false},
    {L"configuration", L"configuration.defaults", IDC_DEFAULT, IDS_ACTION_CONFIGURATION_DEFAULTS, false},
    {L"volume", L"volume.browse", IDC_BROWSE, IDS_ACTION_VOLUME_BROWSE, false},
    {L"create-sfx", L"create-sfx.advanced", IDC_ADVANCED, IDS_ACTION_CREATE_SFX_ADVANCED, false},
    {L"texts", L"texts.reset", IDC_RESET, IDS_ACTION_TEXTS_RESET, false},
    {L"favorites", L"favorites.rename", IDC_RENAME, IDS_ACTION_FAVORITES_RENAME, false},
    {L"favorites", L"favorites.remove", IDC_REMOVE, IDS_ACTION_FAVORITES_REMOVE, false},
    {L"favorites", L"favorites.remove-all", IDC_REMOVEALL, IDS_ACTION_FAVORITES_REMOVE_ALL, false},
    {L"sfx", L"sfx.directory-menu", IDC_SPECDIR, IDS_ACTION_SFX_DIRECTORY_MENU, true},
    {L"sfx", L"sfx.wait-for", IDC_WAITFOR, IDS_ACTION_SFX_WAIT_FOR, false},
    {L"sfx", L"sfx.texts", IDC_TEXTS, IDS_ACTION_SFX_TEXTS, false},
    {L"sfx", L"sfx.icon", IDC_CHANGEICON, IDS_ACTION_SFX_ICON, false},
    {L"sfx", L"sfx.export", CM_SFX_EXPORT, IDS_ACTION_SFX_EXPORT, false},
    {L"sfx", L"sfx.import", CM_SFX_IMPORT, IDS_ACTION_SFX_IMPORT, false},
    {L"sfx", L"sfx.preview", CM_SFX_PREVIEW, IDS_ACTION_SFX_PREVIEW, false},
    {L"sfx", L"sfx.reset-all", CM_SFX_RESETALL, IDS_ACTION_SFX_RESET_ALL, false},
    {L"sfx", L"sfx.reset-values", CM_SFX_RESETVALUES, IDS_ACTION_SFX_RESET_VALUES, false},
    {L"sfx", L"sfx.reset-texts", CM_SFX_RESETTEXTS, IDS_ACTION_SFX_RESET_TEXTS, false},
    {L"sfx", L"sfx.add-favorite", CM_SFX_ADD, IDS_ACTION_SFX_ADD_FAVORITE, false},
    {L"sfx", L"sfx.favorites", CM_SFX_FAVORITIES, IDS_ACTION_SFX_FAVORITES, true},
    {L"sfx", L"sfx.last-used", CM_SFX_LASTUSED, IDS_ACTION_SFX_LAST_USED, false},
    {L"sfx", L"sfx.manage-favorites", CM_SFX_MANAGE, IDS_ACTION_SFX_MANAGE_FAVORITES, false},
    {L"sfx", L"sfx.directory-temporary", CM_TEMP, IDS_ACTION_SFX_DIRECTORY_TEMPORARY, false},
    {L"sfx", L"sfx.directory-program-files", CM_PROGFILES, IDS_ACTION_SFX_DIRECTORY_PROGRAM_FILES, false},
    {L"sfx", L"sfx.directory-windows", CM_WINDIR, IDS_ACTION_SFX_DIRECTORY_WINDOWS, false},
    {L"sfx", L"sfx.directory-system", CM_SYSDIR, IDS_ACTION_SFX_DIRECTORY_SYSTEM, false},
    {L"sfx", L"sfx.directory-environment", CM_ENVVAR, IDS_ACTION_SFX_DIRECTORY_ENVIRONMENT, false},
    {L"sfx", L"sfx.directory-registry", CM_REGENTRY, IDS_ACTION_SFX_DIRECTORY_REGISTRY, false},
    {L"comment", L"comment.save", CM_SAVE, IDS_ACTION_COMMENT_SAVE, false},
};
plugin_actions::DynamicActionPublisher Publisher;
const wchar_t* PaletteId(const std::wstring& context)
{
    if (context == L"preview") return L"preview.palette";
    if (context == L"pack") return L"pack.palette";
    if (context == L"configuration") return L"configuration.palette";
    if (context == L"volume") return L"volume.palette";
    if (context == L"sfx") return L"sfx.palette";
    if (context == L"texts") return L"texts.palette";
    if (context == L"favorites") return L"favorites.palette";
    if (context == L"create-sfx") return L"create-sfx.palette";
    if (context == L"comment") return L"comment.palette";
    return nullptr;
}
}
plugin_actions::ActionCallGate& Calls() { static plugin_actions::ActionCallGate gate; return gate; }
const Definition* Command(const wchar_t* context, unsigned command)
{
    if (!context) return nullptr;
    for (const auto& row : Entries) if (row.Command == command && !wcscmp(row.Context, context)) return &row;
    return nullptr;
}
std::optional<plugin_actions::DialogActionIdentity> DialogActions::Lookup(unsigned command) const
{
    if (command == PaletteCommand && PaletteId(Context)) return plugin_actions::DialogActionIdentity{PaletteId(Context), SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand};
    if (const auto row = Command(Context.c_str(), command)) return plugin_actions::DialogActionIdentity{row->Id, command, command};
    const auto index = command - FavoriteCommandFirst;
    if (Context == L"sfx" && command >= FavoriteCommandFirst && index < MenuFavorites.size())
    {
        const auto& row = MenuFavorites[index];
        return plugin_actions::DialogActionIdentity{row.Identity.c_str(), row.Adapter, command};
    }
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> DialogActions::Adapter(std::uint64_t adapter) const
{
    if (adapter == SALLY_ACTION_ADAPTER_PALETTE) return Lookup(PaletteCommand);
    if (adapter < FavoriteCommandFirst) return Lookup(static_cast<unsigned>(adapter));
    for (std::size_t i = 0; i < MenuFavorites.size(); ++i) if (MenuFavorites[i].Adapter == adapter) return Lookup(FavoriteCommandFirst + static_cast<unsigned>(i));
    return {};
}
plugin_actions::ActionState::Fields DialogActions::Snapshot()
{
    plugin_actions::ActionState::Fields fields;
    struct State { plugin_actions::ActionState::Fields& Fields; DialogActions& Owner; std::exception_ptr Failure; } state{fields, *this, {}};
    EnumChildWindows(Owner, [](HWND child, LPARAM value) -> BOOL {
        auto& state = *reinterpret_cast<State*>(value);
        try
        {
        wchar_t name[32]{}; GetClassNameW(child, name, 32);
        const auto id = static_cast<unsigned>(GetDlgCtrlID(child));
        const bool edit = !_wcsicmp(name, L"Edit");
        // Password contents never enter action metadata or captured state.
        if (edit && (GetWindowLongPtrW(child, GWL_STYLE) & ES_PASSWORD)) return TRUE;
        auto values = plugin_actions::DialogActionWindow::Controls(GetParent(child), {id});
        state.Fields.insert(state.Fields.end(), std::make_move_iterator(values.begin()), std::make_move_iterator(values.end()));
        if (edit)
        {
            DWORD first = 0, last = 0;
            SendMessageW(child, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
            auto selection = (static_cast<std::uint64_t>(first) << 32) | last;
            auto& selections = state.Owner.EditSelections;
            const auto previous = selections.find(child);
            if (state.Owner.PreserveSelections && previous != selections.end()) selection = previous->second;
            else selections.insert_or_assign(child, selection);
            state.Fields.push_back({id, selection, {}});
        }
        if (!_wcsicmp(name, L"ListBox"))
        {
            const auto count = SendMessageW(child, LB_GETCOUNT, 0, 0);
            state.Fields.push_back({id, static_cast<std::uint64_t>(SendMessageW(child, LB_GETCURSEL, 0, 0)), {}});
            for (LRESULT i = 0; i < count; ++i)
            {
                const auto length = SendMessageW(child, LB_GETTEXTLEN, i, 0);
                if (length < 0) continue;
                std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
                const auto read = SendMessageW(child, LB_GETTEXT, i, reinterpret_cast<LPARAM>(text.data()));
                text.resize(read > 0 ? static_cast<std::size_t>(read) : 0);
                state.Fields.push_back({id, static_cast<std::uint64_t>(i), std::move(text)});
            }
        }
        return TRUE;
        }
        catch (...) { state.Failure = std::current_exception(); return FALSE; }
    }, reinterpret_cast<LPARAM>(&state));
    if (state.Failure) std::rethrow_exception(state.Failure);
    // A parent settings form owns its draft, not child-managed global favorites.
    // Only consumers of those stores capture their generations.
    if (Context == L"sfx" || Context == L"favorites") fields.push_back({0, Favorites().Read()->Generation, {}});
    if (Context == L"sfx") fields.push_back({1, LastUsed().Read()->Generation, {}});
    if (Extra)
    {
        auto values = Extra();
        fields.insert(fields.end(), std::make_move_iterator(values.begin()), std::make_move_iterator(values.end()));
    }
    return fields;
}
bool DialogActions::Initialize(HWND owner, const wchar_t* context, Native run,
    plugin_actions::DialogActionWindow::Availability available, plugin_actions::DialogActionWindow::Snapshot extra)
{
    Owner = owner; Context = context; Run = std::move(run); Available = std::move(available); Extra = std::move(extra);
    const auto connection = plugin_actions::GetConnection();
    if (!connection) return true;
    Window.TrackEditSelectionWrites();
    Window.TrackListSelectionWrites();
    Window.SetInputStarted([this] { MenuPending = MenuDelivered = false; });
    if (!Window.Initialize(connection, owner, context, LangStr(IDS_ACTION_PALETTE).c_str(), PaletteCommand,
        [this](const wchar_t*, unsigned value) { return Lookup(value); },
        [this](const wchar_t*, std::uint64_t value) { return Adapter(value); },
        [this] { return Snapshot(); }, [this](unsigned value) {
            return !Executing && (value >= FavoriteCommandFirst ? FavoriteAvailable(value) : Available(value));
        }, [this](unsigned value) { return Execute(value); })) return false;
    PublishFavorites(); RefreshMenu(GetMenu(Owner)); return true;
}
bool DialogActions::Route(unsigned command)
{
    if (!plugin_actions::GetConnection() || !Lookup(command)) return false;
    if (Executing || MenuActive) return true;
    if (MenuPending)
    {
        if (MenuCaptured && !MenuDelivered) { MenuDelivered = true; Window.Route(command, &MenuOrigin); }
        return true;
    }
    return Window.Route(command);
}
SallyActionStatusV1 DialogActions::Execute(unsigned command)
{
    const auto entry = Command(Context.c_str(), command);
    if (entry && entry->Popup) { Run(command); return SALLY_ACTION_OK; }
    if (Executing) return SALLY_ACTION_UNAVAILABLE;
    // Only directory insertion consumes an edit selection. Common pickers may
    // select their restored edit on return; retain that original observation
    // during non-insertion continuations while still observing actual text/enablers.
    Snapshot();
    PreserveSelections = !(Context == L"sfx" && command >= CM_TEMP && command <= CM_REGENTRY);
    Ticket = Window.BeginModal();
    if (!Ticket) { PreserveSelections = false; return SALLY_ACTION_UNAVAILABLE; }
    Executing = true; Rejected = false;
    struct Invocation
    {
        DialogActions& Owner;
        ~Invocation() {
            if (Owner.Ticket) Owner.Window.EndModal(*Owner.Ticket);
            Owner.Ticket.reset(); Owner.Executing = Owner.PreserveSelections = false; Owner.EditSelections.clear(); Owner.Window.Invalidate();
        }
    } invocation{*this};
    Run(command);
    return Rejected ? SALLY_ACTION_STALE_ORIGIN : SALLY_ACTION_OK;
}
bool DialogActions::Continuation(bool keepGuard)
{
    if (!plugin_actions::GetConnection()) return true;
    if (!Ticket) { Rejected = true; return false; }
    const auto ticket = *Ticket; Ticket.reset();
    if (!Window.EndModal(ticket)) { Rejected = true; return false; }
    if (keepGuard)
    {
        Ticket = Window.BeginModal();
        if (!Ticket) { Rejected = true; return false; }
    }
    return true;
}
bool DialogActions::Message(UINT message, WPARAM low, LPARAM high)
{
    if (!Window.Connected()) return false;
    if (message == WM_COMMAND && HIWORD(low) == EN_CHANGE)
    {
        const auto edit = reinterpret_cast<HWND>(high);
        if (edit && (GetWindowLongPtrW(edit, GWL_STYLE) & ES_PASSWORD)) Window.Invalidate();
    }
    if (message == WM_INITMENUPOPUP && !HIWORD(high) && reinterpret_cast<HMENU>(low) != GetSystemMenu(Owner, FALSE) && !MenuActive)
    {
        MenuCaptured = Window.CaptureMenu(MenuOrigin); MenuActive = MenuPending = true; MenuDelivered = false;
        RefreshMenu(reinterpret_cast<HMENU>(low));
    }
    if (message == WM_EXITMENULOOP && MenuActive) { Window.EndMenu(); MenuActive = false; }
    if (message == WM_DESTROY) Window.Close();
    if ((Executing || Window.Busy()) && (message == WM_CLOSE || (message == WM_COMMAND && (LOWORD(low) == IDOK || LOWORD(low) == IDCANCEL)))) return true;
    return false;
}
unsigned DialogActions::TrackMenu(HMENU menu, UINT flags, int x, int y)
{
    if (!plugin_actions::GetConnection()) return TrackPopupMenuEx(menu, flags | TPM_RETURNCMD | TPM_NONOTIFY, x, y, Owner, nullptr);
    SallyActionOriginV1 origin{}, opening{};
    const bool invoked = Window.CopyInvocationOrigin(opening);
    if (!Window.CaptureMenu(origin)) return 0;
    if (invoked) origin = opening;
    const auto command = TrackPopupMenuEx(menu, flags | TPM_RETURNCMD | TPM_NONOTIFY, x, y, Owner, nullptr);
    Window.EndMenu();
    if (command) Window.Route(command, &origin);
    return 0;
}
void DialogActions::RefreshMenu(HMENU menu)
{
    if (!menu || !Window.Connected()) return;
    for (int i = 0; i < GetMenuItemCount(menu); ++i)
    {
        if (const auto child = GetSubMenu(menu, i)) RefreshMenu(child);
        const auto command = GetMenuItemID(menu, i);
        const auto action = Lookup(command);
        if (!action) continue;
        if (Context == L"sfx" && command == CM_SFX_LASTUSED)
            EnableMenuItem(menu, command, MF_BYCOMMAND | (LastUsed().Read()->Value ? MF_ENABLED : MF_GRAYED));
        const auto length = GetMenuStringW(menu, command, nullptr, 0, MF_BYCOMMAND);
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        text.resize(GetMenuStringW(menu, command, text.data(), static_cast<int>(text.size()), MF_BYCOMMAND));
        text = Window.MenuLabel(command, text.c_str());
        MENUITEMINFOW item{}; item.cbSize = sizeof(item); item.fMask = MIIM_STRING;
        item.dwTypeData = text.data(); SetMenuItemInfoW(menu, command, FALSE, &item);
    }
}
void DialogActions::SetFavorites(FavoriteSnapshot values)
{
    FavoriteGeneration = values.Generation; MenuFavorites = std::move(values.Values);
    Window.Invalidate(); if (Window.Connected()) PublishFavorites();
}
bool DialogActions::FavoriteAvailable(unsigned command) const
{
    const auto index = command - FavoriteCommandFirst;
    return FavoritesReady && command >= FavoriteCommandFirst && index < MenuFavorites.size() && Favorites().Read()->Generation == FavoriteGeneration;
}
bool DialogActions::PublishFavorites()
{
    const auto connection = plugin_actions::GetConnection();
    if (!connection || !Window.Connected()) return FavoritesReady = false;
    const auto snapshot = Favorites().Read();
    std::vector<std::wstring> identities;
    for (const auto& row : snapshot->Values) identities.push_back(row.Identity);
    FavoritesReady = Publisher.Synchronize(connection->Host, connection->Connection, Window.Token(), snapshot->Generation, L"sfx", identities, [&] {
        std::vector<std::wstring> labels(snapshot->Values.size());
        std::vector<SallyActionMetadataV1> rows(snapshot->Values.size());
        std::vector<const SallyActionMetadataV1*> pointers;
        const auto context = plugin_actions::Text(L"sfx");
        const auto prefix = LangStr(IDS_ACTION_FAVORITE_PREFIX);
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const auto& value = snapshot->Values[i];
            labels[i] = prefix + ZipTextToWide(value.Value.Name);
            auto& row = rows[i]; row.Size = sizeof(row); row.Version = SALLY_ACTIONS_ABI_V1;
            row.Id = plugin_actions::Text(value.Identity.c_str()); row.Adapter = value.Adapter;
            row.Label = plugin_actions::Text(labels[i].c_str()); row.CategoryResource = IDS_PLUGINNAME;
            row.Contexts = &context; row.ContextCount = 1; pointers.push_back(&row);
        }
        return connection->Host.ReplaceDynamicActions(connection->Connection, pointers.data(), static_cast<std::uint32_t>(pointers.size()));
    }, true);
    return FavoritesReady;
}
}
#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
