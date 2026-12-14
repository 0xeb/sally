// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// Panel tabs. A panel shows its active tab; the other tabs are saved states. Switching
// saves the panel into the outgoing tab (location, view, sort, filter, focus, top index,
// selection, its Back/Forward history) and loads the incoming tab through the normal path change
// (CPathHistoryItem::Execute), so plugins only ever see an ordinary path change. A plugin file
// system left by a tab is parked by its plugin (detached) and reattached when the tab returns.

#include "precomp.h"
#include "common/commands/ViewerEnumerationSources.h"
#include "common/unicode/PanelPathPolicy.h"
#include "command_actions_native.h"

#include "cfgdlg.h"
#include "mainwnd.h"
#include "plugins.h"
#include "fileswnd.h"
#include "filesbox.h"
#include "stswnd.h"
#include "tabwnd.h"
#include "panel_item_commands.h"
#include "dialogs.h"
#include "ui/IPrompter.h"
#include "darkmode.h"
#include <algorithm>

using namespace sally::tabs;

namespace
{

BOOL SameLocation(const TabRecord& a, const TabRecord& b)
{
    if (a.Kind != b.Kind)
        return FALSE;
    if (a.Kind == LocationKind::PluginFS)
        return a.Primary == b.Primary && a.Secondary == b.Secondary;
    if (StrICmpW(a.Primary.c_str(), b.Primary.c_str()) != 0)
        return FALSE;
    // paths inside an archive are case-sensitive, as in CPathHistoryItem::IsTheSamePath
    return a.Kind == LocationKind::Archive ? a.Secondary == b.Secondary
                                           : StrICmpW(a.Secondary.c_str(), b.Secondary.c_str()) == 0;
}

BOOL SameSettings(const TabRecord& a, const TabRecord& b)
{
    return a.ViewTemplate == b.ViewTemplate && a.SortType == b.SortType && a.ReverseSort == b.ReverseSort &&
           a.FilterEnabled == b.FilterEnabled && a.Filter == b.Filter && a.ShowFolders == b.ShowFolders;
}

// Tab Color: a Light/Dark mode switch and nine owner-drawn color buttons (Default first). One click
// on a color applies it to the mode shown and closes the dialog; Escape or Cancel changes nothing.
class CTabColorDialog : public CCommonDialog
{
public:
    CTabColorDialog(HWND parent, const TabRecord& tab)
        : CCommonDialog(HLanguage, IDD_TAB_COLOR, IDD_TAB_COLOR, parent), Dark(DarkMode_ShouldUseDark() != FALSE), Tab(tab)
    {
    }

    bool Dark;                           // the mode the chosen color is for
    bool Picked = false;                 // a color was chosen (Escape and Cancel choose none)
    TabColor Chosen = TabColor::Default; // valid when Picked

protected:
    TabRecord Tab;

    INT_PTR DialogProc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        switch (message)
        {
        case WM_INITDIALOG:
        {
            CCommonDialog::DialogProc(message, wParam, lParam);
            std::wstring caption(static_cast<size_t>(GetWindowTextLengthW(HWindow)) + 1, L'\0');
            caption.resize(static_cast<size_t>(GetWindowTextW(HWindow, caption.data(), static_cast<int>(caption.size()))));
            SetWindowTextW(HWindow, (caption + L" \x2013 " + DisplayTitle(Tab, LoadStrW(IDS_TREE_FILES))).c_str());
            CheckRadioButton(HWindow, IDC_TAB_COLOR_LIGHT, IDC_TAB_COLOR_DARK, Dark ? IDC_TAB_COLOR_DARK : IDC_TAB_COLOR_LIGHT);
            SetFocus(GetDlgItem(HWindow, IDC_TAB_COLOR_FIRST + static_cast<int>(Tab.ColorFor(Dark))));
            return FALSE; // focus set above
        }

        case WM_COMMAND:
        {
            const int id = LOWORD(wParam);
            if ((id == IDC_TAB_COLOR_LIGHT || id == IDC_TAB_COLOR_DARK) && HIWORD(wParam) == BN_CLICKED)
            {
                Dark = id == IDC_TAB_COLOR_DARK;
                for (int button = IDC_TAB_COLOR_FIRST; button <= IDC_TAB_COLOR_LAST; button++)
                    InvalidateRect(GetDlgItem(HWindow, button), NULL, FALSE);
                return TRUE;
            }
            if (HIWORD(wParam) == BN_CLICKED && (id == IDOK || (id >= IDC_TAB_COLOR_FIRST && id <= IDC_TAB_COLOR_LAST)))
            {
                // Enter picks the focused color; on the mode switch it does nothing
                if (ColorFromDialogCommand(id, GetDlgCtrlID(GetFocus()), IDC_TAB_COLOR_FIRST, IDOK, Chosen))
                {
                    Picked = true;
                    EndDialog(HWindow, IDOK);
                }
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM:
        {
            const DRAWITEMSTRUCT* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item->CtlID < IDC_TAB_COLOR_FIRST || item->CtlID > IDC_TAB_COLOR_LAST)
                break;
            DrawSwatch(*item, static_cast<TabColor>(item->CtlID - IDC_TAB_COLOR_FIRST));
            SetWindowLongPtrW(HWindow, DWLP_MSGRESULT, TRUE);
            return TRUE;
        }
        }
        return CCommonDialog::DialogProc(message, wParam, lParam);
    }

