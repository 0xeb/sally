// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "command_actions_context.h"
#include "command_actions_plugins.h"
#include "command_actions_native.h"
#include "find_dialog_actions.h"

#include "cfgdlg.h"
#include "ui/IPrompter.h"
#include "common/find/FindActionPaths.h"
#include "common/commands/CoreFindCatalog.h"
#include "common/commands/CommandSearch.h"
#include "common/unicode/PanelPathPolicy.h"
#include "common/IShell.h"
#include "edtlbwnd.h"
#include "mainwnd.h"
#include "find.h"
#include "toolbar.h"
#include "menu.h"
#include "shellib.h"
#include "gui.h"
#include "plugins.h"
#include "fileswnd.h"
#include "dialogs.h"
#include "darkmode.h"

namespace sally::commands
{
namespace
{
constexpr wchar_t FindSourceProperty[] = L"Sally.Find.DialogActions.V1";
}
struct FindDialogActionSource : std::enable_shared_from_this<FindDialogActionSource>
{
    HWND Window = nullptr;
    std::shared_ptr<NativePluginActionService> Service;
    std::shared_ptr<const plugin_actions::ActionConnection> Connection;
    std::function<std::array<std::uint64_t, 8>()> Capture;
    std::function<std::shared_ptr<void>()> Hold;
    std::function<Origin()> Revision;
    bool Alive() const
    {
        return Window && IsWindow(Window) && GetWindowThreadProcessId(Window, nullptr) == GetCurrentThreadId() &&
            GetPropW(Window, FindSourceProperty) == this;
    }
};
std::shared_ptr<FindDialogActionSource> AttachFindDialogActionSource(HWND window,
    std::shared_ptr<NativePluginActionService> service,
    std::function<std::array<std::uint64_t, 8>()> capture, std::function<std::shared_ptr<void>()> hold, std::function<Origin()> revision)
{
    if (!service || !window || !capture || !hold || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return {};
    auto source = std::make_shared<FindDialogActionSource>();
    auto connection = std::make_shared<plugin_actions::ActionConnection>();
    if (!service->BuiltinConnection(L"core.find", connection->Host, connection->Connection)) return {};
    source->Window = window; source->Connection = connection; source->Service = std::move(service);
    source->Capture = std::move(capture); source->Hold = std::move(hold); source->Revision = std::move(revision);
    if (!SetPropW(window, FindSourceProperty, source.get())) return {};
    return source;
}
void CloseFindDialogActionSource(std::shared_ptr<FindDialogActionSource>& source)
{
    if (!source) return;
    if (GetPropW(source->Window, FindSourceProperty) == source.get()) RemovePropW(source->Window, FindSourceProperty);
    source->Window = nullptr; source->Capture = {}; source->Hold = {}; source->Revision = {};
    source.reset();
}
Origin FindDialogParentRevision(HWND window)
{
    FindDialogActionSource* source = nullptr;
    for (auto parent = GetParent(window); parent && !source; parent = GetParent(parent))
        source = static_cast<FindDialogActionSource*>(GetPropW(parent, FindSourceProperty));
    return source && source->Alive() && source->Revision ? source->Revision() : Origin{};
}
std::optional<Origin> FindDialogInvocationOrigin(HWND window, const plugin_actions::DialogActionWindow& actions)
{
    FindDialogActionSource* source = nullptr;
    for (auto parent = GetParent(window); parent && !source; parent = GetParent(parent))
        source = static_cast<FindDialogActionSource*>(GetPropW(parent, FindSourceProperty));
    if (!source || !source->Alive() || !source->Service) return {};
    SallyActionOriginV1 encoded{};
    if (!actions.CopyInvocationOrigin(encoded)) return {};
    return source->Service->DecodeBuiltinOrigin(window, encoded);
}
bool InitializeFindDialogActions(HWND window, const wchar_t* context,
    std::shared_ptr<plugin_actions::DialogActionWindow>& actions, unsigned& forward,
    plugin_actions::DialogActionWindow::Snapshot extra,
    plugin_actions::DialogActionWindow::Availability available,
    plugin_actions::DialogActionWindow::Execution run, HWND list)
{
    using namespace plugin_actions;
    FindDialogActionSource* source = nullptr;
    for (auto parent = GetParent(window); parent && !source; parent = GetParent(parent))
        source = static_cast<FindDialogActionSource*>(GetPropW(parent, FindSourceProperty));
    if (!source) return true; // No live Find owner: keep the existing standalone path.
    if (!source->Alive()) return false;
    // The root owns this record through its modal loop. Closing the root clears
    // the callbacks/property before any nested endpoint can use a recycled HWND.
    const auto sourceOwner = source->shared_from_this();
    const auto parentWindow = source->Window;
    const auto byCommand = [](const wchar_t* scope, unsigned command) -> std::optional<DialogActionIdentity> {
        const auto row = CoreFindDialogCommand(scope, command);
        if (!row) return {};
        return DialogActionIdentity{row->Id, row->Command, row->Command};
    };
    auto dialog = std::make_shared<DialogActionWindow>();
    const std::weak_ptr<DialogActionWindow> weak = dialog;
    const auto snapshot = [window, source = sourceOwner, parentWindow, extra] {
        ActionState::Fields fields;
        if (GetPropW(parentWindow, FindSourceProperty) != source.get() || !source->Alive())
            return ActionState::Fields{{UINT_MAX, UINT64_MAX, {}}};
        const auto hold = source->Hold();
        struct Reader { ActionState::Fields* Fields; bool Good = true; } reader{&fields};
        EnumChildWindows(window, [](HWND control, LPARAM value) -> BOOL {
            auto& reader = *reinterpret_cast<Reader*>(value);
            try
            {
                wchar_t type[32]{}; GetClassNameW(control, type, 32);
                auto text = GetWindowTextStringW(control);
                std::uint64_t state = (IsWindowEnabled(control) ? 1u : 0u) | (IsWindowVisible(control) ? 2u : 0u);
                if (!_wcsicmp(type, L"Button")) state |= static_cast<std::uint64_t>(SendMessageW(control, BM_GETCHECK, 0, 0)) << 8;
                if (!_wcsicmp(type, L"ComboBox")) state |= static_cast<std::uint64_t>(SendMessageW(control, CB_GETCURSEL, 0, 0) + 1) << 16;
                if (!_wcsicmp(type, L"ListBox")) state |= static_cast<std::uint64_t>(SendMessageW(control, LB_GETCURSEL, 0, 0) + 1) << 16;
                if (!_wcsicmp(type, WC_LISTVIEWW))
                {
                    state |= static_cast<std::uint64_t>(ListView_GetNextItem(control, -1, LVNI_FOCUSED) + 1) << 16;
                    state |= static_cast<std::uint64_t>(ListView_GetNextItem(control, -1, LVNI_SELECTED) + 1) << 32;
                }
                if (!_wcsicmp(type, L"Edit"))
                {
                    DWORD start = 0, end = 0;
                    SendMessageW(control, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
                    reader.Fields->push_back({static_cast<unsigned>(GetDlgCtrlID(control)) ^ 0x80000000u, (static_cast<std::uint64_t>(start) << 32) | end, {}});
                }
                if (!_wcsicmp(type, DATETIMEPICK_CLASSW))
                {
                    SYSTEMTIME time{}; const auto status = DateTime_GetSystemtime(control, &time);
                    state |= static_cast<std::uint64_t>(status + 1) << 8;
                    text = std::to_wstring(time.wYear) + L"/" + std::to_wstring(time.wMonth) + L"/" + std::to_wstring(time.wDay) + L" " +
                        std::to_wstring(time.wHour) + L":" + std::to_wstring(time.wMinute) + L":" + std::to_wstring(time.wSecond);
                }
                reader.Fields->push_back({static_cast<unsigned>(GetDlgCtrlID(control)), state, std::move(text)});
                return TRUE;
            }
            catch (...) { reader.Good = false; return FALSE; }
        }, reinterpret_cast<LPARAM>(&reader));
        if (!reader.Good) throw std::bad_alloc();
        const auto parent = source->Capture();
        for (unsigned index = 0; index < parent.size(); ++index) fields.push_back({UINT_MAX - index, parent[index], {}});
        if (extra)
        {
            auto more = extra();
            fields.insert(fields.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
        }
        return fields;
    };
    const auto canRun = [source = sourceOwner, parentWindow, window, available](unsigned command) {
        if (GetPropW(parentWindow, FindSourceProperty) != source.get() || !source->Alive()) return false;
        if (available) return available(command);
        const auto control = GetDlgItem(window, command);
        return control && IsWindowEnabled(control) && IsWindowVisible(control);
    };
    const auto execute = [window, weak, &forward, run](unsigned command) {
        if (run && command >= FindListNew && command <= FindListDown) return run(command);
        const auto owner = weak.lock();
        if (!owner) return SALLY_ACTION_QUIESCING;
        forward = command;
        SendMessageW(window, WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(window, command)));
        forward = 0;
        return SALLY_ACTION_OK;
    };
    const auto eligible = [list](HWND input, unsigned key, bool control, bool shift, bool alt) {
        return (key == VK_F1 && !control && !shift && !alt) || (input == list && list &&
            (key == VK_F2 || key == VK_INSERT || key == VK_DELETE || (alt && (key == VK_UP || key == VK_DOWN))));
    };
    if (!dialog->Initialize(source->Connection, window, context, LoadStrW(IDS_ACTION_PALETTE), CM_COMMAND_PALETTE,
        byCommand, [byCommand](const wchar_t* scope, std::uint64_t adapter) {
            return adapter <= UINT_MAX ? byCommand(scope, static_cast<unsigned>(adapter)) : std::optional<DialogActionIdentity>{};
        }, snapshot, canRun, execute, false, eligible, true, true)) return false;
    dialog->TrackListSelectionWrites(); dialog->TrackEditSelectionWrites(); dialog->TrackDateTimeWrites();
    dialog->SetStateInvalidator([weak, source = sourceOwner, window] {
        if (const auto owner = weak.lock(); owner && source->Alive()) source->Service->InvalidateBuiltinEndpoint(window, owner->Token());
    });
    if (list)
    {
        dialog->SetProtectedKeys([list](HWND input, unsigned key, bool, bool, bool) {
            return IsChild(list, input) && (key == VK_F2 || key == VK_F4);
        });
        const auto rootContext = std::wstring(context), listContext = rootContext + L".list";
        dialog->SetInputStarted([weak, list, rootContext, listContext] {
            if (const auto owner = weak.lock()) owner->SetContext(GetFocus() == list ? listContext.c_str() : rootContext.c_str());
        });
        dialog->SetContext(GetFocus() == list ? listContext.c_str() : rootContext.c_str());
    }
    actions = std::move(dialog);
    return true;
}
}

namespace
{
bool InitializeFindListActions(HWND window, const wchar_t* context, CEditListBox* list,
    std::shared_ptr<sally::plugin_actions::DialogActionWindow>& actions, unsigned& forward,
    sally::plugin_actions::DialogActionWindow::Snapshot snapshot)
{
    using namespace sally::commands;
    using namespace sally::plugin_actions;
    const auto available = [window, list](unsigned command) {
        const unsigned mask = command == FindListNew ? TLBHDRMASK_NEW : command == FindListRename ? TLBHDRMASK_MODIFY :
            command == FindListDelete ? TLBHDRMASK_DELETE : command == FindListUp ? TLBHDRMASK_UP : command == FindListDown ? TLBHDRMASK_DOWN : 0;
        if (mask) return list && (list->GetCommandEnabler() & mask) != 0;
        const auto control = GetDlgItem(window, command);
        return control && IsWindowEnabled(control) && IsWindowVisible(control);
    };
    const auto weak = std::make_shared<std::weak_ptr<DialogActionWindow>>();
    const auto execute = [list, weak](unsigned command) {
        const auto owner = weak->lock();
        if (!owner) return SALLY_ACTION_QUIESCING;
        DialogActionWindow::ChildInputTransition inputs(*owner);
        switch (command)
        {
        case FindListNew: list->OnNew(); break;
        case FindListRename: list->OnBeginEdit(); break;
        case FindListDelete: list->OnDelete(); break;
        case FindListUp: list->OnMoveUp(); break;
        case FindListDown: list->OnMoveDown(); break;
        default: return SALLY_ACTION_UNSUPPORTED;
        }
        return SALLY_ACTION_OK;
    };
    if (!InitializeFindDialogActions(window, context, actions, forward, std::move(snapshot), available, execute, list->HWindow)) return false;
    if (actions)
    {
        *weak = actions;
        list->SetActionDispatcher([weak, list, context = std::wstring(context)](unsigned command) {
            const unsigned named = command == TLBHDR_NEW ? FindListNew : command == TLBHDR_MODIFY ? FindListRename :
                command == TLBHDR_DELETE ? FindListDelete : command == TLBHDR_UP ? FindListUp : command == TLBHDR_DOWN ? FindListDown : 0;
            if (!named) return false;
            const auto owner = weak->lock();
            if (owner) { owner->SetContext((context + L".list").c_str()); owner->Route(named); }
            return true;
        }, [weak, context = std::wstring(context) + L".list"](unsigned command) {
            const unsigned named = command == TLBHDR_NEW ? FindListNew : command == TLBHDR_MODIFY ? FindListRename :
                command == TLBHDR_DELETE ? FindListDelete : command == TLBHDR_UP ? FindListUp : command == TLBHDR_DOWN ? FindListDown : 0;
            const auto row = CoreFindDialogCommand(context, named);
            const auto owner = weak->lock();
            if (!row || !owner) return std::wstring{};
            auto label = owner->MenuLabel(named, DisplayActionText(LoadStrOwned(row->Label)).c_str(), context.c_str());
            if (const auto tab = label.find(L'\t'); tab != std::wstring::npos)
                label.replace(tab, 1, L" (").append(L")");
            return label;
        });
    }
    return true;
}
}

// this build doesn't define _UNICODE, so <commctrl.h>'s
// ListView_SetItemText macro resolves to the A form only; mirrors the same
// local macro already used by dialogs_tip_of_day.cpp/dialogs_highlight_registry.cpp
// for the identical need.
#define ListView_SetItemTextW(hwndLV, i, iSubItem_, pszText_) \
    {                                                         \
        LV_ITEMW _ms_lvi;                                     \
        _ms_lvi.iSubItem = iSubItem_;                         \
        _ms_lvi.pszText = pszText_;                           \
        SNDMSG((hwndLV), LVM_SETITEMTEXTW, (WPARAM)(i), (LPARAM)(LV_ITEM*)&_ms_lvi); \
    }

//****************************************************************************
//
// CFindDialog (continued find_dialog_results.cpp)
//

static void FillRectSolid(HDC hdc, const RECT* rect, COLORREF color)
{
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(DC_BRUSH));
    COLORREF oldColor = SetDCBrushColor(hdc, color);
    FillRect(hdc, rect, (HBRUSH)GetStockObject(DC_BRUSH));
    SetDCBrushColor(hdc, oldColor);
    SelectObject(hdc, oldBrush);
}

static void DrawRectOutline(HDC hdc, const RECT* rect, COLORREF color)
{
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    COLORREF oldColor = SetDCPenColor(hdc, color);
    Rectangle(hdc, rect->left, rect->top, rect->right, rect->bottom);
    SetDCPenColor(hdc, oldColor);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
}

static void ApplyFindTBHeaderFrameStyle(HWND hwnd)
{
    if (hwnd == NULL || !IsWindow(hwnd))
        return;

    LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    LONG_PTR newExStyle = DarkMode_ShouldUseDark() ? (exStyle & ~WS_EX_STATICEDGE) : (exStyle | WS_EX_STATICEDGE);
    if (newExStyle != exStyle)
    {
        SetWindowLongPtr(hwnd, GWL_EXSTYLE, newExStyle);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

void CFindDialog::OnHideSelection()
{
    HWND hListView = FoundFilesListView->HWindow;
    DWORD totalCount = ListView_GetItemCount(hListView);
    DWORD selCount = ListView_GetSelectedCount(hListView);
    if (selCount == 0)
        return;

    HCURSOR hOldCursor = SetCursor(LoadCursor(NULL, IDC_WAIT));

    DWORD newSelectIndex = 0;
    int i;
    for (i = 0; i < (int)totalCount; i++)
    {
        if (ListView_GetItemState(hListView, i, LVIS_SELECTED) & LVIS_SELECTED)
            break;
        else
            newSelectIndex = i + 1;
    }

    int deletedCount = 0;
    for (i = totalCount - 1; i >= 0; i--)
    {
        if (ListView_GetItemState(hListView, i, LVIS_SELECTED) & LVIS_SELECTED)
        {
            FoundFilesListView->Delete(i);
            deletedCount++;
        }
    }
    if (deletedCount > 0)
    {
        // hack hack: without resetting to zero, the listview remembers the previous selection state
        ListView_SetItemCount(FoundFilesListView->HWindow, 0);
        // notify the listview of the new number of items
        ListView_SetItemCount(FoundFilesListView->HWindow, totalCount - deletedCount);
    }

    if (totalCount - deletedCount > 0)
    {
        if (newSelectIndex >= totalCount - deletedCount)
            newSelectIndex = totalCount - deletedCount - 1;

        ListView_SetItemState(hListView, -1, 0, LVIS_SELECTED | LVIS_FOCUSED); // -1: all items
        ListView_SetItemState(hListView, newSelectIndex, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(hListView, newSelectIndex, FALSE);
    }
    else
        UpdateStatusBar = TRUE;
    UpdateListViewItems();
    SetCursor(hOldCursor);
}

void CFindDialog::OnHideDuplicateNames()
{
    HWND hListView = FoundFilesListView->HWindow;
    DWORD totalCount = ListView_GetItemCount(hListView);
    if (totalCount == 0)
        return;

    HCURSOR hOldCursor = SetCursor(LoadCursor(NULL, IDC_WAIT));

    // sort by path
    FoundFilesListView->SortItems(1);

    // discard the item if it has the same path and name as the previous one
    int deletedCount = 0;
    CFoundFilesData* lastData = NULL;
    int i;
    for (i = totalCount - 1; i >= 0; i--)
    {
        if (lastData == NULL)
            lastData = FoundFilesListView->At(i);
        else
        {
            CFoundFilesData* data = FoundFilesListView->At(i);
            // wide: ANSI compare first (cheap), wide compare to confirm - two
            // different names/paths outside the code page share one '?'-mirror, so the mirror
            // alone could delete a genuinely distinct found file as a false "duplicate." Found
            // results can span multiple directories, so both Path and Name need confirming.
            // the PanelItemWideNamesAgree confirmations are gone with the narrow
            // halves they confirmed: they existed so two DIFFERENT wide names that narrow to the
            // same ANSI bytes were not treated as one row. Comparing wide directly is that check.
            if (lastData->IsDir == data->IsDir &&
                RegSetStrICmpW(lastData->PathW.c_str(), data->PathW.c_str()) == 0 &&
                RegSetStrICmpW(lastData->NameW.c_str(), data->NameW.c_str()) == 0)
            {
                FoundFilesListView->Delete(i);
                deletedCount++;
            }
            else
                lastData = data;
        }
    }
    if (deletedCount > 0)
    {
        // notify the listview of the new number of items
        ListView_SetItemCount(FoundFilesListView->HWindow, totalCount - deletedCount);
    }

    if (totalCount - deletedCount > 0)
    {
        // simply select the first item... this could be improved in future
        ListView_SetItemState(hListView, -1, 0, LVIS_SELECTED);
        ListView_SetItemState(hListView, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(hListView, 0, FALSE);
    }
    else
        UpdateStatusBar = TRUE;
    UpdateListViewItems();
    SetCursor(hOldCursor);
}

void CFindDialog::OnDelete(BOOL toRecycle)
{
    CALL_STACK_MESSAGE1("CFindDialog::OnDelete()");
    const auto canContinue = CaptureFormContinuation();
    HWND hListView = FoundFilesListView->HWindow;
    DWORD selCount = ListView_GetSelectedCount(hListView);
    if (selCount == 0)
        return;

    std::vector<std::wstring> paths;
    FoundFilesListView->GetSelectedPaths(paths);
    if (paths.empty())
        return;

    // save the focused item and its index
    CFoundFilesData lastFocusedItem;
    int lastFocusedIndex = ListView_GetNextItem(FoundFilesListView->HWindow, 0, LVIS_FOCUSED);
    if (lastFocusedIndex != -1)
    {
        CFoundFilesData* lastItem = FoundFilesListView->At(lastFocusedIndex);
        lastFocusedItem.Set(lastItem->PathW.c_str(), lastItem->NameW.c_str(),
                            lastItem->Size, lastItem->Attr, &lastItem->LastWrite, lastItem->IsDir);
    }

    // wide list + wide shell delete: the ANSI mirrors of Unicode names carry
    // '?' replacements, which the shell treats as wildcards — the wide names
    // are the only safe delete targets
    CShellExecuteWnd shellExecuteWnd;
    HWND shellParent = shellExecuteWnd.Create(HWindow, L"SEW: CFindDialog::OnDelete toRecycle=%d", toRecycle);
    CALL_STACK_MESSAGE1("CFindDialog::OnDelete::IShell::FileOperation");
    if (!canContinue()) return;
    const ShellResult shellResult = gShell->FileOperation(ShellFileOp::Delete, paths, std::wstring(),
                                                          toRecycle ? OpAllowUndo : 0, shellParent);

    // The shell can pump a replacement search/selection. Its old completion
    // may report a failure, but must never prune or refocus the new results.
    if (!canContinue()) return;

    // Same setup-stage gap as CFilesWindow::DeleteThroughRecycleBin, and worse here: the
    // results list is pruned below on the assumption that the delete happened, so a silent
    // failure drops rows for files that still exist on disk.
    if (!shellResult.success && shellResult.errorCode != ERROR_CANCELLED)
    {
        gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE),
                             GetErrorTextOwned(shellResult.errorCode).c_str());
    }

    // update the list
    if (canContinue()) FoundFilesListView->CheckAndRemoveSelectedItems(FALSE, lastFocusedIndex, &lastFocusedItem);
}

void CFindDialog::OnSelectAll()
{
    HCURSOR hOldCursor = SetCursor(LoadCursor(NULL, IDC_WAIT));
    ListView_SetItemState(FoundFilesListView->HWindow, -1, LVIS_SELECTED, LVIS_SELECTED);
    SetCursor(hOldCursor);
}

void CFindDialog::OnInvertSelection()
{
    HCURSOR hOldCursor = SetCursor(LoadCursor(NULL, IDC_WAIT));
    HWND hListView = FoundFilesListView->HWindow;
    int count = ListView_GetItemCount(hListView);
    int i;
    for (i = 0; i < count; i++)
    {
        DWORD state = ListView_GetItemState(hListView, i, LVIS_SELECTED);
        ListView_SetItemState(hListView, i, (state & LVIS_SELECTED) ? 0 : LVIS_SELECTED, LVIS_SELECTED)
    }
    SetCursor(hOldCursor);
}

void CFindDialog::OnShowLog()
{
    if (Log.GetCount() == 0)
        return;

    CFindLogDialog dlg(HWindow, &Log, ActionTargets, NamedActions ? NamedActions->Capture() : sally::commands::Origin{});
    dlg.Execute();
}

void CFindDialog::OnEnterIdle()
{
    if (UpdateStatusBar && !IsSearchInProgress())
    {
        UpdateStatusText();
        UpdateStatusBar = FALSE;
    }
}

void CFindDialog::UpdateStatusText()
{
    int count = ListView_GetSelectedCount(FoundFilesListView->HWindow);
    if (count != 0)
    {
        CQuadWord selectedSize;
        selectedSize = CQuadWord(0, 0);
        int totalCount = ListView_GetItemCount(FoundFilesListView->HWindow);
        int files = 0;
        int dirs = 0;

        int index = -1;
        do
        {
            index = ListView_GetNextItem(FoundFilesListView->HWindow, index, LVNI_SELECTED);
            if (index != -1)
            {
                CFoundFilesData* item = FoundFilesListView->At(index);
                if (item->IsDir)
                    dirs++;
                else
                {
                    files++;
                    selectedSize += item->Size;
                }
            }
        } while (index != -1);

        // wide - ExpandPluralFilesDirsW/ExpandPluralBytesFilesDirsW already
        // exist and are proven for the identical purpose elsewhere (WM_USER_SELCHANGED's
        // matching fix, stswnd.cpp); a localized plural-form string containing characters
        // outside CP_ACP was corrupted every time the Find-results selection changed.
        std::wstring textW;
        if (dirs > 0)
            textW = ExpandPluralFilesDirsTextW(files, dirs, epfdmSelected, FALSE);
        else
            textW = ExpandPluralBytesFilesDirsTextW(selectedSize, files, dirs, FALSE);
        SendMessageW(HStatusBar, SB_SETTEXTW, 1 | SBT_NOBORDERS, (LPARAM)textW.c_str());
    }
    else
    {
        SendMessageW(HStatusBar, SB_SETTEXTW, 1 | SBT_NOBORDERS, (LPARAM)L"");
    }
}

void CFindDialog::OnColorsChange()
{
    if (MainMenu != NULL)
    {
        MainMenu->SetImageList(HGrayToolBarImageList, TRUE);
        MainMenu->SetHotImageList(HHotToolBarImageList, TRUE);
    }
    if (TBHeader != NULL)
        TBHeader->OnColorsChange();
    if (FoundFilesListView != NULL && FoundFilesListView->HWindow != NULL)
        ListView_SetImageList(FoundFilesListView->HWindow, HFindSymbolsImageList, LVSIL_SMALL);
    if (MenuBar != NULL)
    {
        MenuBar->SetFont();
        MenuBarHeight = MenuBar->GetNeededHeight();
        LayoutControls();
    }
    DarkMode_ApplyListTreeThemeRecursive(HWindow);
    RedrawWindow(HWindow, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}

//****************************************************************************
//
// CFindTBHeader
//

#define FINDTBHDR_BUTTONS 9

CFindTBHeader::CFindTBHeader(HWND hDlg, int ctrlID)
    : CWindow(hDlg, ctrlID, ooAllocated)
{
    CALL_STACK_MESSAGE2("CFindTBHeader::CFindTBHeader(, %d)", ctrlID);
    HNotifyWindow = hDlg;
    Text[0] = 0;
    ErrorsCount = 0;
    InfosCount = 0;
    FoundCount = -1; // force the value to be set
    FlashIconCounter = 0;
    StopFlash = FALSE;

    DWORD exStyle = (DWORD)GetWindowLongPtr(HWindow, GWL_EXSTYLE);
    exStyle |= WS_EX_STATICEDGE;
    SetWindowLongPtr(HWindow, GWL_EXSTYLE, exStyle);
    ApplyFindTBHeaderFrameStyle(HWindow);

    LogToolBar = NULL;
    HWarningIcon = NULL;
    HInfoIcon = NULL;
    HEmptyIcon = NULL;

    ToolBar = new CToolBar(HWindow);

    ToolBar->CreateWnd(HWindow);

    ToolBar->SetImageList(HGrayToolBarImageList);
    ToolBar->SetHotImageList(HHotToolBarImageList);
    ToolBar->SetStyle(TLB_STYLE_IMAGE | TLB_STYLE_TEXT);

    int ids[FINDTBHDR_BUTTONS] = {CM_FIND_FOCUS, CM_FIND_VIEW, CM_FIND_EDIT, CM_FIND_DELETE, CM_FIND_USERMENU, CM_FIND_PROPERTIES, CM_FIND_CLIPCUT, CM_FIND_CLIPCOPY, IDC_FIND_STOP};
    int idx[FINDTBHDR_BUTTONS] = {IDX_TB_FOCUS, IDX_TB_VIEW, IDX_TB_EDIT, IDX_TB_DELETE, IDX_TB_USERMENU, IDX_TB_PROPERTIES, IDX_TB_CLIPBOARDCUT, IDX_TB_CLIPBOARDCOPY, IDX_TB_STOP};

    TLBI_ITEM_INFO2 tii;
    tii.Mask = TLBI_MASK_STYLE | TLBI_MASK_ID | TLBI_MASK_IMAGEINDEX | TLBI_MASK_TEXT;
    tii.Style = TLBI_STYLE_SHOWTEXT;
    int buttonsCount = 0;
    int i;
    for (i = 0; i < FINDTBHDR_BUTTONS; i++)
    {
        tii.ImageIndex = idx[i];
        tii.Text = NULL;
        if (i == 0)
            tii.Text = LoadStrW(IDS_FINDTB_FOCUS);
        tii.ID = ids[i];
        ToolBar->InsertItem2(i, TRUE, &tii);
        buttonsCount++;
    }
    ShowWindow(ToolBar->HWindow, SW_SHOW);
}

BOOL CFindTBHeader::CreateLogToolbar(BOOL errors, BOOL infos)
{
    BOOL justCreated = FALSE;
    if (LogToolBar == NULL)
    {
        LogToolBar = new CToolBar(HWindow);
        if (LogToolBar == NULL)
        {
            TRACE_E(LOW_MEMORY);
            return FALSE;
        }

        LogToolBar->CreateWnd(HWindow);
        LogToolBar->SetStyle(TLB_STYLE_IMAGE);
        WarningDisplayed = FALSE;
        InfoDisplayed = FALSE;

        justCreated = TRUE;
    }

    BOOL change = FALSE;
    TLBI_ITEM_INFO2 tii;
    tii.Mask = TLBI_MASK_STYLE | TLBI_MASK_ID | TLBI_MASK_ICON;
    tii.Style = TLBI_STYLE_SHOWTEXT;
    if (errors && !WarningDisplayed)
    {
        if (InfoDisplayed)
            LogToolBar->RemoveItem(0, TRUE);
        if (HWarningIcon == NULL)
        {
            int iconSize = GetIconSizePx(ICONSIZE_16);
            LoadIconWithScaleDown(NULL, (PCWSTR)IDI_EXCLAMATION, iconSize, iconSize, &HWarningIcon);
        }
        tii.HIcon = HWarningIcon;
        tii.ID = CM_FIND_MESSAGES;
        LogToolBar->InsertItem2(0, TRUE, &tii);
        WarningDisplayed = TRUE;
        change = TRUE;
    }
    if (infos && !errors && !InfoDisplayed)
    {
        if (HInfoIcon == NULL)
        {
            int iconSize = GetIconSizePx(ICONSIZE_16);
            LoadIconWithScaleDown(NULL, (PCWSTR)IDI_INFORMATION, iconSize, iconSize, &HInfoIcon);
        }
        tii.HIcon = HInfoIcon;
        tii.ID = CM_FIND_MESSAGES;
        LogToolBar->InsertItem2(0, TRUE, &tii);
        InfoDisplayed = TRUE;
        change = TRUE;
    }

    if (justCreated)
        ShowWindow(LogToolBar->HWindow, SW_SHOW);

    return change;
}

void CFindTBHeader::OnColorsChange()
{
    ApplyFindTBHeaderFrameStyle(HWindow);
    if (ToolBar != NULL)
    {
        ToolBar->SetImageList(HGrayToolBarImageList);
        ToolBar->SetHotImageList(HHotToolBarImageList);
        ToolBar->OnColorsChanged();
    }
    if (LogToolBar != NULL)
        LogToolBar->OnColorsChanged();
    RedrawWindow(HWindow, NULL, NULL, RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}

int CFindTBHeader::GetNeededHeight()
{
    return ToolBar->GetNeededHeight() + 2;
}

BOOL CFindTBHeader::EnableItem(DWORD position, BOOL byPosition, BOOL enabled)
{
    return ToolBar->EnableItem(position, byPosition, enabled);
}

void CFindTBHeader::SetFoundCount(int foundCount)
{
    if (foundCount != FoundCount)
    {
        FoundCount = foundCount;
        WCHAR buff[200];
        GetWindowTextW(HWindow, buff, 200);
        swprintf_s(Text, buff, foundCount);

        RECT r;
        GetClientRect(HWindow, &r);
        InvalidateRect(HWindow, &r, TRUE);
    }
}

#define FLASH_ICON_COUNT 20
#define FLASH_ICON_DELAY 333

void CFindTBHeader::StartFlashIcon()
{
    StopFlash = FALSE;
    if (GetForegroundWindow() != HNotifyWindow)
        SendMessage(HNotifyWindow, WM_USER_FLASHICON, 0, 0); // if we are not active, postpone flashing
    else
        SetTimer(HWindow, IDT_FLASHICON, FLASH_ICON_DELAY, NULL);
    FlashIconCounter = FLASH_ICON_COUNT;
}

void CFindTBHeader::StopFlashIcon()
{
    StopFlash = TRUE;
}

void CFindTBHeader::SetFont()
{
    if (ToolBar != NULL && ToolBar->HWindow != NULL)
        ToolBar->SetFont();
}

void CFindTBHeader::SetErrorsInfosCount(int errorsCount, int infosCount)
{
    if (ErrorsCount != errorsCount || InfosCount != infosCount)
    {
        BOOL change = FALSE;
        if (errorsCount != 0 || infosCount != 0)
        {
            change = CreateLogToolbar(errorsCount != 0, infosCount != 0);
            if (change)
                StartFlashIcon(); // flash if we are not already flashing
        }
        if (errorsCount == 0 && infosCount == 0 && LogToolBar != NULL)
        {
            DestroyWindow(LogToolBar->HWindow);
            LogToolBar = NULL;
            change = TRUE;
        }
        ErrorsCount = errorsCount;
        InfosCount = infosCount;
        if (change)
        {
            RECT r;
            GetClientRect(HWindow, &r);
            SendMessage(HWindow, WM_SIZE, SIZE_RESTORED,
                        MAKELONG(r.right - r.left, r.bottom - r.top));
            UpdateWindow(HWindow);
        }
    }
}

LRESULT
CFindTBHeader::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CFindTBHeader::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_DESTROY:
    {
        if (FlashIconCounter > 0)
            KillTimer(HWindow, WM_TIMER);
        if (ToolBar != NULL)
            DestroyWindow(ToolBar->HWindow);
        if (LogToolBar != NULL)
            DestroyWindow(LogToolBar->HWindow);
        if (HWarningIcon != NULL)
            DestroyIcon(HWarningIcon);
        if (HInfoIcon != NULL)
            DestroyIcon(HInfoIcon);
        if (HEmptyIcon != NULL)
            DestroyIcon(HEmptyIcon);
        break;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = HANDLES(BeginPaint(HWindow, &ps));
        HANDLES(EndPaint(HWindow, &ps));
        return 0;
    }

    case WM_ERASEBKGND:
    {
        HDC hdc = (HDC)wParam;
        RECT r;
        GetClientRect(HWindow, &r);
        RECT tr = r;
        tr.right -= 7;
        if (LogToolBar != NULL)
            tr.right -= LogToolBar->GetNeededWidth();

        HFONT hOldFont = (HFONT)SelectObject(hdc, (HFONT)SendMessage(HWindow, WM_GETFONT, 0, 0));
        int oldBkMode = SetBkMode(hdc, TRANSPARENT);
        DarkModeColors colors;
        BOOL useDark = DarkMode_GetColors(&colors);
        if (useDark)
        {
            FillRectSolid(hdc, &r, colors.DialogBackground);
            DrawRectOutline(hdc, &r, colors.Border);
            SetTextColor(hdc, colors.DialogText);
        }
        else
            FillRect(hdc, &r, (HBRUSH)(COLOR_3DFACE + 1));
        DrawTextW(hdc, Text, -1, &tr, DT_SINGLELINE | DT_RIGHT | DT_VCENTER);
        SetBkMode(hdc, oldBkMode);
        SelectObject(hdc, hOldFont);

        return TRUE;
    }

    case WM_TIMER:
    {
        BOOL stopped = FALSE;
        if (wParam == IDT_FLASHICON)
        {
            if (FlashIconCounter > 0 && LogToolBar != NULL && LogToolBar->HWindow != NULL)
            {
                if (HEmptyIcon == NULL)
                {
                    int iconSize = GetIconSizePx(ICONSIZE_16);
                    LoadIconWithScaleDown(HInstance, (PCWSTR)IDI_EMPTY, iconSize, iconSize, &HEmptyIcon);
                }
                TLBI_ITEM_INFO2 tii;
                tii.Mask = TLBI_MASK_ICON;
                if ((FlashIconCounter & 0x00000001) == 0)
                    tii.HIcon = HEmptyIcon;
                else
                {
                    tii.HIcon = ErrorsCount > 0 ? HWarningIcon : HInfoIcon;
                    if (StopFlash)
                    {
                        FlashIconCounter = 1;
                        StopFlash = FALSE;
                        stopped = TRUE; // so we do not start flashing again
                    }
                }
                LogToolBar->SetItemInfo2(0, TRUE, &tii);
                UpdateWindow(LogToolBar->HWindow);
                FlashIconCounter--;
            }
            if (FlashIconCounter <= 0)
            {
                KillTimer(HWindow, IDT_FLASHICON);
                if (!stopped && GetForegroundWindow() != HNotifyWindow)
                {
                    // user probably did not see the flashing, repeat it on the next activation on Find
                    SendMessage(HNotifyWindow, WM_USER_FLASHICON, 0, 0);
                }
            }
            return 0;
        }
        break;
    }

    case WM_SIZE:
    {
        InvalidateRect(HWindow, NULL, TRUE);
        int tbW = ToolBar->GetNeededWidth();
        int tbH = ToolBar->GetNeededHeight();
        SetWindowPos(ToolBar->HWindow, NULL, 0, 0, tbW, tbH, SWP_NOZORDER | SWP_NOACTIVATE);

        if (LogToolBar != NULL)
        {
            int width = LOWORD(lParam);
            int height = HIWORD(lParam);
            tbW = LogToolBar->GetNeededWidth();
            tbH = LogToolBar->GetNeededHeight();
            SetWindowPos(LogToolBar->HWindow, NULL, width - tbW, 0, tbW, tbH, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        break;
    }

    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
    {
        OnColorsChange();
        break;
    }

    case WM_COMMAND:
    {
        if ((HWND)lParam == ToolBar->HWindow)
            PostMessage(HNotifyWindow, WM_COMMAND, MAKEWPARAM(LOWORD(wParam), 0), (LPARAM)HWindow);
        else if (LogToolBar != NULL && (HWND)lParam == LogToolBar->HWindow)
            PostMessage(HNotifyWindow, WM_COMMAND, MAKEWPARAM(LOWORD(wParam), 0), (LPARAM)HWindow);
        break;
    }

    case WM_USER_TBGETTOOLTIP:
    {
        TOOLBAR_TOOLTIP* tt = (TOOLBAR_TOOLTIP*)lParam;
        if (tt->HToolBar == ToolBar->HWindow)
        {
            int tooltips[FINDTBHDR_BUTTONS] = {IDS_FINDTBTT_FOCUS, IDS_FINDTBTT_VIEW, IDS_FINDTBTT_EDIT, IDS_FINDTBTT_DELETE, IDS_FINDTBTT_USERMENU, IDS_FINDTBTT_PROPERTIES, IDS_FINDTBTT_CUT, IDS_FINDTBTT_COPY, IDS_FINDTBTT_STOP};
            const unsigned commands[FINDTBHDR_BUTTONS] = {CM_FIND_FOCUS, CM_FIND_VIEW, CM_FIND_EDIT, CM_FIND_DELETE,
                CM_FIND_USERMENU, CM_FIND_PROPERTIES, CM_FIND_CLIPCUT, CM_FIND_CLIPCOPY, IDC_FIND_STOP};
            std::wstring text = LoadStrW(tooltips[tt->Index]);
            if (commands[tt->Index] != IDC_FIND_STOP)
            {
                text = text.substr(0, text.find(L'\t'));
                const auto shortcut = sally::commands::ContextActionShortcutText(HNotifyWindow, commands[tt->Index]);
                if (!shortcut.empty()) text += L'\t' + shortcut;
            }
            wcsncpy_s(tt->Buffer, TOOLTIP_TEXT_MAX, text.c_str(), _TRUNCATE);
            PrepareToolTipTextForAbiBuffer(tt->Buffer, TOOLTIP_TEXT_MAX, FALSE);
        }
        else
        {
            wsprintfW(tt->Buffer, LoadStrW(IDS_FINDTBTT_MESSAGES), ErrorsCount, InfosCount);
        }
        return TRUE;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}

//*********************************************************************************
//
// CFindManageDialog
//

// Stable item addresses belong only to this dialog's editable draft. Published
// records are immutable values and cannot be edited through a shared At pointer.
class CFindOptionsDraft
{
    TIndirectArray<CFindOptionsItem> Items{20, 10};
public:
    const std::shared_ptr<const CFindOptionsSnapshot> Base = FindOptions.Read();
    CFindOptionsDraft()
    {
        for (const auto& value : Base->Items)
        {
            auto item = std::make_unique<CFindOptionsItem>();
            *item = value;
            if (!Add(item.get())) throw std::bad_alloc();
            item.release();
        }
    }
    int GetCount() const { return Items.Count; }
    CFindOptionsItem* At(int index) { return Items[index]; }
    void Delete(int index) { Items.Delete(index); }
    BOOL Add(CFindOptionsItem* item)
    {
        Items.Add(item);
        if (Items.IsGood()) return TRUE;
        Items.ResetState();
        return FALSE;
    }
    bool Commit()
    {
        std::vector<CFindOptionsItem> values;
        for (int index = 0; index < Items.Count; ++index) values.push_back(*Items[index]);
        return FindOptions.Replace(std::move(values), Base->Revision);
    }
};

CFindManageDialog::CFindManageDialog(HWND hParent, const CFindOptionsItem* currenOptionsItem)
    : CCommonDialog(HLanguage, IDD_FINDSETTINGS, IDD_FINDSETTINGS, hParent)
{
    CurrenOptionsItem = currenOptionsItem;
    EditLB = NULL;
    FO = new CFindOptionsDraft();
    if (FO == NULL)
    {
        TRACE_E(LOW_MEMORY);
        return;
    }
}

CFindManageDialog::~CFindManageDialog()
{
    if (FO != NULL)
        delete FO;
}

void CFindManageDialog::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CFindManageDialog::Transfer()");
    if (ti.Type == ttDataToWindow)
    {
        int i;
        for (i = 0; i < FO->GetCount(); i++)
            EditLB->AddItem((INT_PTR)FO->At(i));
        EditLB->SetCurSel(0);
        LoadControls();
        //    EnableButtons();
    }
    else
    {
        if (!FO->Commit())
        {
            gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_FIND_PRESETS_CHANGED));
            ti.ErrorOn(IDC_FFS_NAMES); // keep the draft open after a concurrent replacement
        }
    }
}

void CFindManageDialog::LoadControls()
{
    CALL_STACK_MESSAGE1("CFindManageDialog::LoadControls()");
    INT_PTR itemID;
    EditLB->GetCurSelItemID(itemID);
    BOOL empty = FALSE;
    if (itemID == -1)
        empty = TRUE;

    CFindOptionsItem* item = NULL;
    if (!empty)
        item = (CFindOptionsItem*)itemID;
    else
        item = (CFindOptionsItem*)CurrenOptionsItem;
    SetDlgItemTextW(HWindow, IDC_FFS_NAMED, item->NamedText.c_str());
    SetDlgItemTextW(HWindow, IDC_FFS_LOOKIN, item->LookInText.c_str());
    SetDlgItemTextW(HWindow, IDC_FFS_SUBDIRS, item->SubDirectories ? LoadStrW(IDS_INFODLGYES) : LoadStrW(IDS_INFODLGNO));
    SetDlgItemTextW(HWindow, IDC_FFS_CONTAINING, item->GrepText.c_str());
    BOOL dirty;
    const std::wstring description = item->Criteria.GetAdvancedDescription(dirty);
    SetDlgItemTextW(HWindow, IDC_FFS_ADVANCED, description.c_str());

    EnableWindow(GetDlgItem(HWindow, IDC_FFS_AUTOLOAD), !empty);
    CheckDlgButton(HWindow, IDC_FFS_AUTOLOAD, item->AutoLoad);
}

INT_PTR
CFindManageDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CFindManageDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);

    if (uMsg == WM_DESTROY && NamedDialogActions) { NamedDialogActions->Close(); NamedDialogActions.reset(); }
    if (uMsg == WM_COMMAND && NamedDialogActions && NamedDialogForward != LOWORD(wParam) && NamedDialogActions->Route(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        EditLB = new CEditListBox(HWindow, IDC_FFS_NAMES);
        if (EditLB == NULL)
            TRACE_E(LOW_MEMORY);
        EditLB->MakeHeader(IDC_FFS_NAMESLABEL);
        EditLB->EnableDrag(HWindow);
        if (!InitializeFindListActions(HWindow, L"core.find.settings", EditLB, NamedDialogActions, NamedDialogForward, [this] {
            sally::plugin_actions::ActionState::Fields fields;
            for (int i = 0; i < FO->GetCount(); ++i)
            {
                const auto item = FO->At(i); BOOL dirty = FALSE;
                fields.push_back({static_cast<unsigned>(0x10000 + i), static_cast<std::uint64_t>(item->AutoLoad),
                    item->ItemName + L"\n" + item->NamedText + L"\n" + item->LookInText + L"\n" + item->GrepText + L"\n" + item->Criteria.GetAdvancedDescription(dirty)});
            }
            return fields;
        })) EndDialog(HWindow, IDCANCEL);
        break;
    }

    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDC_FFS_AUTOLOAD:
        {
            if (HIWORD(wParam) == BN_CLICKED)
            {
                int index;
                EditLB->GetCurSel(index);
                if (index != -1)
                {
                    BOOL checked = IsDlgButtonChecked(HWindow, IDC_FFS_AUTOLOAD);
                    int i;
                    for (i = 0; i < FO->GetCount(); i++)
                        if (FO->At(i)->AutoLoad)
                            FO->At(i)->AutoLoad = FALSE;
                    if (checked)
                        FO->At(index)->AutoLoad = TRUE;
                    InvalidateRect(EditLB->HWindow, NULL, TRUE);
                    UpdateWindow(EditLB->HWindow);
                }
            }
            break;
        }

        case IDC_FFS_NAMES:
        {
            if (HIWORD(wParam) == LBN_SELCHANGE)
            {
                EditLB->OnSelChanged();
                LoadControls();
            }
            break;
        }

        case IDC_FFS_ADD:
        {
            CFindOptionsItem* item = new CFindOptionsItem();
            if (item != NULL)
            {
                *item = *CurrenOptionsItem;
                item->BuildItemName();
                if (!FO->Add(item)) { delete item; return TRUE; }
                int index = EditLB->AddItem((INT_PTR)item);
                EditLB->SetCurSel(index);
            }
            else
                TRACE_E(LOW_MEMORY);
            break;
        }
        }
        break;
    }

    case WM_NOTIFY:
    {
        NMHDR* nmhdr = (NMHDR*)lParam;
        switch (nmhdr->idFrom)
        {
        case IDC_FFS_NAMES:
        {
            switch (nmhdr->code)
            {
            case EDTLBN_GETDISPINFO:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                if (dispInfo->ToDo == edtlbGetData)
                {
                    *dispInfo->Text = ((CFindOptionsItem*)dispInfo->ItemID)->ItemName;
                    dispInfo->Bold = ((CFindOptionsItem*)dispInfo->ItemID)->AutoLoad;
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);
                    return TRUE;
                }
                else
                {
                    CFindOptionsItem* item;
                    if (dispInfo->ItemID == -1)
                    {
                        item = new CFindOptionsItem();
                        if (item == NULL)
                        {
                            TRACE_E(LOW_MEMORY);
                            SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                            return TRUE;
                        }
                        *item = *CurrenOptionsItem;
                        if (!FO->Add(item))
                        {
                            delete item;
                            SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);
                            return TRUE;
                        }
                        item->ItemName = *dispInfo->Text;
                        EditLB->SetItemData((INT_PTR)item);
                        LoadControls();
                    }
                    else
                    {
                        item = (CFindOptionsItem*)dispInfo->ItemID;
                        item->ItemName = *dispInfo->Text;
                    }
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                    return TRUE;
                }
                break;
            }
                /*
            case EDTLBN_MOVEITEM:
            {
              EDTLB_DISPINFO *dispInfo = (EDTLB_DISPINFO *)lParam;
              int index;
              EditLB->GetCurSel(index);
              int srcIndex = index;
              int dstIndex = index + (dispInfo->Up ? -1 : 1);

              CFindOptionsItem tmp;
              tmp = *FO->At(srcIndex);
              *FO->At(srcIndex) = *FO->At(dstIndex);
              *FO->At(dstIndex) = tmp;

              SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);  // allow swapping
              return TRUE;
            }
*/
            case EDTLBN_MOVEITEM2:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                int index;
                EditLB->GetCurSel(index);
                int srcIndex = index;
                int dstIndex = dispInfo->NewIndex;

                CFindOptionsItem tmp;
                tmp = *FO->At(srcIndex);
                if (srcIndex < dstIndex)
                {
                    int i;
                    for (i = srcIndex; i < dstIndex; i++)
                        *FO->At(i) = *FO->At(i + 1);
                }
                else
                {
                    int i;
                    for (i = srcIndex; i > dstIndex; i--)
                        *FO->At(i) = *FO->At(i - 1);
                }
                *FO->At(dstIndex) = tmp;

                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow the change
                return TRUE;
            }

            case EDTLBN_DELETEITEM:
            {
                int index;
                EditLB->GetCurSel(index);
                FO->Delete(index);
                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow deletion
                return TRUE;
            }
            }
            break;
        }
        }
        break;
    }

    case WM_DRAWITEM:
    {
        int idCtrl = (int)wParam;
        if (idCtrl == IDC_FFS_NAMES)
        {
            EditLB->OnDrawItem(lParam);
            return TRUE;
        }
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//*********************************************************************************
//
// CFindIgnoreDialog
//

CFindIgnoreDialog::CFindIgnoreDialog(HWND hParent, CFindIgnore* globalIgnoreList)
    : CCommonDialog(HLanguage, IDD_FINDIGNORE, IDD_FINDIGNORE, hParent)
{
    EditLB = NULL;
    DisableNotification = FALSE;
    GlobalIgnoreList = globalIgnoreList;
    HChecked = NULL;
    HUnchecked = NULL;

    IgnoreList = new CFindIgnore;
    if (IgnoreList == NULL)
    {
        TRACE_E(LOW_MEMORY);
        return;
    }
    const auto opening = GlobalIgnoreList->Read();
    if (!opening || !IgnoreList->Load(opening)) { delete IgnoreList; IgnoreList = nullptr; return; }
    BaseRevision = opening->Revision;
}

CFindIgnoreDialog::~CFindIgnoreDialog()
{
    if (HChecked != NULL)
        DestroyIcon(HChecked);
    if (HUnchecked != NULL)
        DestroyIcon(HUnchecked);
    if (IgnoreList != NULL)
        delete IgnoreList;
}

void CFindIgnoreDialog::Transfer(CTransferInfo& ti)
{
    CALL_STACK_MESSAGE1("CFindIgnoreDialog::Transfer()");
    if (ti.Type == ttDataToWindow)
    {
        FillList();
    }
    else
    {
        const auto draft = IgnoreList->Read();
        if (!draft || !GlobalIgnoreList->Replace(draft->Items, BaseRevision))
        {
            const auto error = !draft || GlobalIgnoreList->Version() == BaseRevision
                ? GetErrorTextOwned(ERROR_NOT_ENOUGH_MEMORY) : LoadStrOwned(IDS_ACTION_FIND_IGNORE_CHANGED);
            gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), error.c_str());
            ti.ErrorOn(IDC_FFI_NAMES); // retain the draft; never overwrite another owner
        }
    }
}

