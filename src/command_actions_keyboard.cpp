// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "command_actions_keyboard.h"
#include "command_actions_native.h"
#include "common/commands/CommandSearch.h"
#include "common/commands/CompositionChordGuard.h"
#include "common/commands/CompositionNativeInput.h"
#include "cfgdlg.h"
#include "darkmode.h"
#include "common/DialogFont.h"
#include "common/unicode/helpers.h"
#include <algorithm>

namespace sally::commands
{
namespace
{
enum { QueryLabel = 14700, Query, Commands, BindingLabel, Bindings, ContextLabel, Context,
    Record, Recorded, Add, Replace, Remove, Reset, Swap, Apply, Status };
struct Editor
{
    CoreActionHost& Host;
    const std::shared_ptr<const CommandCatalog> Catalogue;
    BindingSettings Applied;
    std::unique_ptr<BindingDraft> Draft;
    std::vector<SearchRecord> Rows;
    std::vector<SearchHit> Hits;
    std::vector<std::wstring> Contexts;
    std::vector<Chord> Reserved;
    struct Collision { std::wstring Id; std::size_t Index; };
    std::vector<Collision> Collisions;
    std::wstring Selected, ContextAction;
    Chord Key;
    bool Recording = false, Composing = false, Updating = false, Closing = false;
    CompositionChordGuard CompositionKeys;
    HWND Window = nullptr;
    HFONT Font = nullptr;
    int Unit = 16;
    int ScrollPosition = 0, ContentHeight = 0, WheelRemainder = 0;
    bool LayingOut = false;
    Editor(CoreActionHost& host, std::wstring action, std::vector<Chord> reserved)
        : Host(host), Catalogue(host.Catalog()), Applied(host.Settings()),
          Draft(std::make_unique<BindingDraft>(*Catalogue, host.Preset(), Applied)), Reserved(std::move(reserved)), Selected(std::move(action)) {}
    ~Editor() { if (Font) DeleteObject(Font); }
    void Finish(int result)
    {
        // List-view teardown sends synchronous selection notifications while
        // its selected rows still exist. Do not rebuild a disappearing editor.
        Closing = true;
        Recording = Composing = false;
        EndDialog(Window, result);
    }
    HWND Control(int id) const { return GetDlgItem(Window, id); }
    int Scale(int value) const { return MulDiv(value, Unit, 16); }
    std::wstring Text(int id) const
    {
        std::wstring value(static_cast<std::size_t>(GetWindowTextLengthW(Control(id))) + 1, L'\0');
        value.resize(GetWindowTextW(Control(id), value.data(), static_cast<int>(value.size())));
        return value;
    }
    void Detail(const std::wstring& message)
    {
        // This read-only, scrollable field also exposes a selected long name
        // hidden by list ellipsis. Keep errors/conflicts before the identity.
        std::wstring text = message;
        if (!Selected.empty())
        {
            if (!text.empty()) text += L"\r\n";
            text += Label(Selected);
            if (const auto action = Catalogue->Find(Selected); action && !action->Provider.empty())
                text += L"\r\n" + FormatStrW(LoadStrW(IDS_ACTION_DETAIL_FORMAT), LoadStrW(IDS_ACTION_PROVIDER), action->Provider.c_str());
        }
        SetWindowTextW(Control(Status), text.c_str());
    }
    void Message(unsigned id) { Detail(LoadStrW(id)); }
    std::wstring Label(const std::wstring& id) const
    {
        const auto action = Catalogue->Find(id);
        const auto label = action ? Host.Label(*action) : id;
        return DisplayActionText(label);
    }
    std::wstring ContextName(const std::wstring& context) const
    {
        if (context == L"core.main.panel.browse" || context == L"core.main.panel.typing" ||
            context == L"core.main.panel.tree" || context == L"core.main.panel.tree.browse" || context == L"core.main.panel.tree.typing")
        {
            const bool tree = context.rfind(L"core.main.panel.tree", 0) == 0;
            auto name = DisplayActionText(LoadStrW(tree ? IDS_TREE_TOGGLE : IDS_KEY_CONTEXT_PANEL));
            if (context != L"core.main.panel.tree")
                name += std::wstring(L" \u2014 ") + LoadStrW(context.find(L".typing") != std::wstring::npos ? IDS_FOLDER_TYPING : IDS_FOLDER_BROWSING);
            return name;
        }
        const std::pair<const wchar_t*, unsigned> names[] = {
            {L"core.main", IDS_KEY_CONTEXT_MAIN}, {L"core.main.panel", IDS_KEY_CONTEXT_PANEL},
            {L"core.main.edit", IDS_KEY_CONTEXT_TEXT}, {L"core.main.command-line", IDS_KEY_CONTEXT_COMMANDLINE},
            {L"core.find.criteria", IDS_ACTION_FIND_CRITERIA}, {L"core.find.settings", IDS_ACTION_FIND_SETTINGS},
            {L"core.find.settings.list", IDS_ACTION_FIND_SETTINGS_NAMES}, {L"core.find.ignore-list", IDS_ACTION_FIND_IGNORE_LIST},
            {L"core.find.ignore-list.list", IDS_ACTION_FIND_IGNORE_NAMES}, {L"core.find.messages", IDS_ACTION_FIND_LOG},
            {L"core.find.duplicates", IDS_ACTION_FIND_DUPLICATES},
            {L"core.find", IDS_KEY_CONTEXT_FIND}, {L"core.find.results", IDS_KEY_CONTEXT_RESULTS}, {L"core.viewer", IDS_KEY_CONTEXT_VIEWER}};
        for (const auto& name : names) if (context == name.first) return LoadStrW(name.second);
        return std::wstring(LoadStrW(IDS_KEY_CONTEXT_PLUGIN)) + L" \u2014 " + context.substr(context.find_last_of(L'.') + 1);
    }
    HWND AddControl(const wchar_t* type, const wchar_t* text, DWORD style, int id, DWORD extended = 0)
    {
        const auto control = CreateWindowExW(extended, type, text, WS_CHILD | WS_VISIBLE | style,
            0, 0, 1, 1, Window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), HInstance, nullptr);
        if (control) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(Font), FALSE);
        return control;
    }
    void SetupFont()
    {
        NONCLIENTMETRICSW metrics{}; metrics.cbSize = sizeof(metrics);
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
        const auto selectedFont = UseCustomConfigurationFont ? ConfigurationLogFont :
            Sally::Appearance::LocalizedDialogFont(metrics.lfMessageFont, LanguageID);
        const auto next = CreateFontIndirectW(&selectedFont);
        const auto previous = Font; Font = next;
        HDC dc = GetDC(Window); const auto old = SelectObject(dc, Font ? Font : GetStockObject(DEFAULT_GUI_FONT));
        TEXTMETRICW measured{}; GetTextMetricsW(dc, &measured); Unit = (std::max)(16, static_cast<int>(measured.tmHeight));
        SelectObject(dc, old); ReleaseDC(Window, dc);
        for (int id = QueryLabel; id <= Status; ++id) if (Control(id)) SendMessageW(Control(id), WM_SETFONT, reinterpret_cast<WPARAM>(Font), TRUE);
        for (int id : {IDOK, IDCANCEL}) if (Control(id)) SendMessageW(Control(id), WM_SETFONT, reinterpret_cast<WPARAM>(Font), TRUE);
        if (previous) DeleteObject(previous);
    }
    void Layout()
    {
        if (LayingOut) return;
        LayingOut = true;
        struct FinishLayout { bool& Active; ~FinishLayout() { Active = false; } } finish{LayingOut};
        RECT client{}; GetClientRect(Window, &client);
        ContentHeight = (std::max<int>)(client.bottom, Scale(380));
        ShowScrollBar(Window, SB_VERT, ContentHeight > client.bottom);
        GetClientRect(Window, &client);
        ScrollPosition = (std::max)(0, (std::min<int>)(ScrollPosition, ContentHeight - client.bottom));
        SCROLLINFO scroll{sizeof(scroll), SIF_RANGE | SIF_PAGE | SIF_POS};
        scroll.nMax = ContentHeight - 1; scroll.nPage = client.bottom; scroll.nPos = ScrollPosition;
        SetScrollInfo(Window, SB_VERT, &scroll, TRUE);
        client.bottom = ContentHeight;
        const int pad = Scale(16), gap = Scale(8), right = client.right / 2 + gap, width = client.right - right - pad;
        const int bottom = client.bottom - pad;
        int status = bottom - Scale(100), top = Scale(88), statusHeight = Scale(58);
        const bool compact = top + Scale(324) + gap > status;
        if (compact)
        {
            top = Scale(76);
            statusHeight = Scale(36);
            status = bottom - Scale(28) - gap - statusHeight;
        }
        auto move = [&](int id, int x, int y, int w, int h) { MoveWindow(Control(id), x, y - ScrollPosition, (std::max)(1, w), (std::max)(1, h), TRUE); };
        move(QueryLabel, pad, pad, client.right - 2 * pad, Scale(20));
        move(Query, pad, Scale(42), client.right - 2 * pad, Scale(30));
        move(Commands, pad, top, right - 2 * pad, status - top - gap);
        if (compact)
        {
            // Keep the footer and provider/details field visible at large text
            // sizes. The alias list scrolls instead of forcing an off-screen form.
            const int label = Scale(18), row = Scale(26), labelGap = Scale(4);
            const int aliases = (std::max)(Scale(28), (std::min)(Scale(112), status - gap - top - Scale(180)));
            int y = top;
            move(BindingLabel, right, y, width, label); y += label + labelGap;
            move(Bindings, right, y, width, aliases); y += aliases + gap;
            move(ContextLabel, right, y, width, label); y += label + labelGap;
            move(Context, right, y, width, Scale(180)); y += row + gap;
            move(Record, right, y, Scale(132), row);
            move(Recorded, right + Scale(140), y, width - Scale(140), row); y += row + gap;
            const int button = (width - 3 * gap) / 4;
            const int edits[] = {Add, Replace, Remove, Reset};
            for (int index = 0; index < 4; ++index) move(edits[index], right + index * (button + gap), y, button, row);
            y += row + gap;
            move(Swap, right, y, width, row);
        }
        else
        {
            move(BindingLabel, right, top, width, Scale(20));
            move(Bindings, right, top + Scale(24), width, Scale(112));
            move(ContextLabel, right, top + Scale(146), width, Scale(20));
            move(Context, right, top + Scale(170), width, Scale(180));
            move(Record, right, top + Scale(212), Scale(132), Scale(28));
            move(Recorded, right + Scale(140), top + Scale(212), width - Scale(140), Scale(28));
            const int button = (width - 3 * gap) / 4;
            const int edits[] = {Add, Replace, Remove, Reset};
            for (int index = 0; index < 4; ++index) move(edits[index], right + index * (button + gap), top + Scale(254), button, Scale(28));
            move(Swap, right, top + Scale(296), width, Scale(28));
        }
        move(Status, pad, status, client.right - 2 * pad, statusHeight);
        const int wide = Scale(110);
        move(Apply, client.right - pad - 3 * wide - 2 * gap, bottom - Scale(28), wide, Scale(28));
        move(IDOK, client.right - pad - 2 * wide - gap, bottom - Scale(28), wide, Scale(28));
        move(IDCANCEL, client.right - pad - wide, bottom - Scale(28), wide, Scale(28));
        ListView_SetColumnWidth(Control(Commands), 0, right - 2 * pad - Scale(26));
    }
    void ScrollTo(int position)
    {
        RECT client{}; GetClientRect(Window, &client);
        const int next = (std::max)(0, (std::min<int>)(position, ContentHeight - client.bottom));
        if (next == ScrollPosition) return;
        ScrollPosition = next;
        Layout(); InvalidateRect(Window, nullptr, TRUE);
    }
    void RevealFocus(HWND control)
    {
        if (GetFocus() != control || GetParent(control) != Window || Control(GetDlgCtrlID(control)) != control) return;
        RECT bounds{}, client{};
        if (!GetWindowRect(control, &bounds) || !GetClientRect(Window, &client)) return;
        MapWindowPoints(nullptr, Window, reinterpret_cast<POINT*>(&bounds), 2);
        if (bounds.top < 0 || bounds.bottom - bounds.top > client.bottom)
            ScrollTo(ScrollPosition + bounds.top - Scale(8));
        else if (bounds.bottom > client.bottom)
            ScrollTo(ScrollPosition + bounds.bottom - client.bottom + Scale(8));
    }
    static LRESULT CALLBACK Viewport(HWND window, UINT message, WPARAM command, LPARAM parameter, UINT_PTR id, DWORD_PTR data)
    {
        auto& state = *reinterpret_cast<Editor*>(data);
        if (message == WM_NCDESTROY) RemoveWindowSubclass(window, Viewport, id);
        const auto result = DefSubclassProc(window, message, command, parameter);
        if (message == WM_SETFOCUS && !state.Closing)
            PostMessageW(state.Window, WM_APP + 0x1051, reinterpret_cast<WPARAM>(window), 0);
        return result;
    }
    bool Current()
    {
        if (Host.Catalog() == Catalogue && Host.Settings() == Applied) return true;
        Message(IDS_KEY_CHANGED); return false;
    }
    int BindingIndex() const { return static_cast<int>(SendMessageW(Control(Bindings), LB_GETCURSEL, 0, 0)); }
    std::wstring BindingContext() const
    {
        const auto index = SendMessageW(Control(Context), CB_GETCURSEL, 0, 0);
        return index >= 0 && static_cast<std::size_t>(index) < Contexts.size() ? Contexts[index] : std::wstring{};
    }
    void Conflicts()
    {
        Collisions.clear();
        const auto context = BindingContext();
        if (Key.Valid() && !context.empty())
            for (const auto& pair : Draft->Effective())
                for (std::size_t index = 0; index < pair.second.size(); ++index)
                    if (!(pair.first == Selected && static_cast<int>(index) == BindingIndex()) && pair.second[index].Key == Key &&
                        Catalogue->Graph().Overlaps(context, pair.second[index].Context)) Collisions.push_back({pair.first, index});
        EnableWindow(Control(Swap), !Recording && BindingIndex() >= 0 && Collisions.size() == 1 && Collisions[0].Id != Selected);
        if (!Collisions.empty())
        {
            std::wstring message = LoadStrW(IDS_KEY_CONFLICT);
            for (const auto& collision : Collisions) message += L"\r\n" + Label(collision.Id);
            if (Collisions.size() > 1) message += L"\r\n" + std::wstring(LoadStrW(IDS_KEY_MULTI));
            Detail(message);
        }
    }
    void ShowBindings()
    {
        const auto previousContext = ContextAction == Selected ? BindingContext() : std::wstring{};
        ContextAction = Selected;
        Updating = true;
        SendMessageW(Control(Bindings), LB_RESETCONTENT, 0, 0);
        SendMessageW(Control(Context), CB_RESETCONTENT, 0, 0);
        Contexts.clear();
        const auto action = Catalogue->Find(Selected);
        if (action)
        {
            for (const auto& context : Catalogue->Graph().SubtreeIntervals())
                if (Catalogue->Supports(*action, context.first))
                {
                    Contexts.push_back(context.first);
                    const auto label = ContextName(context.first);
                    SendMessageW(Control(Context), CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
                }
            const auto effective = Draft->Effective();
            for (const auto& binding : effective.at(Selected))
            {
                const auto label = FormatActionChord(binding.Key) + L" \u2014 " + ContextName(binding.Context);
                SendMessageW(Control(Bindings), LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            }
            SendMessageW(Control(Bindings), LB_SETCURSEL, 0, 0);
            // Removing the last alias must retain its selected scope. With no
            // prior selection, prefer the action's declared scope rather than
            // an alphabetically earlier descendant (for example directory).
            const auto preferred = previousContext.empty() && !action->Contexts.empty() ? action->Contexts.front() : previousContext;
            const auto found = std::find(Contexts.begin(), Contexts.end(), preferred);
            SendMessageW(Control(Context), CB_SETCURSEL, found == Contexts.end() ? 0 : found - Contexts.begin(), 0);
        }
        EnableWindow(Control(Record), action != nullptr);
        EnableWindow(Control(Reset), action != nullptr);
        EnableWindow(Control(Remove), BindingIndex() >= 0);
        EnableWindow(Control(Replace), Key.Valid() && BindingIndex() >= 0);
        EnableWindow(Control(Add), Key.Valid() && action != nullptr);
        Updating = false;
        BindingSelected();
        if (Collisions.empty()) Detail({});
    }
    void BindingSelected()
    {
        const auto index = BindingIndex();
        const auto effective = Draft->Effective();
        const auto row = effective.find(Selected);
        if (row != effective.end() && index >= 0 && static_cast<std::size_t>(index) < row->second.size())
        {
            const auto found = std::find(Contexts.begin(), Contexts.end(), row->second[index].Context);
            if (found != Contexts.end()) SendMessageW(Control(Context), CB_SETCURSEL, found - Contexts.begin(), 0);
        }
        EnableWindow(Control(Remove), index >= 0);
        EnableWindow(Control(Replace), Key.Valid() && index >= 0);
        Conflicts();
    }
    void Filter()
    {
        Updating = true;
        Hits = SearchLiteralNames(Rows, Text(Query), false);
        ListView_DeleteAllItems(Control(Commands));
        int selected = 0;
        for (std::size_t index = 0; index < Hits.size(); ++index)
        {
            const auto& row = Rows[Hits[index].Index];
            LVITEMW item{}; item.mask = LVIF_TEXT; item.iItem = static_cast<int>(index); item.pszText = const_cast<wchar_t*>(row.Name.c_str());
            ListView_InsertItem(Control(Commands), &item);
            if (row.Id == Selected) selected = item.iItem;
        }
        if (!Hits.empty())
        {
            ListView_SetItemState(Control(Commands), selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            Selected = Rows[Hits[selected].Index].Id;
            ListView_EnsureVisible(Control(Commands), selected, FALSE);
        }
        else Selected.clear();
        Updating = false;
        ShowBindings();
    }
    bool Allowed()
    {
        if (!Current() || !Catalogue->Find(Selected) || !Key.Valid() || BindingContext().empty()) return false;
        if (Host.IsShortcutReserved({BindingContext(), Key}) || std::find(Reserved.begin(), Reserved.end(), Key) != Reserved.end())
        { Message(IDS_KEY_RESERVED); return false; }
        return true;
    }
    void Edit(int command)
    {
        if (!Current()) return;
        bool changed = false;
        const auto index = BindingIndex();
        if (command == Remove && index >= 0) changed = Draft->Remove(Selected, index);
        else if (command == Reset) changed = Draft->Reset(Selected);
        else
        {
            if (!Allowed()) return;
            Conflicts();
            if (command == Swap && index >= 0 && Collisions.size() == 1 && Collisions[0].Id != Selected)
                changed = Draft->Swap(Selected, index, Collisions[0].Id, Collisions[0].Index);
            else if (Collisions.empty())
                changed = command == Add ? Draft->Add(Selected, {BindingContext(), Key}) :
                    index >= 0 && Draft->Replace(Selected, index, {BindingContext(), Key});
            else return; // the explanation is visible before any mutation
        }
        if (!changed) { Message(IDS_KEY_INVALID); return; }
        ShowBindings(); Message(IDS_KEY_DRAFT);
    }
    void Commit(bool save)
    {
        if (!Current()) return;
        bool applied = false;
        if (!save) applied = Host.Apply(Draft->Settings());
        else if (gRegistry && SALAMANDER_ROOT_REG && LoadSaveToRegistryMutex.TryEnter())
        {
            HKEY root = nullptr, configuration = nullptr;
            if (gRegistry->CreateKey(HKEY_CURRENT_USER, SALAMANDER_ROOT_REG, root).success &&
                gRegistry->CreateKey(root, SALAMANDER_CONFIG_REG, configuration).success)
                applied = Host.SaveAndApply(configuration, Draft->Settings()).success;
            if (configuration) gRegistry->CloseKey(configuration);
            if (root) gRegistry->CloseKey(root);
            LoadSaveToRegistryMutex.Leave();
        }
        if (!applied) { Message(save ? IDS_KEY_SAVE_FAILED : IDS_KEY_INVALID); return; }
        Applied = Host.Settings();
        Draft = std::make_unique<BindingDraft>(*Catalogue, Host.Preset(), Applied);
        if (save) Finish(IDOK);
        else { ShowBindings(); Message(IDS_KEY_APPLIED); }
    }
    void RecordKey(Chord chord)
    {
        if (!chord.Valid()) return;
        Key = chord; Recording = false;
        SendMessageW(Control(Record), BM_SETCHECK, BST_UNCHECKED, 0);
        SetWindowTextW(Control(Recorded), FormatActionChord(Key).c_str());
        EnableWindow(Control(Add), !Selected.empty()); EnableWindow(Control(Replace), BindingIndex() >= 0);
        Message(IDS_KEY_DRAFT); Conflicts();
    }
    static LRESULT CALLBACK Recorder(HWND window, UINT message, WPARAM command, LPARAM parameter, UINT_PTR id, DWORD_PTR value)
    {
        auto& state = *reinterpret_cast<Editor*>(value);
        if (ObserveCompositionInput(window, message, command)) return 0;
        if (state.Closing)
        {
            if (message == WM_NCDESTROY) RemoveWindowSubclass(window, Recorder, id);
            return DefSubclassProc(window, message, command, parameter);
        }
        if (message == WM_IME_STARTCOMPOSITION) state.Composing = true;
        if (message == WM_IME_ENDCOMPOSITION) state.Composing = false;
        if (message == WM_INPUTLANGCHANGE) state.Composing = false;
        if (message == WM_KILLFOCUS || message == WM_INPUTLANGCHANGE) state.CompositionKeys.Reset();
        const bool key = message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_KEYUP || message == WM_SYSKEYUP;
        const bool protectedInput = key ? state.CompositionKeys.Protect(reinterpret_cast<std::uintptr_t>(window),
            static_cast<unsigned>(command), message == WM_KEYDOWN || message == WM_SYSKEYDOWN, state.Composing,
            GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0 || GetKeyState(VK_MENU) < 0) : state.Composing || state.CompositionKeys.Pending() || CompositionTerminatorPending(window);
        if (message == WM_KILLFOCUS && state.Recording)
        {
            state.Recording = false; SendMessageW(state.Control(Record), BM_SETCHECK, BST_UNCHECKED, 0);
            state.Message(IDS_KEY_DRAFT);
        }
        if (message == WM_GETDLGCODE && (protectedInput || (window == state.Control(Recorded) && state.Recording))) return DLGC_WANTALLKEYS;
        if (window == state.Control(Recorded) && state.Recording && !protectedInput && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN))
        {
            if (command == VK_ESCAPE)
            {
                state.Recording = false; SendMessageW(state.Control(Record), BM_SETCHECK, BST_UNCHECKED, 0);
                state.Message(IDS_KEY_DRAFT); return 0;
            }
            if (command == VK_F4 && (GetKeyState(VK_MENU) & 0x8000))
            {
                state.Recording = false; SendMessageW(state.Control(Record), BM_SETCHECK, BST_UNCHECKED, 0);
                return DefSubclassProc(window, message, command, parameter);
            }
            if (command == VK_LWIN || command == VK_RWIN ||
                ((GetKeyState(VK_RMENU) & 0x8000) && (GetKeyState(VK_CONTROL) & 0x8000)))
            { state.Message(IDS_KEY_RESERVED); return 0; }
            if (!(parameter & (1L << 30)))
            {
                const auto modifiers = ((GetKeyState(VK_CONTROL) & 0x8000) ? sally::commands::Control : 0) |
                    ((GetKeyState(VK_SHIFT) & 0x8000) ? Shift : 0) | ((GetKeyState(VK_MENU) & 0x8000) ? Alt : 0) |
                    ((parameter & (1L << 24)) ? Extended : 0);
                state.RecordKey({static_cast<std::uint16_t>(command), static_cast<std::uint16_t>(modifiers)});
            }
            return 0;
        }
        if (message == WM_NCDESTROY) RemoveWindowSubclass(window, Recorder, id);
        return DefSubclassProc(window, message, command, parameter);
    }
    static INT_PTR CALLBACK Procedure(HWND window, UINT message, WPARAM command, LPARAM parameter)
    {
        auto* state = reinterpret_cast<Editor*>(GetWindowLongPtrW(window, DWLP_USER));
        if (message == WM_INITDIALOG)
        {
            state = reinterpret_cast<Editor*>(parameter); state->Window = window; SetWindowLongPtrW(window, DWLP_USER, parameter);
            SetWindowTextW(window, LoadStrW(IDS_KEY_TITLE)); state->SetupFont();
            state->AddControl(L"STATIC", LoadStrW(IDS_ACTION_SEARCH), 0, QueryLabel);
            state->AddControl(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, Query, WS_EX_CLIENTEDGE);
            const auto list = state->AddControl(WC_LISTVIEWW, LoadStrW(IDS_ACTION_COMMAND), WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER, Commands, WS_EX_CLIENTEDGE);
            ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
            LVCOLUMNW column{}; column.mask = LVCF_TEXT | LVCF_WIDTH; column.cx = 200; column.pszText = const_cast<wchar_t*>(LoadStrW(IDS_ACTION_COMMAND)); ListView_InsertColumn(list, 0, &column);
            state->AddControl(L"STATIC", LoadStrW(IDS_KEY_BINDINGS), 0, BindingLabel);
            state->AddControl(L"LISTBOX", L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, Bindings, WS_EX_CLIENTEDGE);
            state->AddControl(L"STATIC", LoadStrW(IDS_KEY_CONTEXT), 0, ContextLabel);
            state->AddControl(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, Context);
            state->AddControl(L"BUTTON", LoadStrW(IDS_KEY_RECORD), WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE, Record);
            state->AddControl(L"EDIT", L"", WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL, Recorded, WS_EX_CLIENTEDGE);
            const std::pair<int, unsigned> buttons[] = {{Add, IDS_KEY_ADD}, {Replace, IDS_KEY_REPLACE}, {Remove, IDS_KEY_REMOVE}, {Reset, IDS_KEY_RESET}, {Swap, IDS_KEY_SWAP}, {Apply, IDS_KEY_APPLY}, {IDOK, IDS_KEY_SAVE}, {IDCANCEL, IDS_ACTION_CANCEL}};
            for (const auto& button : buttons) state->AddControl(L"BUTTON", LoadStrW(button.second), WS_TABSTOP | (button.first == IDOK ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), button.first);
            state->AddControl(L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, Status);
            if (!list || !state->Control(Recorded) || !SetWindowSubclass(state->Control(Recorded), Recorder, 1, reinterpret_cast<DWORD_PTR>(state)) ||
                !SetWindowSubclass(state->Control(Query), Recorder, 1, reinterpret_cast<DWORD_PTR>(state))) { state->Finish(IDCANCEL); return TRUE; }
            for (auto child = GetWindow(window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
                if (!SetWindowSubclass(child, Viewport, 2, reinterpret_cast<DWORD_PTR>(state))) { state->Finish(IDCANCEL); return TRUE; }
            for (const auto& pair : state->Catalogue->All()) state->Rows.push_back({pair.first, state->Label(pair.first), pair.second.Category, pair.second.Aliases, true, {}, pair.second.Provider});
            DarkMode_ApplyTitleBar(window); DarkMode_ApplyListTreeThemeRecursive(window);
            RECT parent{}; GetWindowRect(GetParent(window), &parent); MONITORINFO monitor{}; monitor.cbSize = sizeof(monitor); GetMonitorInfoW(MonitorFromWindow(GetParent(window), MONITOR_DEFAULTTONEAREST), &monitor);
            const int width = (std::min<int>)(state->Scale(940), monitor.rcWork.right - monitor.rcWork.left - state->Scale(24));
            const int height = (std::min<int>)(state->Scale(630), monitor.rcWork.bottom - monitor.rcWork.top - state->Scale(24));
            SetWindowPos(window, nullptr, (std::max<int>)(monitor.rcWork.left, (std::min<int>)(parent.left + (parent.right - parent.left - width) / 2, monitor.rcWork.right - width)),
                (std::max<int>)(monitor.rcWork.top, (std::min<int>)(parent.top + state->Scale(40), monitor.rcWork.bottom - height)), width, height, SWP_NOZORDER | SWP_NOACTIVATE);
            state->Layout(); state->Filter(); state->Message(IDS_KEY_HINT); SetFocus(state->Control(Query));
            // A viewer thread may request this main-owned modal. Activate after
            // DialogBox has shown it, while Sally still owns foreground input.
            PostMessageW(window, WM_APP + 0x1050, 0, 0);
            return FALSE;
        }
        if (!state) return FALSE;
        if (message == WM_NCDESTROY)
        {
            state->Closing = true;
            SetWindowLongPtrW(window, DWLP_USER, 0);
            return FALSE;
        }
        if (message == WM_DESTROY) state->Closing = true;
        if (state->Closing) return FALSE;
        if (message == WM_APP + 0x1050)
        {
            DWORD foregroundProcess = 0;
            const auto foreground = GetForegroundWindow();
            GetWindowThreadProcessId(foreground, &foregroundProcess);
            if (foreground != window && foregroundProcess == GetCurrentProcessId() && IsWindowVisible(window) && IsWindowEnabled(window))
            {
                if (SetForegroundWindow(window)) SetFocus(state->Control(Query));
            }
            return TRUE;
        }
        if (message == WM_APP + 0x1051)
        {
            state->RevealFocus(reinterpret_cast<HWND>(command));
            return TRUE;
        }
        if (message == WM_VSCROLL && !parameter)
        {
            RECT client{}; GetClientRect(window, &client);
            SCROLLINFO scroll{sizeof(scroll), SIF_TRACKPOS}; GetScrollInfo(window, SB_VERT, &scroll);
            const int page = (std::max<int>)(state->Scale(28), client.bottom - state->Scale(28));
            switch (LOWORD(command))
            {
            case SB_LINEUP: state->ScrollTo(state->ScrollPosition - state->Scale(28)); break;
            case SB_LINEDOWN: state->ScrollTo(state->ScrollPosition + state->Scale(28)); break;
            case SB_PAGEUP: state->ScrollTo(state->ScrollPosition - page); break;
            case SB_PAGEDOWN: state->ScrollTo(state->ScrollPosition + page); break;
            case SB_TOP: state->ScrollTo(0); break;
            case SB_BOTTOM: state->ScrollTo(state->ContentHeight); break;
            case SB_THUMBPOSITION:
            case SB_THUMBTRACK: state->ScrollTo(scroll.nTrackPos); break;
            }
            return TRUE;
        }
        if (message == WM_MOUSEWHEEL && state->ContentHeight)
        {
            RECT client{}; GetClientRect(window, &client);
            if (state->ContentHeight > client.bottom)
            {
                state->WheelRemainder += GET_WHEEL_DELTA_WPARAM(command);
                const int steps = state->WheelRemainder / WHEEL_DELTA;
                state->WheelRemainder %= WHEEL_DELTA;
                state->ScrollTo(state->ScrollPosition - steps * state->Scale(28));
                return TRUE;
            }
        }
        if (message == WM_COMMAND)
        {
            const int id = LOWORD(command);
            if (id == Query && HIWORD(command) == EN_CHANGE) state->Filter();
            else if (id == Bindings && HIWORD(command) == LBN_SELCHANGE && !state->Updating) state->BindingSelected();
            else if (id == Context && HIWORD(command) == CBN_SELCHANGE) state->Conflicts();
            else if (id == Record)
            {
                state->Recording = IsDlgButtonChecked(window, Record) == BST_CHECKED;
                if (state->Recording) { state->Message(IDS_KEY_PRESS); SetFocus(state->Control(Recorded)); }
            }
            else if (id == Add || id == Replace || id == Remove || id == Reset || id == Swap) state->Edit(id);
            else if (id == Apply) state->Commit(false);
            else if (id == IDOK && !state->Recording && !state->Composing && !state->CompositionKeys.Pending() && !CompositionTerminatorPending(GetFocus())) state->Commit(true);
            else if (id == IDCANCEL && !state->Composing && !state->CompositionKeys.Pending() && !CompositionTerminatorPending(GetFocus()))
            {
                if (state->Recording) { state->Recording = false; SendMessageW(state->Control(Record), BM_SETCHECK, BST_UNCHECKED, 0); state->Message(IDS_KEY_DRAFT); }
                else state->Finish(IDCANCEL); // unapplied draft is discarded; Applied stays published
            }
            return TRUE;
        }
        if (message == WM_NOTIFY && reinterpret_cast<NMHDR*>(parameter)->idFrom == Commands && !state->Updating)
        {
            const int selected = ListView_GetNextItem(state->Control(Commands), -1, LVNI_SELECTED);
            if (selected >= 0 && static_cast<std::size_t>(selected) < state->Hits.size())
            { state->Selected = state->Rows[state->Hits[selected].Index].Id; state->ShowBindings(); }
        }
        if (message == WM_SIZE)
        {
            state->Layout();
            PostMessageW(window, WM_APP + 0x1051, reinterpret_cast<WPARAM>(GetFocus()), 0);
            return TRUE;
        }
        if (message == WM_GETMINMAXINFO)
        {
            auto& bounds = *reinterpret_cast<MINMAXINFO*>(parameter);
            const auto minimum = Sally::Appearance::DialogMinimumOnMonitor(window,
                {state->Scale(820), state->Scale(580)}, state->Scale(24));
            bounds.ptMinTrackSize = {minimum.cx, minimum.cy};
            return TRUE;
        }
        if (message == WM_CLOSE) { state->Finish(IDCANCEL); return TRUE; }
        if (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT || message == WM_CTLCOLORBTN || message == WM_CTLCOLORLISTBOX)
            if (const auto brush = DarkMode_GetDialogCtlColorBrush(message, reinterpret_cast<HDC>(command), reinterpret_cast<HWND>(parameter))) return reinterpret_cast<INT_PTR>(brush);
        return FALSE;
    }
};
}
void ShowKeyboardEditor(HWND owner, CoreActionHost& host, const std::wstring& action, const std::vector<Chord>& reservedShellChords)
{
    if (!owner || !IsWindowEnabled(owner) || GetWindowThreadProcessId(owner, nullptr) != GetCurrentThreadId()) return;
    Editor state(host, action, reservedShellChords);
    std::vector<DWORD> storage((sizeof(DLGTEMPLATE) + 3 * sizeof(WORD) + sizeof(DWORD) - 1) / sizeof(DWORD), 0);
    auto* dialog = reinterpret_cast<DLGTEMPLATE*>(storage.data());
    dialog->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_VSCROLL | DS_MODALFRAME;
    dialog->dwExtendedStyle = WS_EX_CONTROLPARENT; dialog->cx = 500; dialog->cy = 340;
    DialogBoxIndirectParamW(HInstance, dialog, owner, Editor::Procedure, reinterpret_cast<LPARAM>(&state));
}
}