    // A chip in the color's tint for the mode shown, its name below, and a frame in its line shade
    // around the tab's current choice for that mode.
    void DrawSwatch(const DRAWITEMSTRUCT& item, TabColor color)
    {
        HDC dc = item.hDC;
        RECT r = item.rcItem;
        DarkModeColors colors{};
        const bool darkUi = DarkMode_ShouldUseDark() && DarkMode_GetColors(&colors);
        const COLORREF background = darkUi ? colors.DialogBackground : GetSysColor(COLOR_BTNFACE);
        const COLORREF text = darkUi ? colors.DialogText : GetSysColor(COLOR_BTNTEXT);
        HBRUSH brush = CreateSolidBrush(background);
        FillRect(dc, &r, brush);
        DeleteObject(brush);

        TabColorShades shades{};
        const bool colored = ShadesFor(color, Dark, shades);
        TEXTMETRICW metrics{};
        const int textHeight = (GetTextMetricsW(dc, &metrics) ? metrics.tmHeight : 13) + 2; // the dialog's font
        RECT chip = {r.left + 4, r.top + 4, r.right - 4, r.bottom - textHeight - 4};
        if (chip.bottom > chip.top)
        {
            HBRUSH fill = CreateSolidBrush(colored ? shades.Tint : (Dark ? RGB(30, 30, 31) : GetSysColor(COLOR_WINDOW)));
            FillRect(dc, &chip, fill);
            DeleteObject(fill);
            HBRUSH edge = CreateSolidBrush(RGB(128, 128, 128));
            FrameRect(dc, &chip, edge);
            DeleteObject(edge);
        }

        std::wstring name(static_cast<size_t>(GetWindowTextLengthW(item.hwndItem)) + 1, L'\0');
        name.resize(static_cast<size_t>(GetWindowTextW(item.hwndItem, name.data(), static_cast<int>(name.size()))));
        RECT label = {r.left + 2, r.bottom - textHeight - 3, r.right - 2, r.bottom - 2};
        const int oldMode = SetBkMode(dc, TRANSPARENT);
        const COLORREF oldText = SetTextColor(dc, (item.itemState & ODS_DISABLED) ? GetSysColor(COLOR_GRAYTEXT) : text);
        DrawTextW(dc, name.c_str(), static_cast<int>(name.size()), &label, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        SetTextColor(dc, oldText);
        SetBkMode(dc, oldMode);

        if (Tab.ColorFor(Dark) == color)
        {
            HBRUSH mark = CreateSolidBrush(colored ? shades.Line : text);
            RECT frame = r;
            FrameRect(dc, &frame, mark);
            InflateRect(&frame, -1, -1);
            FrameRect(dc, &frame, mark);
            DeleteObject(mark);
        }
        if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT))
        {
            RECT focus = r;
            InflateRect(&focus, -2, -2);
            DrawFocusRect(dc, &focus);
        }
    }
};

CPluginFSInterfaceEncapsulation* FindDetached(CPluginFSInterfaceAbstract* fs)
{
    if (fs == NULL || MainWindow == NULL || MainWindow->DetachedFSList == NULL)
        return NULL;
    CDetachedFSList* list = MainWindow->DetachedFSList;
    for (int i = 0; i < list->Count; i++)
    {
        if (list->At(i)->Contains(fs))
            return list->At(i);
    }
    return NULL;
}

// Closes a parked (detached) plugin file system and removes it from the detached list, as
// CMainWindow::CanUnloadPlugin does. Returns FALSE when the user chose to keep it.
BOOL CloseParkedFS(HWND parent, CPluginFSInterfaceAbstract* fs)
{
    if (fs == NULL || MainWindow == NULL || MainWindow->DetachedFSList == NULL)
        return TRUE;
    CDetachedFSList* list = MainWindow->DetachedFSList;
    for (int i = 0; i < list->Count; i++)
    {
        if (!list->At(i)->Contains(fs))
            continue;
        if (!MainWindow->CloseDetachedFS(parent, list->At(i)))
            return FALSE;
        list->Delete(i);
        if (!list->IsGood())
            list->ResetState();
        return TRUE;
    }
    return TRUE; // no longer parked
}

} // namespace

void CFilesWindow::AcceptPreparedLocation(PanelLocation location) noexcept
{
    const auto bound = BindingTabId ? Tabs.IndexOf(BindingTabId) : Tabs.Active();
    if (bound == PanelTabSet::npos) return;
    auto& record = Tabs.At(bound);
    const bool moved = record.Kind != location.Kind || record.Primary != location.Primary || record.Secondary != location.Secondary;
    record.Kind = location.Kind; record.Primary = std::move(location.Primary); record.Secondary = std::move(location.Secondary);
    record.ViewTemplate = GetViewTemplateIndex(); record.ShowFolders = ShowFoldersInPanel != FALSE; record.Dormant = false;
    if (moved) { record.FocusedName.clear(); record.SelectedNames.clear(); record.TopIndex = 0; }
}