BOOL IsIgnorePathValid(const wchar_t* path)
{
    // the path must not contain '?' or '*' -- masks are not supported
    BOOL foundChar = FALSE;
    const wchar_t* p = path;
    while (*p != 0)
    {
        if (*p == '?' || *p == '*')
            return FALSE;
        if (*p == '\\')
            foundChar = TRUE;
        const wchar_t folded = sally::unicode::FoldCharW(*p);
        if (folded >= L'a' && folded <= L'z')
            foundChar = TRUE;
        p++;
    }
    if (!foundChar)
        return FALSE;
    return TRUE;
}

void CFindIgnoreDialog::Validate(CTransferInfo& ti)
{
    int i;
    for (i = 0; i < IgnoreList->GetCount(); i++)
    {
        CFindIgnoreItem* item = IgnoreList->At(i);
        if (item->Enabled && !IsIgnorePathValid(item->Path.c_str()))
        {
            gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_ACBADDRIVE));
            ti.ErrorOn(IDC_FFI_NAMES);
            EditLB->SetCurSel(i);
            PostMessage(HWindow, WM_USER_EDIT, 0, 0);
            return;
        }
    }
}

void CFindIgnoreDialog::FillList()
{
    EditLB->DeleteAllItems();
    int i;
    for (i = 0; i < IgnoreList->GetCount(); i++)
        EditLB->AddItem((INT_PTR)IgnoreList->At(i));
    EditLB->SetCurSel(0);
}

