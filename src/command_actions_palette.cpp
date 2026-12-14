// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "command_actions_palette.h"
#include "darkmode.h"
#include "common/DialogFont.h"
#include "common/commands/CompositionChordGuard.h"
#include "common/commands/CompositionNativeInput.h"
#include "common/unicode/helpers.h"
#include <algorithm>
#include <set>

namespace sally::commands
{
namespace
{
enum { SearchLabel = 14520, SearchEdit, ResultsList, AvailableOnly, StatusText, EditShortcut };
struct Palette
{
    const std::vector<NativePaletteItem>& Items;
    const std::vector<std::wstring>& Recents;
    const NativePaletteLifetime& Lifetime;
    std::vector<SearchRecord> Records;
    std::vector<SearchHit> Hits;
    NativePaletteResult Selected;
    HWND Window = nullptr, Edit = nullptr, List = nullptr;
    HFONT Font = nullptr;
    int FontHeight = 16;
    int ProviderWidth = 120;
    bool Composing = false, Updating = false, Closing = false;
    CompositionChordGuard CompositionKeys;
    ULONGLONG LastAvailability = 0;

    ~Palette() { if (Font) DeleteObject(Font); }
    int Scale(int value) const { return MulDiv(value, FontHeight, 16); }
    HWND Control(int id) const { return GetDlgItem(Window, id); }
    bool Alive() const { return !Closing && Window && GetWindowLongPtrW(Window, DWLP_USER) == reinterpret_cast<LONG_PTR>(this); }
    void Finish(int result)
    {
        if (!Alive()) return;
        Closing = true;
        if (result != IDOK) Selected = {};
        EndDialog(Window, result);
    }
    HWND Add(const wchar_t* type, const wchar_t* text, DWORD style, int id, DWORD extended = 0)
    {
        const auto control = CreateWindowExW(extended, type, text, WS_CHILD | WS_VISIBLE | style,
            0, 0, 1, 1, Window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), HInstance, nullptr);
        if (control) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(Font), FALSE);
        return control;
    }
    void SetFont()
    {
        NONCLIENTMETRICSW metrics{};
        metrics.cbSize = sizeof(metrics);
        using WindowDpi = UINT(WINAPI*)(HWND);
        const auto windowDpi = reinterpret_cast<WindowDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
        const auto dpi = windowDpi ? windowDpi(Window) : 96u;
        using ForDpi = BOOL(WINAPI*)(UINT, UINT, PVOID, UINT, UINT);
        const auto forDpi = reinterpret_cast<ForDpi>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SystemParametersInfoForDpi"));
        const bool obtained = forDpi ? forDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi) != FALSE :
            SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0) != FALSE;
        auto selectedFont = Sally::Appearance::LocalizedDialogFont(
            obtained ? metrics.lfMessageFont : Sally::Appearance::SystemDialogFont(dpi), LanguageID);
        auto font = CreateFontIndirectW(&selectedFont);
        const auto old = Font;
        Font = font;
        HDC dc = GetDC(Window);
        const auto previous = SelectObject(dc, Font ? Font : GetStockObject(DEFAULT_GUI_FONT));
        TEXTMETRICW text{};
        GetTextMetricsW(dc, &text);
        FontHeight = (std::max)(static_cast<int>(text.tmHeight), MulDiv(16, dpi, 96));
        ProviderWidth = Scale(120);
        std::set<std::wstring> providers{LoadStrW(IDS_ACTION_PROVIDER)};
        for (const auto& item : Items) providers.insert(item.Search.Provider);
        for (const auto& provider : providers)
        {
            SIZE extent{};
            if (GetTextExtentPoint32W(dc, provider.c_str(), static_cast<int>(provider.size()), &extent))
                ProviderWidth = (std::max<int>)(ProviderWidth, extent.cx + Scale(20));
        }
        SelectObject(dc, previous);
        ReleaseDC(Window, dc);
        const int controls[] = {SearchLabel, SearchEdit, ResultsList, AvailableOnly, StatusText, EditShortcut, IDOK, IDCANCEL};
        for (const int id : controls)
            if (Control(id)) SendMessageW(Control(id), WM_SETFONT, reinterpret_cast<WPARAM>(Font ? Font : GetStockObject(DEFAULT_GUI_FONT)), TRUE);
        if (old) DeleteObject(old);
    }
    void Layout()
    {
        RECT bounds{};
        GetClientRect(Window, &bounds);
        const int pad = Scale(16), width = bounds.right - 2 * pad, bottom = bounds.bottom - pad;
        const int button = Scale(102), row = Scale(28);
        // Finish all geometry changes before repainting overlapping old/new bounds.
        auto move = [&](int id, int x, int y, int w, int h) { MoveWindow(Control(id), x, y, (std::max)(1, w), (std::max)(1, h), FALSE); };
        move(SearchLabel, pad, pad, width, Scale(20));
        move(SearchEdit, pad, pad + Scale(24), width, Scale(30));
        move(AvailableOnly, pad, pad + Scale(62), width, Scale(25));
        const int top = pad + Scale(96), listBottom = bottom - Scale(128);
        move(ResultsList, pad, top, width, listBottom - top);
        move(StatusText, pad, listBottom + Scale(10), width, Scale(80));
        move(EditShortcut, pad, bottom - row, (std::min<int>)(Scale(240), bounds.right - 2 * pad - 2 * button - Scale(24)), row);
        move(IDOK, bounds.right - pad - 2 * button - Scale(8), bottom - row, button, row);
        move(IDCANCEL, bounds.right - pad - button, bottom - row, button, row);
        RECT client{};
        GetClientRect(List, &client);
        const int usable = (std::max<int>)(1, client.right - client.left - Scale(20));
        const int provider = (std::min)(ProviderWidth, usable / 3);
        const int shortcut = (std::min)(Scale(210), usable / 3);
        ListView_SetColumnWidth(List, 0, (std::max)(1, usable - shortcut - provider));
        ListView_SetColumnWidth(List, 1, shortcut);
        ListView_SetColumnWidth(List, 2, provider);
        RedrawWindow(Window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
    int Selection() const { return ListView_GetNextItem(List, -1, LVNI_SELECTED); }
    void Status()
    {
        const auto selection = Selection();
        const bool exists = selection >= 0 && static_cast<std::size_t>(selection) < Hits.size();
        const auto record = exists ? &Records[Hits[selection].Index] : nullptr;
        EnableWindow(Control(IDOK), record && record->Available);
        EnableWindow(Control(EditShortcut), record != nullptr);
        const auto text = !record ? LoadStrW(IDS_ACTION_NO_RESULTS) :
            !record->Available ? (record->UnavailableReason.empty() ? LoadStrW(IDS_ACTION_UNAVAILABLE) : record->UnavailableReason.c_str()) :
            LoadStrW(IDS_ACTION_PALETTE_HINT);
        // Keep a full, keyboard-readable identity when the list ellipsizes a
        // long action name. Unavailable reasons stay first; ordinary commands
        // retain the navigation hint after their selected name.
        std::wstring detail = text;
        if (record)
            detail = record->Available ? record->Name + L"\r\n" + text : detail + L"\r\n" + record->Name;
        if (record)
        {
            // The read-only status control exposes complete names even when a
            // narrow column ellipsizes them. Native report columns retain their
            // full accessible subitem/header text independently of availability.
            detail += L"\r\n" + FormatStrW(LoadStrW(IDS_ACTION_DETAIL_FORMAT), LoadStrW(IDS_ACTION_PROVIDER), record->Provider.c_str());
            const auto context = record->Category == record->Provider ? std::wstring{} : DisplayActionText(record->Category);
            if (!context.empty() && context != record->Provider)
                detail += L"\r\n" + FormatStrW(LoadStrW(IDS_ACTION_DETAIL_FORMAT), LoadStrW(IDS_KEY_CONTEXT), context.c_str());
        }
        SetWindowTextW(Control(StatusText), detail.c_str());
    }
    void Filter(bool preserveSelection = true)
    {
        const int length = GetWindowTextLengthW(Edit);
        std::wstring query(static_cast<std::size_t>(length) + 1, L'\0');
        query.resize(GetWindowTextW(Edit, query.data(), static_cast<int>(query.size())));
        std::wstring previous;
        const int selection = Selection();
        if (preserveSelection && selection >= 0 && static_cast<std::size_t>(selection) < Hits.size()) previous = Records[Hits[selection].Index].Id;
        Hits = SearchLiteralNames(Records, query, IsDlgButtonChecked(Window, AvailableOnly) == BST_CHECKED, Recents);
        Updating = true;
        SendMessageW(List, WM_SETREDRAW, FALSE, 0);
        ListView_DeleteAllItems(List);
        int selected = 0;
        for (std::size_t index = 0; index < Hits.size(); ++index)
        {
            const auto& item = Items[Hits[index].Index];
            LVITEMW row{};
            row.mask = LVIF_TEXT;
            row.iItem = static_cast<int>(index);
            row.pszText = const_cast<wchar_t*>(item.Search.Name.c_str());
            ListView_InsertItem(List, &row);
            ListView_SetItemText(List, row.iItem, 1, const_cast<wchar_t*>(item.Shortcut.c_str()));
            ListView_SetItemText(List, row.iItem, 2, const_cast<wchar_t*>(item.Search.Provider.c_str()));
            if (item.Search.Id == previous) selected = row.iItem;
        }
        if (!Hits.empty()) ListView_SetItemState(List, selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        SendMessageW(List, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(List, nullptr, TRUE);
        Updating = false;
        Status();
    }
    void Run()
    {
        if (Composing || CompositionKeys.Pending() || CompositionTerminatorPending(GetFocus())) return;
        const auto selection = Selection();
        if (selection < 0 || static_cast<std::size_t>(selection) >= Hits.size()) return;
        auto& record = Records[Hits[selection].Index];
        if (Lifetime.Query)
        {
            const auto availability = Lifetime.Query(record.Id);
            if (!Alive()) return;
            record.Available = availability.Enabled;
            record.UnavailableReason = availability.Reason;
            Status();
        }
        if (!record.Available) return;
        Selected.Id = record.Id;
        Finish(IDOK);
    }
    static LRESULT CALLBACK SearchProc(HWND window, UINT message, WPARAM command, LPARAM parameter, UINT_PTR id, DWORD_PTR data)
    {
        auto& state = *reinterpret_cast<Palette*>(data);
        if (ObserveCompositionInput(window, message, command)) return 0;
        if (message == WM_IME_STARTCOMPOSITION) state.Composing = true;
        if (message == WM_IME_ENDCOMPOSITION) state.Composing = false;
        if (message == WM_INPUTLANGCHANGE) state.Composing = false;
        if (message == WM_KILLFOCUS || message == WM_INPUTLANGCHANGE) state.CompositionKeys.Reset();
        const bool key = message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_KEYUP || message == WM_SYSKEYUP;
        const bool protectedInput = key ? state.CompositionKeys.Protect(reinterpret_cast<std::uintptr_t>(window),
            static_cast<unsigned>(command), message == WM_KEYDOWN || message == WM_SYSKEYDOWN, state.Composing,
            GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0 || GetKeyState(VK_MENU) < 0) : state.Composing || state.CompositionKeys.Pending() || CompositionTerminatorPending(window);
        if (message == WM_GETDLGCODE) return DefSubclassProc(window, message, command, parameter) |
            (protectedInput ? DLGC_WANTALLKEYS : DLGC_WANTARROWS);
        if (!protectedInput && message == WM_KEYDOWN && (command == VK_DOWN || command == VK_UP))
        {
            if (!state.Hits.empty())
            {
                const int index = (std::max)(0, (std::min)(static_cast<int>(state.Hits.size()) - 1,
                    state.Selection() + (command == VK_DOWN ? 1 : -1)));
                ListView_SetItemState(state.List, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
                ListView_SetItemState(state.List, index, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                ListView_EnsureVisible(state.List, index, FALSE);
            }
            return 0;
        }
        if (message == WM_NCDESTROY) RemoveWindowSubclass(window, SearchProc, id);
        return DefSubclassProc(window, message, command, parameter);
    }
    static INT_PTR CALLBACK Procedure(HWND window, UINT message, WPARAM command, LPARAM parameter)
    {
        try { return Forward(window, message, command, parameter); }
        catch (...)
        {
            const auto state = reinterpret_cast<Palette*>(GetWindowLongPtrW(window, DWLP_USER));
            if (state) { state->Selected = {}; if (message != WM_NCDESTROY) state->Finish(IDCANCEL); }
            else if (message != WM_NCDESTROY) EndDialog(window, IDCANCEL);
            return FALSE;
        }
    }
    static INT_PTR Forward(HWND window, UINT message, WPARAM command, LPARAM parameter)
    {
        auto* state = reinterpret_cast<Palette*>(GetWindowLongPtrW(window, DWLP_USER));
        if (message == WM_INITDIALOG)
        {
            state = reinterpret_cast<Palette*>(parameter);
            state->Window = window;
            SetWindowLongPtrW(window, DWLP_USER, parameter);
            if ((state->Lifetime.Opened && !state->Lifetime.Opened(window)) ||
                (state->Lifetime.Valid && !state->Lifetime.Valid()) ||
                ((state->Lifetime.Valid || state->Lifetime.Query) && !SetTimer(window, 1, 200, nullptr)))
            { state->Finish(IDCANCEL); return TRUE; }
            SetWindowTextW(window, LoadStrW(IDS_ACTION_PALETTE));
            state->SetFont();
            state->Add(L"STATIC", LoadStrW(IDS_ACTION_SEARCH), 0, SearchLabel);
            state->Edit = state->Add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, SearchEdit, WS_EX_CLIENTEDGE);
            state->Add(L"BUTTON", LoadStrW(IDS_ACTION_AVAILABLE_ONLY), WS_TABSTOP | BS_AUTOCHECKBOX, AvailableOnly);
            state->List = state->Add(WC_LISTVIEWW, LoadStrW(IDS_ACTION_COMMAND), WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                ResultsList, WS_EX_CLIENTEDGE);
            state->Add(L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, StatusText);
            state->Add(L"BUTTON", LoadStrW(IDS_KEY_EDIT), WS_TABSTOP | BS_PUSHBUTTON, EditShortcut);
            state->Add(L"BUTTON", LoadStrW(IDS_ACTION_RUN), WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK);
            state->Add(L"BUTTON", LoadStrW(IDS_ACTION_CANCEL), WS_TABSTOP | BS_PUSHBUTTON, IDCANCEL);
            if (!state->Edit || !state->List || !state->Control(IDOK) || !state->Control(IDCANCEL) ||
                !SetWindowSubclass(state->Edit, SearchProc, 1, reinterpret_cast<DWORD_PTR>(state))) { state->Finish(IDCANCEL); return TRUE; }
            ListView_SetExtendedListViewStyle(state->List, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
            int columnIndex = 0;
            for (const auto title : {IDS_ACTION_COMMAND, IDS_ACTION_SHORTCUT, IDS_ACTION_PROVIDER})
            {
                LVCOLUMNW column{}; column.mask = LVCF_TEXT | LVCF_WIDTH; column.cx = 100;
                column.pszText = const_cast<wchar_t*>(LoadStrW(title));
                ListView_InsertColumn(state->List, columnIndex++, &column);
            }
            for (const auto& item : state->Items) state->Records.push_back(item.Search);
            DarkMode_ApplyTitleBar(window);
            DarkMode_ApplyListTreeThemeRecursive(window);
            RECT parent{}, work{};
            GetWindowRect(GetParent(window), &parent);
            MONITORINFO monitor{}; monitor.cbSize = sizeof(monitor);
            GetMonitorInfoW(MonitorFromWindow(GetParent(window), MONITOR_DEFAULTTONEAREST), &monitor);
            work = monitor.rcWork;
            const int width = (std::min<int>)(state->Scale(720), work.right - work.left - state->Scale(24));
            const int height = (std::min<int>)(state->Scale(500), work.bottom - work.top - state->Scale(24));
            const int x = (std::max<int>)(work.left, (std::min<int>)(parent.left + (parent.right - parent.left - width) / 2, work.right - width));
            const int y = (std::max<int>)(work.top, (std::min<int>)(parent.top + state->Scale(56), work.bottom - height));
            SetWindowPos(window, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
            state->Layout(); state->Filter();
            SetFocus(state->Edit);
            return FALSE;
        }
        if (!state) return FALSE;
        if (message == WM_NCDESTROY)
        {
            KillTimer(window, 1);
            if (state->Lifetime.Closed) state->Lifetime.Closed(window);
            SetWindowLongPtrW(window, DWLP_USER, 0);
            return FALSE;
        }
        if (state->Closing) return FALSE;
        if (message == WM_TIMER && command == 1)
        {
            if (state->Lifetime.Valid && !state->Lifetime.Valid())
            { state->Finish(IDCANCEL); return TRUE; }
            const auto now = GetTickCount64();
            if (!state->Composing && state->Lifetime.Query && now - state->LastAvailability >= 1000)
            {
                state->LastAvailability = now;
                bool changed = false;
                for (auto& record : state->Records)
                {
                    const auto availability = state->Lifetime.Query(record.Id);
                    if (!state->Alive()) return TRUE;
                    changed = changed || record.Available != availability.Enabled || record.UnavailableReason != availability.Reason;
                    record.Available = availability.Enabled; record.UnavailableReason = availability.Reason;
                    if (state->Lifetime.Valid && !state->Lifetime.Valid())
                    { state->Finish(IDCANCEL); return TRUE; }
                }
                if (changed) state->Filter();
            }
            return TRUE;
        }
        if (message == WM_COMMAND)
        {
            if (LOWORD(command) == SearchEdit && HIWORD(command) == EN_CHANGE) state->Filter(false);
            else if (LOWORD(command) == AvailableOnly) state->Filter();
            else if (LOWORD(command) == EditShortcut && !state->Composing && !state->CompositionKeys.Pending() && !CompositionTerminatorPending(GetFocus()))
            {
                const auto selection = state->Selection();
                if (selection >= 0 && static_cast<std::size_t>(selection) < state->Hits.size())
                {
                    state->Selected = {state->Records[state->Hits[selection].Index].Id, true};
                    state->Finish(IDOK);
                }
            }
            else if (LOWORD(command) == IDOK) state->Run();
            else if (LOWORD(command) == IDCANCEL && !state->Composing && !state->CompositionKeys.Pending() && !CompositionTerminatorPending(GetFocus())) state->Finish(IDCANCEL);
            return TRUE;
        }
        if (message == WM_NOTIFY && reinterpret_cast<NMHDR*>(parameter)->idFrom == ResultsList)
        {
            const auto code = reinterpret_cast<NMHDR*>(parameter)->code;
            if (code == LVN_ITEMCHANGED && !state->Updating) state->Status();
            if (code == NM_DBLCLK) state->Run();
        }
        if (message == WM_GETMINMAXINFO)
        {
            auto& limits = *reinterpret_cast<MINMAXINFO*>(parameter);
            const auto minimum = Sally::Appearance::DialogMinimumOnMonitor(window,
                {state->Scale(500), state->Scale(360)}, state->Scale(24));
            limits.ptMinTrackSize = {minimum.cx, minimum.cy};
            return TRUE;
        }
        if (message == WM_SIZE) { state->Layout(); return TRUE; }
        if (message == WM_CLOSE) { state->Finish(IDCANCEL); return TRUE; }
        if (message == WM_DPICHANGED)
        {
            const auto bounds = reinterpret_cast<RECT*>(parameter);
            state->SetFont();
            SetWindowPos(window, nullptr, bounds->left, bounds->top, bounds->right - bounds->left, bounds->bottom - bounds->top, SWP_NOZORDER | SWP_NOACTIVATE);
            state->Layout();
            return TRUE;
        }
        if (message == WM_CTLCOLORDLG || message == WM_CTLCOLORSTATIC || message == WM_CTLCOLOREDIT || message == WM_CTLCOLORBTN)
            if (const auto brush = DarkMode_GetDialogCtlColorBrush(message, reinterpret_cast<HDC>(command), reinterpret_cast<HWND>(parameter)))
                return reinterpret_cast<INT_PTR>(brush);
        return FALSE;
    }
};
}

NativePaletteResult ShowActionPalette(HWND owner,
    const std::vector<NativePaletteItem>& items, const std::vector<std::wstring>& recents,
    const NativePaletteLifetime& lifetime)
{
    if (!owner || GetWindowThreadProcessId(owner, nullptr) != GetCurrentThreadId() || !IsWindowEnabled(owner)) return {};
    Palette state{items, recents, lifetime};
    // No controls or strings in the template: native controls are created with
    // dynamically owned UTF-16 and the system's current message font at this DPI.
    std::vector<DWORD> storage((sizeof(DLGTEMPLATE) + 3 * sizeof(WORD) + sizeof(DWORD) - 1) / sizeof(DWORD), 0);
    auto* dialog = reinterpret_cast<DLGTEMPLATE*>(storage.data());
    dialog->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN | DS_MODALFRAME;
    dialog->dwExtendedStyle = WS_EX_CONTROLPARENT;
    dialog->cx = 420; dialog->cy = 260;
    DialogBoxIndirectParamW(HInstance, dialog, owner, Palette::Procedure, reinterpret_cast<LPARAM>(&state));
    return state.Selected;
}
}