void CFilesWindow::CaptureActiveTab(BOOL queryProvider)
{
    CALL_STACK_MESSAGE1("CFilesWindow::CaptureActiveTab()");
    if (TabsClosingSnapshot || !TabListingAvailable) return;
    Tabs.SeedOrdinaryRecency();
    TabRecord& record = Tabs.ActiveTab();
    if (record.Role == TabRole::OwnedFiles && MainWindow && MainWindow->FolderTrees &&
        !MainWindow->FolderTrees->HasListing(this)) return;
    if (record.Role == TabRole::Tree && MainWindow && MainWindow->FolderTrees)
    {
        MainWindow->FolderTrees->Capture(this);
        record.Dormant = false;
        return;
    }
    if (Is(ptZIPArchive))
    {
        record.Kind = LocationKind::Archive;
        record.Primary = GetZIPArchive();
        record.Secondary = GetZIPPath();
    }
    else if (Is(ptPluginFS))
    {
        record.Kind = LocationKind::PluginFS;
        record.Primary = GetPluginFS()->GetPluginFSName();
        std::wstring userPart;
        if (queryProvider)
        {
            if (GetPluginFS()->NotEmpty() && GetPluginFS()->GetCurrentPathW(userPart)) record.Secondary = std::move(userPart);
            else record.Secondary.clear();
        }
    }
    else
    {
        record.Kind = LocationKind::Disk;
        record.Primary = GetPathW();
        record.Secondary.clear();
    }
    record.ObserveFilesSettings(ShowFoldersInPanel != FALSE, GetViewTemplateIndex(), static_cast<int>(SortType),
                               ReverseSort != FALSE, FilterEnabled != FALSE, Filter.GetMasksString());
    record.ShowFolders = ShowFoldersInPanel != FALSE;
    record.ViewTemplate = GetViewTemplateIndex();
    record.SortType = (int)SortType;
    record.ReverseSort = ReverseSort != FALSE;
    record.FilterEnabled = FilterEnabled != FALSE;
    record.Filter = Filter.GetMasksString();
    record.FocusedName.clear();
    record.TopIndex = 0;
    if (ListBox != NULL && ListBox->HWindow != NULL && Dirs != NULL && Files != NULL)
    {
        const int index = GetCaretIndex();
        if (index >= 0 && index < Dirs->Count + Files->Count)
            record.FocusedName = index < Dirs->Count ? Dirs->At(index).Name : Files->At(index - Dirs->Count).Name;
        record.TopIndex = ListBox->GetTopIndex();
    }
    record.Dormant = false;
    if (record.Role == TabRole::OwnedFiles && MainWindow && MainWindow->FolderTrees) MainWindow->FolderTrees->Capture(this);
}

BOOL CFilesWindow::SwitchToTab(std::size_t index, BOOL coordinated, BOOL force)
{
    CALL_STACK_MESSAGE2("CFilesWindow::SwitchToTab(%d)", (int)index);
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->DragProtected()) return FALSE;
    if (!coordinated && MainWindow && MainWindow->FolderTrees)
        return MainWindow->FolderTrees->Switch(this, index);
    if (index >= Tabs.Count() || (!force && index == Tabs.Active()) || SwitchingTab)
        return FALSE;
    ++ActionGeneration;
    const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
    SwitchingTab = TRUE;
    struct ResetSwitching { BOOL& Value; std::uint32_t& Binding; std::uint32_t Before; ~ResetSwitching() { Value = FALSE; Binding = Before; } } resetSwitching{SwitchingTab, BindingTabId, BindingTabId};
    const TabRecord incoming = Tabs.At(index);
    BindingTabId = incoming.Id;
    CancelUI(); // quick search and quick rename belong to the tab being left
    RefreshPathHistoryData(); // A's history keeps its focus and top index

    // the outgoing tab A: the panel's state, its selection and history
    CaptureActiveTab();
    const TabRecord outgoing = Tabs.ActiveTab();
    CPanelTabRuntime& out = TabRuntime[outgoing.Id];
    out.SelectedDirs.clear();
    out.SelectedFiles.clear();
    for (int i = 0; i < Dirs->Count; i++)
        if (Dirs->At(i).Selected && wcscmp(Dirs->At(i).Name, L"..") != 0)
            out.SelectedDirs.push_back(Dirs->At(i).Name);
    for (int i = 0; i < Files->Count; i++)
        if (Files->At(i).Selected)
            out.SelectedFiles.push_back(Files->At(i).Name);
    out.ParkedFS = Is(ptPluginFS) ? GetPluginFS()->GetInterface() : NULL;
    out.History = PathHistory;

    // the incoming tab B
    CPanelTabRuntime& in = TabRuntime[incoming.Id];
    if (in.History == NULL)
        in.History = new CPathHistory();
    PathHistory = in.History;
    in.History = NULL; // the active tab's history is PathHistory

    // Leaving a folder by switching tabs is not "working" in it: no Alt+F12 entry (D6).
    const BOOL userWorked = UserWorkedOnThisPath;
    UserWorkedOnThisPath = FALSE;

    BOOL ok = TRUE;
    if (MainWindow && MainWindow->FolderTrees &&
        (incoming.Role != TabRole::Browser || incoming.PairKey || MainWindow->FolderTrees->OpeningOrdinary()))
    {
        ApplyTabSettings(incoming, FALSE);
        ok = MainWindow->FolderTrees->EnterBackend(this, incoming);
    }
    else if (outgoing.Role == TabRole::Browser && SameLocation(outgoing, incoming))
    {
        // A duplicate or a new tab at the same folder: only its settings and selection differ.
        if (!SameSettings(outgoing, incoming))
            ApplyTabSettings(incoming, TRUE);
    }
    else
    {
        ApplyTabSettings(incoming, FALSE); // the path change lists and sorts with them
        CPathHistoryItem item((int)incoming.Kind, incoming.Primary.c_str(), incoming.Secondary.c_str(), NULL,
                              in.ParkedFS);
        item.ChangeData(incoming.TopIndex, incoming.FocusedName.empty() ? NULL : incoming.FocusedName.c_str());
        ok = item.Execute(this);
    }

    if (!ok)
    {
        // The panel could not leave A (for example the user cancelled repacking an edited
        // archive): A stays active with its own history and settings.
        in.History = PathHistory;
        PathHistory = out.History;
        out.History = NULL;
        UserWorkedOnThisPath = userWorked;
        ApplyTabSettings(outgoing, TRUE);
        SwitchingTab = FALSE;
        RepaintTabStrip();
        RunPendingTabCommand();
        return FALSE;
    }

    // A's file system is still remembered only if its plugin parked it (detached).
    if (out.ParkedFS != NULL && FindDetached(out.ParkedFS) == NULL)
        out.ParkedFS = NULL;
    in.ParkedFS = NULL; // B's file system, if any, is in the panel now
    if (Is(ptPluginFS))
    {
        // Execute may have reattached a file system another tab had parked (same server): it now
        // belongs to this tab only, so closing that other tab must not close it.
        CPluginFSInterfaceAbstract* current = GetPluginFS()->GetInterface();
        for (auto& entry : TabRuntime)
            if (entry.second.ParkedFS == current)
                entry.second.ParkedFS = NULL;
    }
    Tabs.Activate(index);

    // B's selection comes back where B is (not after a vanished folder was shortened to its parent).
    if (incoming.Role == TabRole::Browser) CaptureActiveTab();
    if (incoming.Role == TabRole::Browser && SameLocation(Tabs.ActiveTab(), incoming))
    {
        CNames names;
        names.SetCaseSensitive(IsCaseSensitive());
        for (const std::wstring& name : in.SelectedDirs)
            names.Add(TRUE, name.c_str());
        for (const std::wstring& name : in.SelectedFiles)
            names.Add(FALSE, name.c_str());
        names.Sort();
        const int count = Dirs->Count + Files->Count;
        BOOL changed = FALSE;
        for (int i = 0; i < count; i++)
        {
            const BOOL isDir = i < Dirs->Count;
            CFileData* file = isDir ? &Dirs->At(i) : &Files->At(i - Dirs->Count);
            const BOOL want = names.GetCount() > 0 && names.Contains(isDir, file->Name);
            if ((file->Selected != 0) != (want != 0))
            {
                SetSel(want, file);
                changed = TRUE;
            }
        }
        if (changed)
        {
            RepaintListBox(DRAWFLAG_DIRTY_ONLY | DRAWFLAG_SKIP_VISTEST);
            PostMessage(HWindow, WM_USER_SELCHANGED, 0, 0);
        }
    }
    in.SelectedDirs.clear();
    in.SelectedFiles.clear();

    if (!coordinated) Tabs.RecordCommittedActivation();
    SwitchingTab = FALSE;
    UpdateTabStrip();
    IdleRefreshStates = TRUE; // menus and toolbars follow the new location
    RunPendingTabCommand();
    return TRUE;
}