INT_PTR
CFindIgnoreDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CFindIgnoreDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);

    if (uMsg == WM_DESTROY && NamedDialogActions) { NamedDialogActions->Close(); NamedDialogActions.reset(); }
    if (uMsg == WM_COMMAND && NamedDialogActions && NamedDialogForward != LOWORD(wParam) && NamedDialogActions->Route(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        EditLB = new CEditListBox(HWindow, IDC_FFI_NAMES, ELB_ITEMINDEXES | ELB_ENABLECOMMANDS | ELB_SHOWICON | ELB_SPACEASICONCLICK); // we need the enabler and icons
        if (EditLB == NULL)
            TRACE_E(LOW_MEMORY);
        EditLB->MakeHeader(IDC_FFI_NAMESLABEL);
        EditLB->EnableDrag(HWindow);
        int iconSize = GetIconSizePx(ICONSIZE_16);
        HIMAGELIST hIL = CreateCheckboxImagelist(iconSize);
        HUnchecked = ImageList_GetIcon(hIL, 0, ILD_NORMAL);
        HChecked = ImageList_GetIcon(hIL, 1, ILD_NORMAL);
        ImageList_Destroy(hIL);
        if (!InitializeFindListActions(HWindow, L"core.find.ignore-list", EditLB, NamedDialogActions, NamedDialogForward, [this] {
            sally::plugin_actions::ActionState::Fields fields;
            for (int i = 0; i < IgnoreList->GetCount(); ++i)
            {
                const auto item = IgnoreList->At(i);
                fields.push_back({static_cast<unsigned>(0x10000 + i), static_cast<std::uint64_t>(item->Enabled), item->Path});
            }
            return fields;
        })) EndDialog(HWindow, IDCANCEL);
        break;
    }

    case WM_DRAWITEM:
    {
        int idCtrl = (int)wParam;
        if (idCtrl == IDC_FFI_NAMES)
        {
            EditLB->OnDrawItem(lParam);
            return TRUE;
        }
        break;
    }

    case WM_USER_EDIT:
    {
        SetFocus(EditLB->HWindow);
        EditLB->OnBeginEdit();
        return 0;
    }

    case WM_COMMAND:
    {
        if (DisableNotification)
            return 0;

        switch (LOWORD(wParam))
        {
        case IDC_FFI_RESET:
        {
            std::unique_ptr<sally::plugin_actions::DialogActionWindow::ModalOperation> modal;
            if (NamedDialogActions)
            {
                modal = std::make_unique<sally::plugin_actions::DialogActionWindow::ModalOperation>(*NamedDialogActions);
                if (!*modal) return TRUE;
            }
            const bool accepted = gPrompter->ConfirmError(HWindow, LoadStrW(IDS_QUESTION), LoadStrW(IDS_FINDIGNORE_RESET)).type == PromptResult::kOk;
            if (modal && !modal->Finish()) return TRUE;
            if (accepted)
            {
                IgnoreList->Reset();
                FillList();
            }
            return 0;
        }

        case IDC_FFI_NAMES:
        {
            if (HIWORD(wParam) == LBN_SELCHANGE)
                EditLB->OnSelChanged();
            break;
        }
        }
        break;
    }

    case WM_NOTIFY:
    {
        NMHDR* nmhdr = (NMHDR*)lParam;
        switch (nmhdr->idFrom)
        {
        case IDC_FFI_NAMES:
        {
            switch (nmhdr->code)
            {
            case EDTLBN_GETDISPINFO:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                if (dispInfo->ToDo == edtlbGetData)
                {
                    CFindIgnoreItem* item = IgnoreList->At((int)dispInfo->ItemID);
                    // EDTLB_DISPINFO::Buffer is wchar_t*; strcpy here was wrong in both directions.
                    *dispInfo->Text = item->Path;
                    dispInfo->HIcon = item->Enabled ? HChecked : HUnchecked;
                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE);
                    return TRUE;
                }
                else
                {
                    if (dispInfo->ItemID == -1)
                    {
                        if (!IgnoreList->Add(TRUE, dispInfo->Text->c_str()))
                        {
                            TRACE_E(LOW_MEMORY);
                            SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                            return TRUE;
                        }
                        EditLB->SetItemData(IgnoreList->GetCount() - 1);
                    }
                    else
                    {
                        int index = (int)dispInfo->ItemID;
                        CFindIgnoreItem* item = IgnoreList->At(index);
                        IgnoreList->Set(index, item->Enabled, dispInfo->Text->c_str());
                    }

                    SetWindowLongPtr(HWindow, DWLP_MSGRESULT, TRUE);
                    return TRUE;
                }
                break;
            }

            case EDTLBN_ENABLECOMMANDS:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                int index;
                EditLB->GetCurSel(index);
                dispInfo->Enable = TLBHDRMASK_NEW | TLBHDRMASK_MODIFY;
                if (index > 0 && index < IgnoreList->GetCount())
                    dispInfo->Enable |= TLBHDRMASK_UP;
                if (index < IgnoreList->GetCount())
                    dispInfo->Enable |= TLBHDRMASK_DELETE;
                if (index < IgnoreList->GetCount() - 1)
                    dispInfo->Enable |= TLBHDRMASK_DOWN;
                return TRUE;
            }

            case EDTLBN_MOVEITEM2:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                int index;
                EditLB->GetCurSel(index);
                IgnoreList->Move(index, dispInfo->NewIndex);
                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow the change
                return TRUE;
            }

            case EDTLBN_ICONCLICKED:
            {
                EDTLB_DISPINFO* dispInfo = (EDTLB_DISPINFO*)lParam;
                if (dispInfo->ItemID >= 0 && dispInfo->ItemID < IgnoreList->GetCount())
                {
                    CFindIgnoreItem* item = IgnoreList->At((int)dispInfo->ItemID);
                    item->Enabled = item->Enabled ? FALSE : TRUE;
                    EditLB->RedrawFocusedItem();
                }
                return TRUE;
            }

            case EDTLBN_DELETEITEM:
            {
                int index;
                EditLB->GetCurSel(index);
                IgnoreList->Delete(index);
                SetWindowLongPtr(HWindow, DWLP_MSGRESULT, FALSE); // allow deletion
                return TRUE;
            }
            }
            break;
        }
        }
        break;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//****************************************************************************
