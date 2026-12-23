// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
using namespace sally::renamer_actions;
using sally::plugin_actions::DialogActionWindow;
sally::plugin_actions::ActionState::Fields CConfigDialog::ActionSnapshot()
{
    auto fields = DialogActionWindow::Controls(HWindow, {IDE_COMMAND, IDE_ARGUMENTS, IDE_INITDIR, IDC_CONFIRMESCCLOSE});
    fields.push_back({0, static_cast<std::uint64_t>(CustomFont), std::wstring(Font.lfFaceName)});
    fields.push_back({1, static_cast<std::uint64_t>(static_cast<std::uint32_t>(Font.lfHeight)), {}});
    fields.push_back({2, static_cast<std::uint64_t>(static_cast<std::uint32_t>(Font.lfWidth)), {}});
    fields.push_back({3, static_cast<std::uint64_t>(static_cast<std::uint32_t>(Font.lfEscapement)), {}});
    fields.push_back({4, static_cast<std::uint64_t>(static_cast<std::uint32_t>(Font.lfOrientation)), {}});
    fields.push_back({5, static_cast<std::uint64_t>(static_cast<std::uint32_t>(Font.lfWeight)), {}});
    fields.push_back({6, static_cast<std::uint64_t>(Font.lfItalic) | (static_cast<std::uint64_t>(Font.lfUnderline) << 8) |
        (static_cast<std::uint64_t>(Font.lfStrikeOut) << 16) | (static_cast<std::uint64_t>(Font.lfCharSet) << 24) |
        (static_cast<std::uint64_t>(Font.lfOutPrecision) << 32) | (static_cast<std::uint64_t>(Font.lfClipPrecision) << 40) |
        (static_cast<std::uint64_t>(Font.lfQuality) << 48) | (static_cast<std::uint64_t>(Font.lfPitchAndFamily) << 56), {}});
    for (const auto id : {IDE_COMMAND, IDE_ARGUMENTS, IDE_INITDIR})
    {
        DWORD first = 0, last = 0;
        SendDlgItemMessageW(HWindow, id, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
        fields.push_back({static_cast<unsigned>(id), (static_cast<std::uint64_t>(first) << 32) | last, {}});
    }
    return fields;
}
bool CConfigDialog::InitializeActions()
{
    if (!sally::plugin_actions::GetConnection()) return true;
    NamedActions.TrackEditSelectionWrites();
    return NamedActions.Initialize(sally::plugin_actions::GetConnection(), HWindow, L"configuration", LangStr(IDS_ACTION_PALETTE).c_str(),
        PaletteCommand, Lookup, Adapter, [this] { return ActionSnapshot(); }, [this](unsigned cmd) { return ActionAvailable(cmd); },
        [this](unsigned cmd) { return ExecuteAction(cmd); });
}
bool CConfigDialog::ActionAvailable(unsigned command)
{
    const auto entry = sally::renamer_actions::Command(L"configuration", command);
    return entry && !NamedExecuting;
}
void CConfigDialog::TrackActions(unsigned command)
{
    const bool connected = sally::plugin_actions::GetConnection() != nullptr;
    SallyActionOriginV1 origin{};
    if (connected && !NamedActions.CaptureMenu(origin)) return;
    unsigned selected = 0;
    {
        struct Popup { DialogActionWindow& Owner; bool Connected; ~Popup() { if (Connected) Owner.EndMenu(); } } popup{NamedActions, connected};
        const auto menu = SalGUI->CreateMenuPopup();
        if (!menu) return;
        struct Menu { CGUIMenuPopupAbstract* Value; ~Menu() { SalGUI->DestroyMenuPopup(Value); } } native{menu};
        std::size_t count = 0; const auto entries = Definitions(count);
        const unsigned edit = command == IDB_BROWSE ? IDE_COMMAND : command == IDB_ARGHELP ? IDE_ARGUMENTS : IDE_INITDIR;
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto& entry = entries[i];
            const bool font = command == IDB_FONT && (entry.Command == CMD_FONT || entry.Command == CMD_AUTOFONT);
            if (wcscmp(entry.Context, L"configuration") || (!font && (command == IDB_FONT || !entry.Expansion || entry.Edit != edit))) continue;
            auto label = LangStr(entry.Label);
            if (connected) label = NamedActions.MenuLabel(entry.Command, label.c_str());
            MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STRING;
            item.Type = MNTT_IT; item.ID = entry.Command; item.String = label.data();
            menu->InsertItem(menu->GetItemCount(), TRUE, &item);
        }
        if (command == IDB_FONT) { menu->CheckItem(CMD_FONT, FALSE, CustomFont); menu->CheckItem(CMD_AUTOFONT, FALSE, !CustomFont); }
        RECT rectangle{}; GetWindowRect(GetDlgItem(HWindow, command), &rectangle);
        selected = menu->Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON | MENU_TRACK_NONOTIFY, rectangle.right, rectangle.top, HWindow, nullptr);
    }
    if (selected) { if (connected) NamedActions.Route(selected, &origin); else ExecuteAction(selected); }
}