void CFilesWindow::ApplyTabSettings(const TabRecord& record, BOOL refresh)
{
    ShowFoldersInPanel = record.ShowFolders;
    CALL_STACK_MESSAGE2("CFilesWindow::ApplyTabSettings(%d)", refresh);
    // No refresh from SelectViewTemplate: a listing always follows, either the path change
    // (refresh == FALSE) or the refresh posted below (the last argument says just that).
    if (record.ViewTemplate != GetViewTemplateIndex())
        SelectViewTemplate(record.ViewTemplate, FALSE, FALSE, VALID_DATA_ALL, FALSE, TRUE);
    SortType = (CSortType)record.SortType;
    ReverseSort = record.ReverseSort ? TRUE : FALSE;
    FilterEnabled = record.FilterEnabled ? TRUE : FALSE;
    Filter.SetMasksString(record.Filter.empty() ? L"*.*" : record.Filter.c_str());
    int errorPos;
    if (!Filter.PrepareMasks(errorPos))
    {
        Filter.SetMasksString(L"*.*");
        Filter.PrepareMasks(errorPos);
    }
    UpdateFilterSymbol();
    if (refresh)
    {
        HANDLES(EnterCriticalSection(&TimeCounterSection));
        int t1 = MyTimeCounter++;
        HANDLES(LeaveCriticalSection(&TimeCounterSection));
        PostMessage(HWindow, WM_USER_REFRESH_DIR, 0, t1); // re-list with the view, sort and filter
    }
}

void CFilesWindow::NewTab(BOOL duplicate)
{
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->DragProtected()) return;
    CALL_STACK_MESSAGE2("CFilesWindow::NewTab(%d)", duplicate);
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->HasErrorView(this)) return;
    if (SwitchingTab)
        return; // a dialog of the path change pumped this message
    if (MainWindow && MainWindow->FolderTrees)
    {
        if (MainWindow->FolderTrees->Busy()) return;
    }
    if (Tabs.IsFull())
    {
        gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE),
                            FormatStrW(LoadStrW(IDS_TAB_LIMIT), (int)PanelTabSet::kMaxTabs).c_str());
        return;
    }
    CaptureActiveTab();
    TabRecord record = Tabs.ActiveTab();
    if (!duplicate) record.Title.clear(); // duplicates preserve explicit titles
    if (!duplicate)
        ClearColors(record); // a new tab starts uncolored; a duplicate keeps both colors
    const std::size_t at = Tabs.InsertAfterActive(record, Configuration.TabsOpenAtEnd != 0);
    if (at == PanelTabSet::npos)
        return;
    if (duplicate)
    {
        Tabs.At(at).Role = record.Role; Tabs.At(at).ExpandedFolders = record.ExpandedFolders;
        Tabs.At(at).TreeTopFolder = record.TreeTopFolder;
    }
    else Tabs.At(at).ShowFolders = true;
    ++ActionGeneration;
    const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
    CPanelTabRuntime& runtime = TabRuntime[Tabs.At(at).Id];
    runtime.History = new CPathHistory();
    if (duplicate)
    {
        runtime.History->CopyFrom(*PathHistory);
        for (int i = 0; i < Dirs->Count; i++)
            if (Dirs->At(i).Selected && wcscmp(Dirs->At(i).Name, L"..") != 0)
                runtime.SelectedDirs.push_back(Dirs->At(i).Name);
        for (int i = 0; i < Files->Count; i++)
            if (Files->At(i).Selected)
                runtime.SelectedFiles.push_back(Files->At(i).Name);
    }
    else
    {
        // a new tab starts its history at its folder
        runtime.History->AddPath((int)record.Kind, record.Primary.c_str(), record.Secondary.c_str(),
                                 Is(ptPluginFS) ? GetPluginFS()->GetInterface() : NULL,
                                 Is(ptPluginFS) ? GetPluginFS() : NULL);
    }
    if (!SwitchToTab(at))
        UpdateTabStrip();
}