//
// Drag&Drop + Clipboard Copy&Cut
//

BOOL CFindDialog::InitializeOle()
{
    if (!OleInitialized)
    {
        // S_FALSE also owns a successful OLE initialization reference. Shell
        // providers may have initialized this UI thread before its first Copy.
        OleInitialized = SUCCEEDED(OleInitialize(NULL));
    }
    return OleInitialized;
}

void CFindDialog::UninitializeOle()
{
    if (OleInitialized)
    {
        __try
        {
            OleFlushClipboard(); // hand over data from the IDataObject left on the clipboard (this releases the IDataObject)
            OleUninitialize();
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            OCUExceptionHasOccured++;
        }
        OleInitialized = FALSE;
    }
}

const wchar_t*
CFindDialog::GetName(int index)
{
    if (index < 0 || index >= FoundFilesListView->GetCount())
        return FALSE;
    return FoundFilesListView->At(index)->NameW.c_str();
}

const wchar_t*
CFindDialog::GetPath(int index)
{
    if (index < 0 || index >= FoundFilesListView->GetCount())
        return FALSE;
    return FoundFilesListView->At(index)->PathW.c_str();
}

BOOL CFindDialog::GetCommonPrefixPath(std::wstring& prefix, int& commonPrefixChars)
{
    HWND hListView = FoundFilesListView->HWindow;
    DWORD selCount = ListView_GetSelectedCount(hListView);
    if (selCount == 0)
    {
        TRACE_E("Selected count = 0");
        return FALSE;
    }

    std::wstring path;

    int index = -1;
    do
    {
        index = ListView_GetNextItem(FoundFilesListView->HWindow, index, LVNI_SELECTED);
        if (index != -1)
        {
            CFoundFilesData* file = FoundFilesListView->At(index);
            if (path.empty())
            {
                path = file->PathW;
            }
            else
            {
                const int count = CommonPrefixLength(path.c_str(), file->PathW.c_str());
                if (count == 0)
                    return FALSE; // there is no common path part
                if (count < (int)path.size())
                    path.resize(count);
            }
        }
    } while (index != -1);

    if (path.empty())
        return FALSE;
    prefix = std::move(path);
    commonPrefixChars = (int)prefix.size();
    return TRUE;
}