SallyActionStatusV1 CConfigDialog::ExecuteAction(unsigned command)
{
    if (!ActionAvailable(command)) return SALLY_ACTION_UNAVAILABLE;
    if (command == IDB_BROWSE || command == IDB_ARGHELP || command == IDB_INITDIRHELP || command == IDB_FONT)
    { TrackActions(command); return SALLY_ACTION_OK; }
    struct Invocation
    {
        CConfigDialog& Owner;
        ~Invocation() { Owner.NamedExecuting = false; Owner.NamedActions.Invalidate(); }
    } invocation{*this};
    NamedExecuting = true;
    const bool connected = sally::plugin_actions::GetConnection() != nullptr;
    DialogActionWindow::ModalOperation modal(NamedActions);
    if (connected && !modal) return SALLY_ACTION_UNAVAILABLE;
    if (command == CMD_AUTOFONT)
    {
        if (connected && !modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
        CustomFont = FALSE; return SALLY_ACTION_OK;
    }
    if (command == CMD_FONT)
    {
        auto font = Font;
        CHOOSEFONT choice{}; choice.lStructSize = sizeof(choice); choice.hwndOwner = HWindow;
        choice.lpLogFont = &font; choice.iPointSize = 10;
        choice.Flags = CF_SCREENFONTS | CF_ENABLEHOOK | CF_FORCEFONTEXIST | (CustomFont ? CF_INITTOLOGFONTSTRUCT : 0);
        choice.lpfnHook = ComDlgHookProc;
        const bool accepted = ChooseFont(&choice) != 0;
        if (connected && !modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
        if (accepted) { Font = font; CustomFont = TRUE; }
        return SALLY_ACTION_OK;
    }
    const auto entry = sally::renamer_actions::Command(L"configuration", command);
    if (!entry || !entry->Expansion) return SALLY_ACTION_MISSING;
    std::wstring text;
    if (entry->Edit == IDE_COMMAND && entry->Expansion == 1)
    {
        text = SPLGetDlgItemTextOwned(HWindow, IDE_COMMAND);
        const bool accepted = ShowOpenFileDialog(HWindow, nullptr, LangStr(IDS_EXEFILES).c_str(), text) != FALSE;
        if (connected && !modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
        if (accepted) SetDlgItemTextW(HWindow, IDE_COMMAND, text.c_str());
        return SALLY_ACTION_OK;
    }
    if (entry->Expansion == 30) text = L"$[]";
    else
    {
        const unsigned offset = entry->Edit == IDE_COMMAND ? 2 : 1;
        text = L"$(" + std::wstring(entry->Variables[entry->Expansion - offset].Name) + L")";
    }
    if (connected && !modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
    SendDlgItemMessageW(HWindow, entry->Edit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(text.c_str()));
    return SALLY_ACTION_OK;
}