void CFilesWindow::OpenPathInNewTab(const wchar_t* path)
{
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->DragProtected()) return;
    CALL_STACK_MESSAGE2("CFilesWindow::OpenPathInNewTab(%ls)", path);
    if (path == NULL || *path == 0 || SwitchingTab)
        return;
    if (Tabs.IsFull())
    {
        gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE),
                            FormatStrW(LoadStrW(IDS_TAB_LIMIT), (int)PanelTabSet::kMaxTabs).c_str());
        return;
    }
    CaptureActiveTab();
    TabRecord record = Tabs.ActiveTab(); // the new tab keeps this tab's view, sort and filter
    record.Kind = LocationKind::Disk;
    record.Primary = path;
    record.Secondary.clear();
    record.FocusedName.clear();
    record.TopIndex = 0;
    record.Title.clear();
    ClearColors(record);
    const std::size_t at = Tabs.InsertAfterActive(record, Configuration.TabsOpenAtEnd != 0);
    if (at == PanelTabSet::npos)
        return;
    ++ActionGeneration;
    const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
    const std::uint32_t id = Tabs.At(at).Id;
    TabRuntime[id].History = new CPathHistory();
    if (!SwitchToTab(at))
    {
        // the folder could not be opened from here: drop the tab again, not onto the reopen stack
        auto runtime = TabRuntime.find(id);
        if (runtime != TabRuntime.end())
        {
            delete runtime->second.History;
            TabRuntime.erase(runtime);
        }
        Tabs.Discard(Tabs.IndexOf(id));
        UpdateTabStrip();
    }
}

void CFilesWindow::CloseTab(std::size_t index)
{
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->DragProtected()) return;
    CALL_STACK_MESSAGE2("CFilesWindow::CloseTab(%d)", (int)index);
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->Close(this, index)) return;
    if (index >= Tabs.Count() || Tabs.Count() <= 1 || Tabs.At(index).Locked || SwitchingTab ||
        std::count_if(Tabs.Records().begin(), Tabs.Records().end(), [](const auto& tab) { return tab.Role != TabRole::OwnedFiles; }) <= 1)
        return;
    const std::uint32_t id = Tabs.At(index).Id;
    if (index == Tabs.Active())
    {
        const std::size_t neighbour = index + 1 < Tabs.Count() ? index + 1 : index - 1;
        if (!SwitchToTab(neighbour))
            return; // the panel could not leave the tab: it stays open
        index = Tabs.IndexOf(id);
    }
    auto runtime = TabRuntime.find(id);
    if (runtime != TabRuntime.end())
    {
        // Close the tab's parked file system first; the plugin may ask, as when closing it from
        // Alt+F1. If the user keeps it, the tab stays open with it.
        if (FindDetached(runtime->second.ParkedFS) != NULL &&
            !CloseParkedFS(HWindow, runtime->second.ParkedFS))
        {
            UpdateTabStrip();
            return;
        }
        runtime = TabRuntime.find(id); // closing the file system cleared it from every tab
        if (runtime != TabRuntime.end())
        {
            if (runtime->second.History != NULL)
                delete runtime->second.History;
            TabRuntime.erase(runtime);
        }
    }
    index = Tabs.IndexOf(id);
    if (Tabs.Close(index) == PanelTabSet::CloseResult::Closed)
    {
        ++ActionGeneration; // a dormant tab can close without switching the active tab
        const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
    }
    UpdateTabStrip();
}

void CFilesWindow::RenameTab(std::size_t index)
{
    CALL_STACK_MESSAGE2("CFilesWindow::RenameTab(%d)", (int)index);
    if (index >= Tabs.Count() || SwitchingTab)
        return;
    if (index == Tabs.Active())
        CaptureActiveTab();
    const std::uint32_t id = Tabs.At(index).Id; // the dialog pumps messages: find the tab again after it
    TabRecord automatic = Tabs.At(index);
    automatic.Title.clear();
    const std::wstring locationName = DisplayTitle(automatic, LoadStrW(IDS_TREE_FILES));
    std::wstring name = Tabs.At(index).Title.empty() ? locationName : Tabs.At(index).Title;
    const std::wstring title = LoadStrOwned(IDS_TAB_RENAME_TITLE);
    CTruncatedString subject;
    subject.SetW(LoadStrOwned(IDS_TAB_RENAME_PROMPT).c_str(), NULL);
    CCopyMoveDialog dlg(HWindow, name, title.c_str(), &subject, CM_TAB_RENAME, NULL, 0, FALSE);
    if (dlg.Execute() != IDOK)
        return;
    index = Tabs.IndexOf(id);
    if (index == PanelTabSet::npos)
        return;
    ++ActionGeneration;
    const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
    Tabs.Rename(index, name);
    // the location's own name is no name of its own: the tab keeps following its folder
    if (Tabs.At(index).Title == locationName)
        Tabs.Rename(index, std::wstring());
    UpdateTabStrip();
}