// Wide common prefix plus each selected item's path relative to that prefix.
BOOL CFindDialog::GetCommonPrefixPathW(std::wstring& prefix, std::vector<std::wstring>& namesW)
{
    prefix.clear();
    namesW.clear();

    HWND hListView = FoundFilesListView->HWindow;
    if (ListView_GetSelectedCount(hListView) == 0)
    {
        TRACE_E("Selected count = 0");
        return FALSE;
    }

    std::wstring path;
    std::vector<const CFoundFilesData*> selected;
    int index = -1;
    do
    {
        index = ListView_GetNextItem(hListView, index, LVNI_SELECTED);
        if (index != -1)
        {
            const CFoundFilesData* file = FoundFilesListView->At(index);
            // CFoundFilesData owns only the exact UTF-16 identity. An incomplete row cannot
            // be resolved into a shell item, so decline it instead of inventing a fallback.
            if (file->PathW.empty() || file->NameW.empty())
                return FALSE;

            if (path.empty())
            {
                path = file->PathW;
            }
            else
            {
                int count = CommonPrefixLength(path.c_str(), file->PathW.c_str());
                if (count == 0)
                    return FALSE; // there is no common path part
                if (count < (int)path.length())
                    path.resize(count);
            }
            selected.push_back(file);
        }
    } while (index != -1);

    if (path.empty() || selected.empty())
        return FALSE;

    prefix = path;
    for (const CFoundFilesData* file : selected)
    {
        namesW.push_back(sally::find::MakeRelativeSelectionName(prefix, file->PathW,
                                                                 file->NameW));
    }
    return TRUE;
}

