// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
extern CVarStrHelpMenuItem NewNameHelpMenu[], RegExpHelpMenu[], ReplaceHelpMenu[];
CGUIMenuPopupAbstract* CreateVarStrHelpMenu(CVarStrHelpMenuItem*, int&);
CVarStrHelpMenuItem* FindItem(CGUIMenuPopupAbstract*, DWORD);
using namespace sally::renamer_actions;
using sally::plugin_actions::DialogActionWindow;

sally::plugin_actions::ActionState::Fields CRenamerDialog::ActionSnapshot()
{
    auto fields = DialogActionWindow::Controls(HWindow, {IDC_MASK, IDC_SUBDIRS, IDC_MANUAL, IDC_NEWNAME, IDC_SEARCH, IDC_REPLACE,
        IDC_CASESENSITIVE, IDC_WHOLEWORDS, IDC_GLOBAL, IDC_REGEXP, IDC_NAMECASE, IDC_EXTCASE, IDC_PATHPART, IDC_EXCLUDEEXT, IDE_MANUAL});
    fields.push_back({0, static_cast<std::uint64_t>(ManualMode) | (static_cast<std::uint64_t>(WaitCursor) << 1) |
        (static_cast<std::uint64_t>(RenamerOptions.Spec) << 8) | (static_cast<std::uint64_t>(ProcessRenamed) << 16) |
        (static_cast<std::uint64_t>(ProcessNotRenamed) << 17) | (static_cast<std::uint64_t>(RemoveSourcePath) << 18), Root});
    const std::pair<unsigned, CComboboxEdit*> combos[] = {{IDC_NEWNAME, NewName}, {IDC_SEARCH, SearchFor}, {IDC_REPLACE, ReplaceWith}};
    for (const auto& combo : combos)
    {
        DWORD first = 0, last = 0; combo.second->GetSel(&first, &last);
        fields.push_back({combo.first, (static_cast<std::uint64_t>(first) << 32) | last, {}});
    }
    DWORD first = 0, last = 0;
    SendDlgItemMessageW(HWindow, IDE_MANUAL, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
    fields.push_back({IDE_MANUAL, (static_cast<std::uint64_t>(first) << 32) | last, {}});
    for (int i = 0; i < SourceFiles.Count; ++i)
    {
        const auto file = SourceFiles[i];
        fields.push_back({1, file->Size.Value, file->FullName});
        fields.push_back({2, static_cast<std::uint64_t>(file->Attr) | (static_cast<std::uint64_t>(file->State) << 32), {}});
        fields.push_back({3, (static_cast<std::uint64_t>(file->LastWrite.dwHighDateTime) << 32) | file->LastWrite.dwLowDateTime, {}});
    }
    for (int i = 0; i < UndoStack.Count; ++i)
    {
        const auto undo = UndoStack[i];
        fields.push_back({4, static_cast<std::uint64_t>(undo->IsDir) | (static_cast<std::uint64_t>(undo->Blocks) << 1) |
            (static_cast<std::uint64_t>(undo->Independent) << 2), undo->Source ? undo->Source : L""});
        fields.push_back({5, 0, undo->Target ? undo->Target : L""});
    }
    return fields;
}
bool CRenamerDialog::InitializeActions()
{
    if (!sally::plugin_actions::GetConnection()) return true;
    NamedActions.TrackEditSelectionWrites();
    return NamedActions.Initialize(sally::plugin_actions::GetConnection(), HWindow, L"rename", LangStr(IDS_ACTION_PALETTE).c_str(),
        PaletteCommand, Lookup, Adapter, [this] { return ActionSnapshot(); }, [this](unsigned cmd) { return ActionAvailable(cmd); },
        [this](unsigned cmd) { return ExecuteAction(cmd); }, false,
        [](HWND, unsigned key, bool control, bool shift, bool alt) { return key == VK_F1 && control && !shift && !alt; });
}
bool CRenamerDialog::ActionAvailable(unsigned command)
{
    if (NamedExecuting || NativeOperation || WaitCursor || !Preview) return false;
    const auto entry = sally::renamer_actions::Command(L"rename", command);
    if (!entry) return false;
    if (entry->Syntax || command == IDB_NEWNAME || command == IDB_SEARCH || command == IDB_REPLACE) return !ManualMode;
    switch (command)
    {
    case CMD_UNDO: return UndoStack.Count != 0;
    case CMD_STORELIST: case CMD_LOADLIST: case CMD_EDIT: case CMD_FILTER: return ManualMode;
    case CMD_RELATIVEPATH: return !Root.empty();
    case IDOK: case CMD_VALIDATE: return SourceFilesValid && SourceFiles.Count != 0;
    default: return true;
    }
}
bool CRenamerDialog::RouteAction(unsigned command)
{
    if (!sally::plugin_actions::GetConnection() || !Lookup(L"rename", command)) return false;
    if (NamedExecuting || NamedMenuActive) return true;
    if (NamedMenuPending)
    {
        if (NamedMenuCaptured && !NamedMenuDelivered) { NamedMenuDelivered = true; NamedActions.Route(command, &NamedMenuOrigin); }
        return true;
    }
    return NamedActions.Route(command);
}
SallyActionStatusV1 CRenamerDialog::ExecuteAction(unsigned command)
{
    if (!ActionAvailable(command)) return SALLY_ACTION_UNAVAILABLE;
    // Popup launchers route their selected leaf independently through its captured origin.
    if (command == IDB_NEWNAME || command == IDB_SEARCH || command == IDB_REPLACE) { TrackSyntax(command); return SALLY_ACTION_OK; }
    struct Invocation
    {
        CRenamerDialog& Owner;
        ~Invocation() { Owner.NamedExecuting = false; Owner.NamedActions.Invalidate(); }
    } invocation{*this};
    NamedExecuting = true; NamedRejected = false;
    const auto entry = sally::renamer_actions::Command(L"rename", command);
    if (entry && entry->Syntax)
    {
        DialogActionWindow::ModalOperation modal(NamedActions);
        if (!modal) return SALLY_ACTION_UNAVAILABLE;
        char text[1024]{};
        const bool selected = ExpandSyntax(HWindow, *entry, text);
        if (!modal.Finish()) return SALLY_ACTION_STALE_ORIGIN;
        if (!selected) return SALLY_ACTION_OK;
        if (entry->Edit != IDC_NEWNAME)
        {
            CheckDlgButton(HWindow, IDC_REGEXP, BST_CHECKED);
            CheckDlgButton(HWindow, IDC_WHOLEWORDS, BST_UNCHECKED);
            EnableWindow(GetDlgItem(HWindow, IDC_WHOLEWORDS), FALSE);
        }
        (entry->Edit == IDC_NEWNAME ? NewName : entry->Edit == IDC_SEARCH ? SearchFor : ReplaceWith)->ReplaceText(text);
        return SALLY_ACTION_OK;
    }
    if (command == IDHELP) { SG->OpenHtmlHelp(HWindow, HHCDisplayContext, IDH_BATCHRENAME, FALSE); return SALLY_ACTION_OK; }
    NativeCommand(command, reinterpret_cast<LPARAM>(GetDlgItem(HWindow, command)));
    return NamedRejected ? SALLY_ACTION_STALE_ORIGIN : SALLY_ACTION_OK;
}
bool CRenamerDialog::ProcessActionMessage(const MSG& message)
{
    if (!sally::plugin_actions::GetConnection()) return false;
    if (message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN || message.message == WM_LBUTTONDOWN || message.message == WM_RBUTTONDOWN)
        NamedMenuPending = NamedMenuDelivered = false;
    return NamedActions.HandleMessage(message);
}
namespace
{
void SyntaxLabels(DialogActionWindow& owner, unsigned edit, CGUIMenuPopupAbstract* menu)
{
    for (int index = 0; index < menu->GetItemCount(); ++index)
    {
        MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_ID | MENU_MASK_SUBMENU | MENU_MASK_CUSTOMDATA;
        if (!menu->GetItemInfo(index, TRUE, &item)) continue;
        if (item.SubMenu) SyntaxLabels(owner, edit, item.SubMenu);
        const auto syntax = reinterpret_cast<CVarStrHelpMenuItem*>(item.CustomData);
        const auto definition = syntax ? Syntax(edit, syntax) : nullptr;
        if (!definition) continue;
        auto label = owner.MenuLabel(definition->Command, LangStr(syntax->MenuItemStringID).c_str());
        item.Mask = MENU_MASK_STRING; item.String = label.data(); menu->SetItemInfo(index, TRUE, &item);
    }
}
}
void CRenamerDialog::TrackSyntax(unsigned command)
{
    const unsigned edit = command == IDB_NEWNAME ? IDC_NEWNAME : command == IDB_SEARCH ? IDC_SEARCH : IDC_REPLACE;
    auto table = command == IDB_NEWNAME ? NewNameHelpMenu : command == IDB_SEARCH ? RegExpHelpMenu : ReplaceHelpMenu;
    SallyActionOriginV1 origin{};
    if (!NamedActions.CaptureMenu(origin)) return;
    unsigned selectedCommand = 0;
    {
        struct Popup { DialogActionWindow& Owner; ~Popup() { Owner.EndMenu(); } } popup{NamedActions};
        int first = 1;
        const auto menu = CreateVarStrHelpMenu(table, first);
        if (!menu) return;
        struct Menu { CGUIMenuPopupAbstract* Value; ~Menu() { SalGUI->DestroyMenuPopup(Value); } } native{menu};
        SyntaxLabels(NamedActions, edit, menu);
        RECT rectangle{}; GetWindowRect(GetDlgItem(HWindow, command), &rectangle);
        const auto selected = menu->Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON | MENU_TRACK_NONOTIFY, rectangle.right, rectangle.top, HWindow, nullptr);
        const auto syntax = selected ? FindItem(menu, selected) : nullptr;
        if (const auto definition = syntax ? Syntax(edit, syntax) : nullptr) selectedCommand = definition->Command;
    }
    if (selectedCommand) NamedActions.Route(selectedCommand, &origin);
}