void CFilesWindow::ColorTab(std::size_t index)
{
    CALL_STACK_MESSAGE2("CFilesWindow::ColorTab(%d)", (int)index);
    if (index >= Tabs.Count() || SwitchingTab)
        return;
    if (index == Tabs.Active())
        CaptureActiveTab();
    const std::uint32_t id = Tabs.At(index).Id; // the dialog pumps messages: find the tab again after it
    CTabColorDialog dlg(HWindow, Tabs.At(index));
    if (dlg.Execute() != IDOK || !dlg.Picked)
        return;
    index = Tabs.IndexOf(id);
    if (index == PanelTabSet::npos)
        return;
    Tabs.SetColor(index, dlg.Dark, dlg.Chosen);
    RepaintTabStrip();
}

void CFilesWindow::ToggleTabLock(std::size_t index)
{
    if (index >= Tabs.Count() || SwitchingTab)
        return;
    ++ActionGeneration;
    const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
    Tabs.SetLocked(index, !Tabs.At(index).Locked);
    RepaintTabStrip();
}

void CFilesWindow::MoveTab(std::size_t from, std::size_t to)
{
    if (!SwitchingTab && Tabs.Move(from, to))
    {
        ++ActionGeneration;
        const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
        UpdateTabStrip();
    }
}

void CFilesWindow::MoveTabToGap(std::size_t from, std::size_t gap)
{
    if (!SwitchingTab && Tabs.MoveToGap(from, gap) != PanelTabSet::npos)
    {
        ++ActionGeneration;
        const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
        UpdateTabStrip();
    }
}

BOOL CFilesWindow::IsFSParkedByTab(CPluginFSInterfaceAbstract* fs)
{
    if (fs == NULL)
        return FALSE;
    for (const auto& entry : TabRuntime)
        if (entry.second.ParkedFS == fs)
            return TRUE;
    return FALSE;
}

void CFilesWindow::RunPendingTabCommand()
{
    const int command = PendingTabCommand;
    PendingTabCommand = 0;
    // This is the tab controller's continuation after its expected transition,
    // bound to this panel's lifetime. Capture the completed state and reject a
    // changed active panel instead of replaying a naked main-window WM_COMMAND.
    if (command != 0 && MainWindow != NULL && MainWindow->HWindow != NULL && MainWindow->GetActivePanel() == this)
        sally::commands::PostMainActionCommand(MainWindow->HWindow, command);
}

void CFilesWindow::TabCommand(int command)
{
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->DragProtected()) return;
    CALL_STACK_MESSAGE2("CFilesWindow::TabCommand(%d)", command);
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->HasErrorView(this) &&
        RequiresReadableListing(command)) return;
    ++ActionGeneration;
    const auto viewerSourceMutation = sally::commands::ViewerSources().Begin(reinterpret_cast<std::uintptr_t>(HWindow));
    if (SwitchingTab)
    {
        // a key pressed while the panel is still leaving a tab (a slow archive or network folder):
        // the latest one runs when the switch ends
        PendingTabCommand = command;
        return;
    }
    switch (command)
    {
    case CM_TAB_SYNCHRONIZE:
        if (TabStrip) TabStrip->OpenSynchronizationMenu();
        break;
    case CM_TAB_SYNC_MARKER:
        if (TabStrip) TabStrip->OpenSynchronizationMenu(true);
        break;
    case CM_TAB_SYNC_STOP:
        MainWindow->GetFolderTrees().StopSynchronization(this, Tabs.ActiveTab().Id);
        break;
    case CM_TAB_SYNC_RETURN:
        MainWindow->GetFolderTrees().ReturnFromError(this, Tabs.ActiveTab().Id);
        break;
    case CM_TAB_SYNC_RETRY:
        MainWindow->GetFolderTrees().RetrySynchronization(this, Tabs.ActiveTab().Id);
        break;
    case CM_TAB_SHOWFOLDERS:
        if (Tabs.ActiveTab().Role == TabRole::Browser && !Is(ptZIPArchive))
        {
            Tabs.ActiveTab().AdoptTreeCompanion();
            ShowFoldersInPanel = !ShowFoldersInPanel; Tabs.ActiveTab().ShowFolders = ShowFoldersInPanel != FALSE;
            RefreshDirectory(); RepaintTabStrip();
        }
        break;
    case CM_TAB_TREE:
        MainWindow->GetFolderTrees().Toggle(this, Tabs.Active());
        break;

    case CM_TAB_PARTNER:
        if (MainWindow->FolderTrees) MainWindow->FolderTrees->ShowPartner(this, Tabs.ActiveTab().Id);
        break;

    case CM_TAB_NEW:
        NewTab(FALSE);
        break;

    case CM_TAB_DUPLICATE:
        NewTab(TRUE);
        break;

    case CM_TAB_CLOSE:
        CloseTab(Tabs.Active());
        break;

    case CM_TAB_CLOSEOTHERS:
    {
        const std::uint32_t keep = Tabs.ActiveTab().Id;
        std::vector<std::uint32_t> ids;
        for (const auto& tab : Tabs.Records()) if (tab.Id != keep && tab.Role != TabRole::OwnedFiles) ids.push_back(tab.Id);
        for (const auto id : ids)
        {
            const auto at = Tabs.IndexOf(id);
            if (at != PanelTabSet::npos) CloseTab(at);
        }
        break;
    }

    case CM_TAB_REOPEN:
    {
        if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->Reopen(this)) break;
        const std::size_t at = Tabs.ReopenClosed();
        if (at != PanelTabSet::npos)
        {
            CPanelTabRuntime& runtime = TabRuntime[Tabs.At(at).Id];
            if (runtime.History == NULL)
                runtime.History = new CPathHistory();
            if (!SwitchToTab(at))
                UpdateTabStrip();
        }
        break;
    }

    case CM_TAB_NEXT:
        if (Tabs.Count() > 1)
            SwitchToTab(Tabs.NextIndex());
        break;

    case CM_TAB_RENAME:
        RenameTab(Tabs.Active());
        break;

    case CM_TAB_LOCK:
        ToggleTabLock(Tabs.Active());
        break;

    case CM_TAB_COLOR:
        ColorTab(Tabs.Active());
        break;

    case CM_TAB_MOVELEFT:
        if (Tabs.Active() > 0)
            MoveTab(Tabs.Active(), Tabs.Active() - 1);
        break;

    case CM_TAB_MOVERIGHT:
        if (Tabs.Active() + 1 < Tabs.Count())
            MoveTab(Tabs.Active(), Tabs.Active() + 1);
        break;

    case CM_TAB_PREV:
        if (Tabs.Count() > 1)
            SwitchToTab(Tabs.PrevIndex());
        break;

    case CM_TAB_OPENFOCUSED:
    {
        if (!Is(ptDisk))
            break;
        const auto subject = CaptureActionSubject(atCopy, 1);
        if (subject.Empty() || (!subject.Root && !subject.DirectoryCount()) || !ActionSubjectCurrent(subject))
            break;
        const auto path = subject.Tree ? subject.AbsoluteFolder : sally::unicode::BuildPanelChildPathW(subject.Selection.SourcePathW.c_str(), subject.Selection.Items.front().NameW.c_str());
        OpenPathInNewTab(path.c_str());
        break;
    }

    case CM_TAB_TOGGLEBAR:
    {
        Configuration.ShowTabBar = !Configuration.ShowTabBar;
        if (MainWindow != NULL)
        {
            MainWindow->LeftPanel->UpdateTabStrip();
            MainWindow->RightPanel->UpdateTabStrip();
        }
        break;
    }
    }
}