struct CMyEnumFileNamesData
{
    CFindDialog* FindDialog;
    HWND HListView;
    int CommonPrefixChars; // number of characters in the common path
    int LastIndex;
};

static std::wstring MyEnumFileNamesBuffer; // callback result is valid until the next GUI-thread call
const wchar_t* MyEnumFileNames(int index, void* param)
{
    CMyEnumFileNamesData* data = (CMyEnumFileNamesData*)param;
    int foundIndex = ListView_GetNextItem(data->HListView, data->LastIndex, LVNI_SELECTED);
    if (foundIndex != -1)
    {
        data->LastIndex = foundIndex;
        const wchar_t* p = data->FindDialog->GetPath(foundIndex) + data->CommonPrefixChars;
        while (*p == '\\')
            p++;
        if (*p != 0)
        {
            MyEnumFileNamesBuffer = p;
            SalPathAddBackslashW(MyEnumFileNamesBuffer);
        }
        else
            MyEnumFileNamesBuffer.clear();
        MyEnumFileNamesBuffer += data->FindDialog->GetName(foundIndex);
        return MyEnumFileNamesBuffer.c_str();
    }
    TRACE_E("Next item was not found");
    return NULL;
}

// Returns the verb's own result; a handler that crashed counts as a failure.
HRESULT ContextMenuInvoke(IContextMenu2* contextMenu, CMINVOKECOMMANDINFO* ici)
{
    CALL_STACK_MESSAGE_NONE

    // temporarily lower the thread priority so a misbehaving shell extension does not hog the CPU
    HANDLE hThread = GetCurrentThread(); // pseudo-handle, no need to release
    int oldThreadPriority = GetThreadPriority(hThread);
    SetThreadPriority(hThread, THREAD_PRIORITY_NORMAL);

    HRESULT result = E_UNEXPECTED;
    __try
    {
        result = contextMenu->InvokeCommand(ici);
    }
    __except (CCallStack::HandleException(GetExceptionInformation(), 8))
    {
        ICExceptionHasOccured++;
    }

    SetThreadPriority(hThread, oldThreadPriority);
    return result;
}

void ContextMenuQuery(IContextMenu2* contextMenu, HMENU h)
{
    CALL_STACK_MESSAGE_NONE

    // temporarily lower the thread priority so a misbehaving shell extension does not hog the CPU
    HANDLE hThread = GetCurrentThread(); // pseudo-handle, no need to release
    int oldThreadPriority = GetThreadPriority(hThread);
    SetThreadPriority(hThread, THREAD_PRIORITY_NORMAL);

    __try
    {
        UINT flags = CMF_NORMAL | CMF_EXPLORE;
        // handle the pressed Shift - extended context menu, on W2K there is for example Run as...
#define CMF_EXTENDEDVERBS 0x00000100 // rarely used verbs
        BOOL shiftPressed = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (shiftPressed)
            flags |= CMF_EXTENDEDVERBS;

        contextMenu->QueryContextMenu(h, 0, 0, -1, flags);
    }
    __except (CCallStack::HandleException(GetExceptionInformation(), 9))
    {
        QCMExceptionHasOccured++;
    }

    SetThreadPriority(hThread, oldThreadPriority);
}

void CFindDialog::OnDrag(BOOL rightMouseButton)
{
    if (!InitializeOle())
        return;

    HWND hListView = FoundFilesListView->HWindow;
    DWORD selCount = ListView_GetSelectedCount(hListView);
    if (selCount < 1)
        return;

    std::wstring commonPrefixPath;
    int commonPrefixChars;
    if (!GetCommonPrefixPath(commonPrefixPath, commonPrefixChars))
    {
        gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_COMMONPREFIXNOTFOUND));
        return;
    }

    // save the focused item and its index
    CFoundFilesData lastFocusedItem;
    int lastFocusedIndex = ListView_GetNextItem(FoundFilesListView->HWindow, 0, LVIS_FOCUSED);
    if (lastFocusedIndex != -1)
    {
        CFoundFilesData* lastItem = FoundFilesListView->At(lastFocusedIndex);
        lastFocusedItem.Set(lastItem->PathW.c_str(), lastItem->NameW.c_str(),
                            lastItem->Size, lastItem->Attr, &lastItem->LastWrite, lastItem->IsDir);
    }

    CMyEnumFileNamesData data;
    data.FindDialog = this;
    data.HListView = hListView;
    data.CommonPrefixChars = commonPrefixChars;
    data.LastIndex = -1;

    CImpIDropSource* dropSource = new CImpIDropSource(FALSE);
    if (dropSource == NULL)
    {
        TRACE_E(LOW_MEMORY);
        return;
    }

    IDataObject* dataObject = CreateIDataObjectW(MainWindow->HWindow, commonPrefixPath.c_str(),
                                                selCount, MyEnumFileNames, &data);
    if (dataObject == NULL)
    {
        gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_FOUNDITEMNOTFOUND));
        dropSource->Release();
        return;
    }

    DWORD dwEffect;
    HRESULT hr = DoDragDrop(dataObject, dropSource,
                            DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK,
                            &dwEffect);

    if (hr == DRAGDROP_S_DROP)
    {
        // returns dwEffect == 0 for MOVE, see the "Handling Shell Data Transfer Scenarios" section
        // "Handling Optimized Move Operations": http://msdn.microsoft.com/en-us/library/windows/desktop/bb776904%28v=vs.85%29.aspx
        // shortened: an optimized Move is performed, meaning no copy is made to the target followed by deletion
        //            of the original. this avoids accidentally deleting the source before it’s actually moved (which might not be moved yet),
        //            the operation returns DROPEFFECT_NONE or DROPEFFECT_COPY,
        // so we implement this workaround
        if (!rightMouseButton && // right button has a menu: dropSource->LastEffect contains the effect before showing the menu, not the final one: the final effect (except for Move) is in dwEffect -  for Move it is 0, same as for Cancel, so we cannot distinguish Move from Cancel and therefore we’d better not delete anything
            (dropSource->LastEffect & DROPEFFECT_MOVE))
        {
            // because the move operation runs in its own thread, the files are not deleted yet
            // therefore we force a remove (a hack, but it saves a week of coding...)
            FoundFilesListView->CheckAndRemoveSelectedItems(TRUE, lastFocusedIndex, &lastFocusedItem);
        }
    }

    dropSource->Release();
    dataObject->Release();
}