BOOL CFilesWindow::WantsTabStrip()
{
    // A Tree's sort controls and its linked endpoint must remain discoverable
    // even in profiles which auto-hide an ordinary single-tab strip.
    return Configuration.ShowTabBar || Tabs.Count() > 1 ||
           Tabs.ActiveTab().Role == TabRole::Tree || Tabs.ActiveTab().PairKey != 0;
}

int CFilesWindow::GetTabStripHeight()
{
    return TabStrip != NULL && TabStrip->HWindow != NULL ? TabStrip->GetNeededHeight() : 0;
}

void CFilesWindow::RepaintTabStrip()
{
    if (TabStrip != NULL && TabStrip->HWindow != NULL)
        TabStrip->Repaint();
}

void CFilesWindow::UpdateTabStrip()
{
    if (TabStrip != NULL)
        TabStrip->CancelDrag(); // the tabs changed under a drag (a key closed or moved one)
    CALL_STACK_MESSAGE1("CFilesWindow::UpdateTabStrip()");
    if (TabStrip == NULL || HWindow == NULL)
        return;
    const BOOL want = WantsTabStrip();
    const BOOL shown = TabStrip->HWindow != NULL;
    if (want == shown)
    {
        RepaintTabStrip();
        return;
    }
    if (shown)
        TabStrip->DestroyWindow();
    else if (!TabStrip->Create(CTabWindow::WindowClassName(), L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, HWindow,
                               (HMENU)IDC_TABSTRIP, HInstance, TabStrip))
        TRACE_E("Unable to create the tab strip.");
    RECT r;
    GetClientRect(HWindow, &r);
    SendMessage(HWindow, WM_SIZE, SIZE_RESTORED, MAKELONG(r.right - r.left, r.bottom - r.top));
    if (TabStrip->HWindow != NULL)
        ShowWindow(TabStrip->HWindow, SW_SHOWNA);
    InvalidateRect(HWindow, NULL, TRUE);
    if (MainWindow != NULL)
        MainWindow->LayoutWindows(); // the middle toolbar starts below the strips
}

void CFilesWindow::ClearPluginFSFromTabs(CPluginFSInterfaceAbstract* fs)
{
    for (auto& entry : TabRuntime)
    {
        if (entry.second.History != NULL)
            entry.second.History->ClearPluginFSFromHistory(fs);
        if (entry.second.ParkedFS == fs)
            entry.second.ParkedFS = NULL;
    }
}

void CFilesWindow::SetTabsFromConfig(std::vector<TabRecord> records, std::size_t active, BOOL navigateActive)
{
    CALL_STACK_MESSAGE1("CFilesWindow::SetTabsFromConfig()");
    if (!records.empty())
    {
        if (!navigateActive && active < records.size() && (records[active].Role != TabRole::Browser || records[active].PairKey))
        {
            // Startup command-line navigation has already succeeded. Expose it
            // in an ordinary tab without destroying the saved pair endpoint.
            CaptureActiveTab();
            auto requested = Tabs.ActiveTab();
            requested.Title.clear(); requested.Locked = false; ClearColors(requested);
            if (records.size() < PanelTabSet::kMaxTabs)
            {
                records.insert(records.begin() + active + 1, std::move(requested));
                ++active;
            }
            else
            {
                // At capacity only an unlocked ordinary slot may receive a CLI
                // override. Never replace either endpoint of a saved pair.
                const auto reusable = std::find_if(records.begin(), records.end(), [](const TabRecord& record)
                { return record.Role == TabRole::Browser && !record.PairKey && !record.Locked; });
                if (reusable != records.end())
                {
                    active = static_cast<std::size_t>(reusable - records.begin());
                    *reusable = std::move(requested);
                }
                else gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE), FormatStrW(LoadStrW(IDS_TAB_LIMIT), static_cast<int>(PanelTabSet::kMaxTabs)).c_str());
            }
        }
        if (active >= records.size())
        {
            // the saved active tab was unreadable: the panel's location becomes a tab of its own
            if (records.size() >= PanelTabSet::kMaxTabs)
                records.pop_back();
            TabRecord current = records.back();
            current.Title.clear();
            current.Locked = false;
            current.Role = TabRole::Browser; current.PairKey = 0; current.SyncMarker = 0; current.PendingLocation.reset(); current.ShowFolders = true;
            current.ClearCopiedTreeIdentity(); current.BeforeTree.reset();
            current.ExpandedFolders.clear(); current.TreeTopFolder.clear(); current.SelectedNames.clear();
            ClearColors(current); // a tab of its own starts uncolored
            current.Kind = LocationKind::Disk;
            current.Primary.clear();
            current.Secondary.clear();
            current.FocusedName.clear();
            current.TopIndex = 0;
            current.Dormant = false;
            records.push_back(current);
            active = records.size() - 1;
            navigateActive = FALSE; // nothing saved to go back to; CaptureActiveTab fills it in
        }
        const TabRecord savedActive = records[active];
        Tabs.Replace(std::move(records), active);
        const bool ordinary = navigateActive && savedActive.Role == TabRole::Browser && !savedActive.PairKey;
        const bool refreshDisk = ordinary && savedActive.Kind == LocationKind::Disk &&
            ((ShowFoldersInPanel != FALSE) != savedActive.ShowFolders || GetViewTemplateIndex() != savedActive.ViewTemplate ||
             static_cast<int>(SortType) != savedActive.SortType || (ReverseSort != FALSE) != savedActive.ReverseSort ||
             (FilterEnabled != FALSE) != savedActive.FilterEnabled || (savedActive.FilterEnabled &&
              std::wstring(savedActive.Filter.empty() ? L"*.*" : savedActive.Filter.c_str()) != Filter.GetMasksString()));
        // An unlinked Files tab has no later EnterBackend activation to restore
        // its preferences. Install them before archive navigation/capture can
        // overwrite the saved values with the startup panel defaults.
        if (ordinary)
            ApplyTabSettings(savedActive, refreshDisk);
        // The panel is already at its saved disk path (or where the command line put it). An
        // active tab that was inside an archive goes back there.
        if (navigateActive && savedActive.Kind == LocationKind::Archive && Is(ptDisk))
        {
            CPathHistoryItem item((int)savedActive.Kind, savedActive.Primary.c_str(), savedActive.Secondary.c_str(),
                                  NULL, NULL);
            item.ChangeData(savedActive.TopIndex,
                            savedActive.FocusedName.empty() ? NULL : savedActive.FocusedName.c_str());
            SwitchingTab = TRUE; // the active record is captured once the path is set
            item.Execute(this);
            SwitchingTab = FALSE;
        }
        if (savedActive.Role == TabRole::Browser && !savedActive.PairKey) CaptureActiveTab();
        for (std::size_t i = 0; i < Tabs.Count(); i++)
        {
            if (i != Tabs.Active())
                TabRuntime[Tabs.At(i).Id].History = new CPathHistory();
        }
    }
    UpdateTabStrip();
}

std::vector<TabRecord> CFilesWindow::GetTabsForConfig(std::size_t& active)
{
    if (!SwitchingTab && !TabsClosingSnapshot)
        CaptureActiveTab();
    active = Tabs.Active();
    return Tabs.Records();
}

void CFilesWindow::FreeTabRuntime(BOOL closeParkedFS)
{
    for (auto& entry : TabRuntime)
    {
        if (entry.second.History != NULL && entry.second.History != PathHistory)
            delete entry.second.History;
        entry.second.History = NULL;
        if (closeParkedFS && entry.second.ParkedFS != NULL)
        {
            CPluginFSInterfaceAbstract* parked = entry.second.ParkedFS;
            entry.second.ParkedFS = NULL;
            CloseParkedFS(HWindow, parked);
        }
    }
    TabRuntime.clear();
}

CExternalPanelNavigation::CExternalPanelNavigation(CFilesWindow& panel) noexcept
    : Panel(panel), Depth(panel.PathNavigationDepth), Sequence(panel.PathIntentSequence), Incarnation(panel.PathIntentIncarnation),
      Tab(panel.PathIntentTab), External(panel.ExternalNavigationIntent), Reserved(panel.ExternalIntentReserved)
{
    if (panel.SwitchingTab || (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->Busy())) { Valid = false; return; }
    panel.ExternalNavigationIntent = panel.ExternalIntentReserved = TRUE; panel.PathNavigationDepth = 0;
    panel.PathIntentTab = panel.Tabs.ActiveTab().Id; panel.PathIntentIncarnation = panel.Tabs.ActiveTab().Lifetime;
    try { panel.PathIntentSequence = MainWindow && MainWindow->FolderTrees ? MainWindow->FolderTrees->BeginNavigation(&panel) : 0; }
    catch (const std::bad_alloc&) { Valid = false; }
}
CExternalPanelNavigation::~CExternalPanelNavigation()
{
    Panel.PathNavigationDepth = Depth; Panel.PathIntentSequence = Sequence; Panel.PathIntentIncarnation = Incarnation;
    Panel.PathIntentTab = Tab; Panel.ExternalNavigationIntent = External; Panel.ExternalIntentReserved = Reserved;
}