void CFindDialog::OnContextMenu(int x, int y)
{
    if (ContextMenu || (NamedActions && NamedActions->Active())) return;
    const auto continuation = NamedActions ? NamedActions->HoldContinuation() : nullptr;
    if (NamedActions && !continuation) return;
    if (!InitializeOle())
        return;

    HWND hListView = FoundFilesListView->HWindow;
    DWORD selCount = ListView_GetSelectedCount(hListView);
    if (selCount < 1)
        return;
    // The menu describes this selection, even if its nested loop processes a
    // refresh or another state change before the user chooses a command.
    auto menuOrigin = NamedActions ? NamedActions->Capture() : sally::commands::Origin{};
    menuOrigin.Source = sally::commands::ActionSource::Menu;

    // Resolve the selected paths from their native UTF-16 identities.
    std::wstring prefixW;
    std::vector<std::wstring> namesW;
    if (!GetCommonPrefixPathW(prefixW, namesW))
    {
        gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_COMMONPREFIXNOTFOUND));
        return;
    }
    ContextMenu = CreateSelectionContextMenu(prefixW, namesW);

    if (ContextMenu != NULL)
    {
        const wchar_t* selectedAction = nullptr;
        HMENU hMenu = CreatePopupMenu();
        ContextMenuQuery(ContextMenu, hMenu);
        RemoveUselessSeparatorsFromMenu(hMenu);

        CMenuPopup popup;
        popup.SetTemplateMenu(hMenu);
        popup.SetTemplateItemAdapter([this, menuOrigin, provider = ContextMenu](CMenuPopup& loaded)
        {
            if (NamedActions) NamedActions->UpdateShellMenu(loaded, provider, menuOrigin, sally::commands::CoreFindShellAction);
        });
        DWORD cmd = popup.Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON,
                                x, y, HWindow, NULL);
        // Modifier parameters belong to the choice, not the opening gesture
        // (Shift+F10 must not turn a later plain Delete into permanent deletion).
        unsigned modifiers = 0;
        if (popup.GetSelectionModifiers(modifiers)) menuOrigin.InputModifiers = modifiers;
        if (cmd != 0)
        {
            std::wstring cmdName;
            AuxGetCommandString(ContextMenu, cmd, GCS_VERBW, NULL, cmdName);
            const auto action = sally::commands::CoreFindShellAction(cmdName);
            if (action && NamedActions)
            {
                selectedAction = action;
            }
            else
            {
                BOOL cmdCut = _wcsicmp(cmdName.c_str(), L"cut") == 0;
                BOOL cmdCopy = _wcsicmp(cmdName.c_str(), L"copy") == 0;
                BOOL cmdDelete = _wcsicmp(cmdName.c_str(), L"delete") == 0;

                CShellExecuteWnd shellExecuteWnd;
                CMINVOKECOMMANDINFOEX ici;
                ZeroMemory(&ici, sizeof(CMINVOKECOMMANDINFOEX));
                ici.cbSize = sizeof(CMINVOKECOMMANDINFOEX);
                ici.fMask = CMIC_MASK_PTINVOKE;
                if (CanUseShellExecuteWndAsParent(cmdName.c_str()))
                    ici.hwnd = shellExecuteWnd.Create(HWindow, L"SEW: CFindDialog::OnContextMenu cmd=%d cmdName=%s", cmd, cmdName.c_str());
                else
                    ici.hwnd = HWindow;
                ici.lpVerb = MAKEINTRESOURCEA(cmd); // CMINVOKECOMMANDINFOEX::lpVerb (inherited from the base struct) stays LPCSTR regardless of the Ex/wide fields - MAKEINTRESOURCEA matches that always, not the TCHAR-generic macro
                ici.nShow = SW_SHOWNORMAL;
                ici.ptInvoke.x = x;
                ici.ptInvoke.y = y;

                BOOL invoked = FALSE;
                if (!cmdDelete)
                {
                    invoked = SUCCEEDED(ContextMenuInvoke(ContextMenu, (CMINVOKECOMMANDINFO*)&ici)); // invoke delete ourselves so it behaves the same via key or context menu
                }

                // Mark only a clipboard the verb really filled (see FindShellVerb.h).
                if ((cmdCut || cmdCopy) && invoked)
                {
                    // also set the preferred drop effect and the origin from Salamander
                    SetClipCutCopyInfo(HWindow, cmdCopy, TRUE);
                }

                // post the Delete command
                if (cmdDelete && !sally::commands::PostContextActionCommand(HWindow, CM_FIND_DELETE, 0, sally::commands::ActionSource::Menu))
                    PostMessage(HWindow, WM_COMMAND, CM_FIND_DELETE, 0);
            }
        }
        ContextMenu->Release();
        ContextMenu = NULL;
        DestroyMenu(hMenu);
        // Release the old shell-menu provider before an action reacquires its
        // operation adapter. The captured selection is revalidated on entry.
        if (selectedAction && NamedActions)
            NamedActions->Invoke(selectedAction, menuOrigin);
    }
    else
        gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_FOUNDITEMNOTFOUND));
}

IContextMenu2* CFindDialog::CreateSelectionContextMenu(const std::wstring& prefix, const std::vector<std::wstring>& names)
{
    return CreateIContextMenu2W(HWindow, prefix.c_str(), names);
}

sally::find::ShellVerbOutcome CFindDialog::InvokeContextMenu(const wchar_t* lpVerb)
{
    sally::find::ShellVerbOutcome ret = sally::find::ShellVerbOutcome::NotRun;
    const auto canContinue = CaptureFormContinuation();
    HWND hListView = FoundFilesListView->HWindow;
    DWORD selCount = ListView_GetSelectedCount(hListView);
    if (selCount < 1)
        return ret;
    HCURSOR hOldCursor = SetCursor(LoadCursor(NULL, IDC_WAIT));
    if (canContinue() && InitializeOle() && canContinue())
    {
        // Resolve the selected paths from their native UTF-16 identities.
        std::wstring prefixW;
        std::vector<std::wstring> namesW;
        const BOOL havePrefix = GetCommonPrefixPathW(prefixW, namesW);
        IContextMenu2* menu = havePrefix ? CreateSelectionContextMenu(prefixW, namesW) : NULL;
        const bool haveMenu = menu != NULL;
        bool invoked = false;

        if (!canContinue())
        {
            if (menu) menu->Release();
            SetCursor(hOldCursor);
            return sally::find::ShellVerbOutcome::NotRun;
        }

        if (menu != NULL || havePrefix)
        {
            if (menu != NULL)
            {
                CShellExecuteWnd shellExecuteWnd;
                const HWND invokeParent = shellExecuteWnd.Create(HWindow, L"SEW: CFindDialog::InvokeContextMenu lpVerb=%s", lpVerb);
                POINT invokePoint;
                GetListViewContextMenuPos(FoundFilesListView->HWindow, &invokePoint);
                sally::find::ShellVerbInvocation ici(lpVerb, prefixW, invokeParent, invokePoint);

                if (canContinue()) invoked = SUCCEEDED(ContextMenuInvoke(menu, ici.Get()));
                menu->Release();
            }
            else
                gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_FOUNDITEMNOTFOUND));
        }
        else
            gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_COMMONPREFIXNOTFOUND));

        ret = sally::find::ClassifyShellVerb(havePrefix != FALSE, haveMenu, invoked);
    }
    SetCursor(hOldCursor);
    return ret;
}

void CFindDialog::OnCutOrCopy(BOOL cut)
{
    if (sally::find::ShellVerbMayMarkClipboard(InvokeContextMenu(cut ? L"cut" : L"copy")))
    {
        // also set the preferred drop effect and origin from Salamander
        SetClipCutCopyInfo(HWindow, !cut, TRUE);
    }
}

void CFindDialog::OnProperties()
{
    InvokeContextMenu(L"properties");
}

void CFindDialog::OnOpen(BOOL onlyFocused)
{
    int count = ListView_GetSelectedCount(FoundFilesListView->HWindow);
    if (count == 0)
        return;
    const auto canContinue = CaptureFormContinuation();
    std::vector<int> indices;
    int index = -1;
    do
    {
        index = ListView_GetNextItem(FoundFilesListView->HWindow, index, onlyFocused ? LVNI_FOCUSED : LVNI_SELECTED);
        if (index != -1) indices.push_back(index);
    } while (!onlyFocused && index != -1);
    std::vector<sally::commands::UserMenuFile> files;
    if (!FoundFilesListView->CopySelectedIdentities(indices, files) || !canContinue() || !InitializeOle())
        return;

    // Association handlers can pump arbitrary messages. Own the original names
    // before the first call, and stop if a later call would use changed intent.
    // Open retains its focused-file policy; Open Selected uses the captured set.
    for (const auto& file : files)
    {
        if (!canContinue()) break;
        BOOL setWait = (GetCursor() != LoadCursor(NULL, IDC_WAIT)); // already waiting?
        HCURSOR oldCur;
        if (setWait)
            oldCur = SetCursor(LoadCursor(NULL, IDC_WAIT));

        std::wstring fullPath = file.Path;
        SalPathAppendW(fullPath, file.Name.c_str());

        ExecuteAssociationW(HWindow, file.Path.c_str(), file.Name.c_str());
        if (ActionTargets) ActionTargets->RecordFileOpen(std::move(fullPath));
        else if (GetCurrentThreadId() == MainThreadID && MainWindow && MainWindow->FileHistory)
            MainWindow->FileHistory->AddFile(fhitOpen, 0, fullPath.c_str());
        if (setWait)
            SetCursor(oldCur);
    }
}

//****************************************************************************
//
// CFindDuplicatesDialog
//

BOOL CFindDuplicatesDialog::SameName = TRUE;
BOOL CFindDuplicatesDialog::SameSize = TRUE;
BOOL CFindDuplicatesDialog::SameContent = TRUE;

CFindDuplicatesDialog::CFindDuplicatesDialog(HWND hParent)
    : CCommonDialog(HLanguage, IDD_FIND_DUPLICATE, IDD_FIND_DUPLICATE, hParent)
{
}

void CFindDuplicatesDialog::Validate(CTransferInfo& ti)
{
    BOOL sameName = IsDlgButtonChecked(HWindow, IDC_FD_SAME_NAME);
    BOOL sameSize = IsDlgButtonChecked(HWindow, IDC_FD_SAME_SIZE);
    if (!sameName && !sameSize)
    {
        gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(IDS_FIND_DUPS_NO_OPTION));
        ti.ErrorOn(IDC_FD_SAME_NAME);
    }
}

void CFindDuplicatesDialog::Transfer(CTransferInfo& ti)
{
    ti.CheckBox(IDC_FD_SAME_NAME, SameName);
    ti.CheckBox(IDC_FD_SAME_SIZE, SameSize);
    ti.CheckBox(IDC_FD_SAME_CONTENT, SameContent);

    if (ti.Type == ttDataToWindow)
        EnableControls();
}

void CFindDuplicatesDialog::EnableControls()
{
    BOOL sameSize = IsDlgButtonChecked(HWindow, IDC_FD_SAME_SIZE);
    if (!sameSize)
        CheckDlgButton(HWindow, IDC_FD_SAME_CONTENT, BST_UNCHECKED);
    EnableWindow(GetDlgItem(HWindow, IDC_FD_SAME_CONTENT), sameSize);
}

INT_PTR
CFindDuplicatesDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CFindDuplicatesDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    if (uMsg == WM_DESTROY && NamedDialogActions) { NamedDialogActions->Close(); NamedDialogActions.reset(); }
    if (uMsg == WM_COMMAND && NamedDialogActions && NamedDialogForward != LOWORD(wParam) && NamedDialogActions->Route(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_INITDIALOG:
        if (!sally::commands::InitializeFindDialogActions(HWindow, L"core.find.duplicates", NamedDialogActions, NamedDialogForward)) EndDialog(HWindow, IDCANCEL);
        break;
    case WM_COMMAND:
    {
        if (HIWORD(wParam) == BN_CLICKED)
            EnableControls();
        break;
    }
    }

    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}

//*********************************************************************************
//
// CFindLog
//

#define DEFERRED_ERRORS_MAX 300 // maximum number of remembered errors

CFindLog::CFindLog()
    : Items(1, 50)
{
    Clean();
}

CFindLog::~CFindLog()
{
    Clean();
}

void CFindLog::Clean()
{
    int i;
    for (i = 0; i < Items.Count; i++)
    {
        CFindLogItem* item = &Items[i];
        free(item->Text);
        free(item->Path);
    }
    Items.DetachMembers();
    SkippedErrors = 0;
    ErrorCount = 0;
    InfoCount = 0;
}

BOOL CFindLog::Add(DWORD flags, const wchar_t* text, const wchar_t* path)
{
    CFindLogItem item;

    if (flags & FLI_ERROR)
        ErrorCount++;
    else
        InfoCount++;

    if (Items.Count >= DEFERRED_ERRORS_MAX)
    {
        SkippedErrors++;
        return TRUE;
    }

    item.Flags = flags;
    item.Text = DupStr(text == NULL ? L"" : text);
    if (item.Text == NULL)
    {
        TRACE_E(LOW_MEMORY);
        return FALSE;
    }

    item.Path = DupStr(path == NULL ? L"" : path);
    if (item.Path == NULL)
    {
        TRACE_E(LOW_MEMORY);
        free(item.Text);
        return FALSE;
    }

    Items.Add(item);
    if (!Items.IsGood())
    {
        TRACE_E(LOW_MEMORY);
        free(item.Text);
        free(item.Path);
        Items.ResetState();
        return FALSE;
    }

    return TRUE;
}

const CFindLogItem*
CFindLog::Get(int index)
{
    if (index < 0 || index >= Items.Count)
    {
        TRACE_E("Index is out of range");
        return NULL;
    }
    return &Items[index];
}

//*********************************************************************************
//
// CFindLogDialog
//

CFindLogDialog::CFindLogDialog(HWND hParent, CFindLog* log,
    std::shared_ptr<sally::commands::MainActionTargets> targets, sally::commands::Origin opening)
    : CCommonDialog(HLanguage, IDD_FIND_LOG, IDD_FIND_LOG, hParent)
{
    ActionTargets = std::move(targets); ActionOpening = std::move(opening);
    Log = log;
    HListView = NULL;
}

void CFindLogDialog::Transfer(CTransferInfo& ti)
{
    if (ti.Type == ttDataToWindow)
    {
        HListView = GetDlgItem(HWindow, IDC_FINDLOG_LIST);

        int iconSize = GetIconSizePx(ICONSIZE_16);
        HIMAGELIST hIcons = ImageList_Create(iconSize, iconSize, ILC_MASK | GetImageListColorFlags(), 2, 0); // the listview will destroy this image list

        HICON hWarning;
        LoadIconWithScaleDown(NULL, (PCWSTR)IDI_EXCLAMATION, iconSize, iconSize, &hWarning);
        HICON hInfo;
        LoadIconWithScaleDown(NULL, (PCWSTR)IDI_INFORMATION, iconSize, iconSize, &hInfo);
        ImageList_SetImageCount(hIcons, 2);
        ImageList_ReplaceIcon(hIcons, 0, hWarning);
        ImageList_ReplaceIcon(hIcons, 1, hInfo);
        DestroyIcon(hWarning);
        DestroyIcon(hInfo);
        HIMAGELIST hOldIcons = ListView_SetImageList(HListView, hIcons, LVSIL_SMALL);
        if (hOldIcons != NULL)
            ImageList_Destroy(hOldIcons);

        DWORD exFlags = LVS_EX_FULLROWSELECT;
        DWORD origFlags = ListView_GetExtendedListViewStyle(HListView);
        ListView_SetExtendedListViewStyle(HListView, origFlags | exFlags); // 4.71

        // initialize columns
        int header[] = {IDS_FINDLOG_TYPE, IDS_FINDLOG_TEXT, IDS_FINDLOG_PATH, -1};

        LVCOLUMNW lvc;
        lvc.mask = LVCF_FMT | LVCF_TEXT | LVCF_SUBITEM;
        lvc.fmt = LVCFMT_LEFT;
        int i;
        for (i = 0; header[i] != -1; i++)
        {
            std::wstring headerText = LoadStrOwned(header[i]);
            lvc.pszText = headerText.data();
            lvc.iSubItem = i;
            SendMessageW(HListView, LVM_INSERTCOLUMNW, i, (LPARAM)&lvc);
        }

        // add items
        LVITEM lvi;
        lvi.mask = LVIF_IMAGE;
        lvi.iSubItem = 0;
        const CFindLogItem* item;
        for (i = 0; i < Log->GetCount(); i++)
        {
            item = Log->Get(i);

            lvi.iItem = i;
            lvi.iSubItem = 0;
            lvi.iImage = (item->Flags & FLI_ERROR) != 0 ? 0 : 1;
            ListView_InsertItem(HListView, &lvi);
            {
                LVITEMW _lvi;
                _lvi.iSubItem = 0;
                std::wstring itemType = LoadStrOwned((item->Flags & FLI_ERROR) != 0 ? IDS_FINDLOG_ERROR : IDS_FINDLOG_INFO);
                _lvi.pszText = itemType.data();
                SendMessageW(HListView, LVM_SETITEMTEXTW, (WPARAM)i, (LPARAM)&_lvi);
            }

            // remove '\r' and '\n' characters from the text
            std::wstring text = item->Text != NULL ? item->Text : L"";
            for (wchar_t& ch : text)
                if (ch == L'\r' || ch == L'\n')
                    ch = L' ';

            ListView_SetItemTextW(HListView, i, 1, text.data());
            ListView_SetItemTextW(HListView, i, 2, item->Path);
        }

        if (Log->GetSkippedCount() > 0)
        {
            const std::wstring skippedText = FormatStrW(LoadStrW(IDS_FINDERRORS_SKIPPING), Log->GetSkippedCount());

            lvi.iItem = i;
            lvi.iSubItem = 0;
            lvi.iImage = 1; // question
            ListView_InsertItem(HListView, &lvi);
            {
                LVITEMW _lvi;
                _lvi.iSubItem = 0;
                std::wstring itemType = LoadStrOwned(IDS_FINDLOG_INFO);
                _lvi.pszText = itemType.data();
                SendMessageW(HListView, LVM_SETITEMTEXTW, (WPARAM)i, (LPARAM)&_lvi);
            }
            ListView_SetItemTextW(HListView, i, 1, const_cast<wchar_t*>(skippedText.c_str()));
        }

        // select the first item
        DWORD state = LVIS_SELECTED | LVIS_FOCUSED;
        ListView_SetItemState(HListView, 0, state, state);

        // set column widths
        ListView_SetColumnWidth(HListView, 0, LVSCW_AUTOSIZE_USEHEADER);
        ListView_SetColumnWidth(HListView, 1, LVSCW_AUTOSIZE_USEHEADER);
        ListView_SetColumnWidth(HListView, 2, LVSCW_AUTOSIZE_USEHEADER);
    }
}

void CFindLogDialog::OnFocusFile()
{
    CALL_STACK_MESSAGE1("CFindLogDialog::OnFocusFile()");
    const CFindLogItem* item = GetSelectedItem();
    if (item == NULL)
        return;

    if (SalamanderBusy)
    {
        Sleep(200); // give Salamander time - if we switched from the main window,
                    // the menu message queue might still be processing
        if (SalamanderBusy)
        {
            gPrompter->ShowInfo(HWindow, LoadStrW(IDS_INFOTITLE), LoadStrW(IDS_SALAMANDBUSY2));
            return;
        }
    }
    std::wstring focusPath;
    std::wstring focusName;
    if (!sally::find::SplitFindLogFocusPath(item->Path, focusPath, focusName))
    {
        TRACE_E("Find log path has no focusable final component.");
        return;
    }
    if (ActionTargets)
    {
        auto origin = NamedDialogActions ? sally::commands::FindDialogInvocationOrigin(HWindow, *NamedDialogActions) : std::optional<sally::commands::Origin>{ActionOpening};
        if (origin) origin->ContinuationTarget = ActionOpening.ContinuationTarget;
        const auto parent = NamedDialogActions ? sally::commands::FindDialogParentRevision(HWindow) : sally::commands::Origin{};
        if (!origin || (NamedDialogActions && !parent.Endpoint) || !ActionTargets->QueueFileFocus(*origin, std::move(focusPath), std::move(focusName), parent))
            gPrompter->ShowInfo(HWindow, LoadStrW(IDS_INFOTITLE), LoadStrW(IDS_ACTION_STALE));
        return;
    }
    if (NamedDialogActions) return; // A connected source never retargets the active panel.
    SendMessage(MainWindow->GetActivePanel()->HWindow, WM_USER_FOCUSFILE,
                (WPARAM)focusName.c_str(), (LPARAM)focusPath.c_str());
}

void CFindLogDialog::OnIgnore()
{
    CALL_STACK_MESSAGE1("CFindLogDialog::OnIgnore()");
    const CFindLogItem* item = GetSelectedItem();
    if (item == NULL)
        return;

    const std::wstring path = item->Path ? item->Path : L"";
    std::unique_ptr<sally::plugin_actions::DialogActionWindow::ModalOperation> modal;
    if (NamedDialogActions)
    {
        modal = std::make_unique<sally::plugin_actions::DialogActionWindow::ModalOperation>(*NamedDialogActions);
        if (!*modal) return;
    }
    CTruncatedString str;
    // was Set() (narrow), whose text CMessageBox never reads -- this
    // confirmation showed a blank body every time. item->Path is already wchar_t*.
    str.SetW(LoadStrW(IDS_FINDLOG_IGNORE), path.c_str());
    CMessageBox msgBox(HWindow, MSGBOXEX_OKCANCEL | MSGBOXEX_ICONQUESTION,
                       LoadStrW(IDS_QUESTION), &str, NULL, NULL, NULL, 0, NULL, NULL, NULL, NULL);
    const bool accepted = msgBox.Execute() == IDOK;
    if (modal && !modal->Finish()) return;
    if (accepted && !FindIgnore.AddUnique(TRUE, path.c_str()))
        gPrompter->ShowError(HWindow, LoadStrW(IDS_ERRORTITLE), GetErrorTextOwned(ERROR_NOT_ENOUGH_MEMORY).c_str());
}

const CFindLogItem*
CFindLogDialog::GetSelectedItem()
{
    CALL_STACK_MESSAGE1("CFindLogDialog::OnIgnore()");
    int index = ListView_GetNextItem(HListView, -1, LVNI_SELECTED);
    if (index < 0 || index >= Log->GetCount())
        return NULL;
    return Log->Get(index);
}

void CFindLogDialog::EnableControls()
{
    const CFindLogItem* item = GetSelectedItem();
    BOOL path = item != NULL && item->Path != NULL && item->Path[0] != 0;
    TRACE_I("path=" << path);
    EnableWindow(GetDlgItem(HWindow, IDC_FINDLOG_FOCUS), path);
    EnableWindow(GetDlgItem(HWindow, IDC_FINDLOG_IGNORE), path && (item->Flags & FLI_IGNORE) != 0);
}

INT_PTR
CFindLogDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CFindLogDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    if (uMsg == WM_DESTROY && NamedDialogActions) { NamedDialogActions->Close(); NamedDialogActions.reset(); }
    if (uMsg == WM_COMMAND && NamedDialogActions && NamedDialogForward != LOWORD(wParam) && NamedDialogActions->Route(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_INITDIALOG:
        HListView = GetDlgItem(HWindow, IDC_FINDLOG_LIST);
        if (!sally::commands::InitializeFindDialogActions(HWindow, L"core.find.messages", NamedDialogActions, NamedDialogForward, [this] {
            sally::plugin_actions::ActionState::Fields fields;
            for (int i = 0; i < Log->GetCount(); ++i)
            {
                const auto item = Log->Get(i);
                fields.push_back({static_cast<unsigned>(0x10000 + i), item->Flags,
                    std::wstring(item->Text ? item->Text : L"") + L"\n" + (item->Path ? item->Path : L"")});
            }
            return fields;
        })) EndDialog(HWindow, IDCANCEL);
        break;
    case WM_COMMAND:
    {
        switch (LOWORD(wParam))
        {
        case IDC_FINDLOG_FOCUS:
        {
            OnFocusFile();
            return 0;
        }

        case IDC_FINDLOG_IGNORE:
        {
            OnIgnore();
            return 0;
        }
        }
        break;
    }

    case WM_NOTIFY:
    {
        if (wParam == IDC_FINDLOG_LIST)
        {
            switch (((LPNMHDR)lParam)->code)
            {
            case LVN_ITEMCHANGED:
            {
                EnableControls();
                return 0;
            }
            }
        }
        break;
    }
    }

    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}
