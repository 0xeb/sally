// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "cfgdlg.h"
#include "menu.h"
#include "mainwnd.h"
#include "plugins.h"
#include "fileswnd.h"
#include "darkmode.h"
#include "tabwnd.h"
#include "foldertree.h"
#include "syncglyph.h"
#include "common/PanelSort.h"
#include "salshlib.h"
#include "common/IFileSystem.h"
#include "command_actions_native.h"

#include <algorithm>

using namespace sally::tabs;

// Tooltip id of the + button; tab tooltips use the tab index plus one (at most kMaxTabs).
static const DWORD kNewTabToolTip = 0xFFFF;

namespace
{

// The directory line's caption colours (stswnd.cpp), so the active tab joins its directory line.
COLORREF TabBackground(BOOL activeTab, BOOL activePanel, BOOL hot)
{
    if (DarkMode_ShouldUseDark())
    {
        if (activeTab)
            return activePanel ? RGB(64, 64, 70) : RGB(46, 46, 50);
        return hot ? RGB(52, 52, 56) : RGB(30, 30, 31);
    }
    if (activeTab)
    {
        if (Configuration.ShowPanelCaption)
            return GetCOLORREF(CurrentColors[activePanel ? ACTIVE_CAPTION_BK : INACTIVE_CAPTION_BK]);
        return GetSysColor(COLOR_WINDOW);
    }
    return hot ? GetSysColor(COLOR_3DHILIGHT) : GetSysColor(COLOR_BTNFACE);
}

COLORREF TabText(BOOL activeTab, BOOL activePanel, BOOL dormant)
{
    if (DarkMode_ShouldUseDark())
    {
        if (dormant)
            return RGB(140, 140, 140);
        return activeTab ? (activePanel ? RGB(235, 235, 235) : RGB(190, 190, 190)) : RGB(200, 200, 200);
    }
    if (dormant)
        return GetSysColor(COLOR_GRAYTEXT);
    if (activeTab && Configuration.ShowPanelCaption)
        return GetCOLORREF(CurrentColors[activePanel ? ACTIVE_CAPTION_FG : INACTIVE_CAPTION_FG]);
    return GetSysColor(COLOR_BTNTEXT);
}

// Tab colors give way to the system's colors in high-contrast mode.
BOOL HighContrastOn()
{
    HIGHCONTRASTW contrast = {sizeof(contrast)};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

// 'amount' (0-255) of 'over' laid on 'base'.
COLORREF Blend(COLORREF base, COLORREF over, int amount)
{
    auto mix = [amount](int a, int b) { return (a * (255 - amount) + b * amount) / 255; };
    return RGB(mix(GetRValue(base), GetRValue(over)), mix(GetGValue(base), GetGValue(over)), mix(GetBValue(base), GetBValue(over)));
}

void FillSolid(HDC dc, const RECT& r, COLORREF color)
{
    COLORREF old = SetBkColor(dc, color);
    ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL);
    SetBkColor(dc, old);
}

void DrawCross(HDC dc, const RECT& r, COLORREF color)
{
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ old = SelectObject(dc, pen);
    const int inset = (r.right - r.left) / 4;
    MoveToEx(dc, r.left + inset, r.top + inset, NULL);
    LineTo(dc, r.right - inset, r.bottom - inset);
    MoveToEx(dc, r.right - inset - 1, r.top + inset, NULL);
    LineTo(dc, r.left + inset - 1, r.bottom - inset);
    SelectObject(dc, old);
    DeleteObject(pen);
}

// A small padlock where a locked tab would show its close cross.
void DrawLock(HDC dc, const RECT& r, COLORREF color)
{
    const int w = r.right - r.left;
    const int h = r.bottom - r.top;
    RECT body = {r.left + w / 6, r.top + h / 2 - 1, r.right - w / 6, r.bottom - 1};
    FillSolid(dc, body, color);
    HPEN pen = CreatePen(PS_SOLID, (std::max)(1, w / 8), color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    const int left = r.left + w / 3;
    const int right = r.right - w / 3;
    MoveToEx(dc, left, body.top, NULL);
    LineTo(dc, left, r.top + h / 4);
    LineTo(dc, right - 1, r.top + h / 4);
    LineTo(dc, right - 1, body.top);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

int SyncGlyphSize() { return StripMarkerSize(EnvFontCharHeight); }
int CloseSize() { return StripCloseSize(EnvFontCharHeight); }
int SortBadgeWidth() { return StripSortWidth(EnvFontCharHeight); }
int Padding() { return StripPadding(EnvFontCharHeight); }
// The line on top of the active tab: thick enough to find the active tab among colored tabs at a
// glance, and scaled with the font so it keeps its weight at higher display scaling.
int ActiveLineSize() { return StripAccentHeight(EnvFontCharHeight); }

// Posted to the strip when folders were dropped on it: they open after the drag-and-drop loop
// (possibly Sally's own, from a panel) has returned.
UINT TabDropMessage()
{
    static const UINT message = RegisterWindowMessageW(L"SallyPanelTabStripDrop");
    return message;
}

// Folders (or the folders of files) dragged from Explorer or a panel open in new tabs. The drop
// never moves anything: it offers a link or copy effect only so the source keeps its files.
class CTabStripDropTarget : public IDropTarget
{
public:
    CTabStripDropTarget(CTabWindow* strip) : Strip(strip) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
    {
        if (riid == IID_IUnknown || riid == IID_IDropTarget)
        {
            *ppv = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return (ULONG)InterlockedIncrement(&Refs); }
    STDMETHODIMP_(ULONG) Release()
    {
        const LONG refs = InterlockedDecrement(&Refs);
        if (refs == 0)
            delete this;
        return (ULONG)refs;
    }

    STDMETHODIMP DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect)
    {
        FORMATETC format = {CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        // An archive or plugin file system dragged from a panel offers a fake temporary folder
        // (DROPFAKE) until it is dropped on a real target: nothing to open here.
        CanDrop = data != NULL && data->QueryGetData(&format) == S_OK && !IsFakeDataObject(data, NULL, NULL) &&
                  (MainWindow == NULL || !MainWindow->HasLockedUI()) && !Strip->FilesWindow->Tabs.IsFull() &&
                  !Strip->FilesWindow->SwitchingTab;
        *effect = Effect(*effect);
        return S_OK;
    }
    STDMETHODIMP DragOver(DWORD, POINTL, DWORD* effect)
    {
        *effect = Effect(*effect);
        return S_OK;
    }
    STDMETHODIMP DragLeave()
    {
        CanDrop = FALSE;
        return S_OK;
    }
    STDMETHODIMP Drop(IDataObject* data, DWORD, POINTL, DWORD* effect)
    {
        *effect = Effect(*effect);
        if (!CanDrop || *effect == DROPEFFECT_NONE)
            return S_OK;
        CanDrop = FALSE;
        FORMATETC format = {CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM medium = {};
        if (data->GetData(&format, &medium) != S_OK)
            return S_OK;
        HDROP drop = (HDROP)GlobalLock(medium.hGlobal);
        if (drop != NULL)
        {
            const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
            for (UINT i = 0; i < count; i++)
            {
                const UINT length = DragQueryFileW(drop, i, NULL, 0);
                std::vector<wchar_t> buffer(length + 1);
                if (DragQueryFileW(drop, i, buffer.data(), length + 1) == 0)
                    continue;
                std::wstring path(buffer.data());
                const DWORD attributes = gFileSystem->GetFileAttributes(path.c_str());
                if (attributes == INVALID_FILE_ATTRIBUTES)
                    continue;
                if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
                {
                    const std::size_t slash = path.find_last_of(L'\\');
                    if (slash == std::wstring::npos)
                        continue;
                    path.erase(slash == 2 && path[1] == L':' ? 3 : slash); // a file: its folder
                }
                bool known = false;
                for (const std::wstring& pending : Strip->PendingDrops)
                    known = known || StrICmpW(pending.c_str(), path.c_str()) == 0;
                if (!known)
                    Strip->PendingDrops.push_back(path);
            }
            GlobalUnlock(medium.hGlobal);
        }
        ReleaseStgMedium(&medium);
        if (!Strip->PendingDrops.empty() && Strip->HWindow != NULL)
            PostMessage(Strip->HWindow, TabDropMessage(), 0, 0);
        return S_OK;
    }

private:
    LONG Refs = 1;
    CTabWindow* Strip;
    BOOL CanDrop = FALSE;

    DWORD Effect(DWORD allowed) const
    {
        if (!CanDrop)
            return DROPEFFECT_NONE;
        if (allowed & DROPEFFECT_LINK)
            return DROPEFFECT_LINK;
        return (allowed & DROPEFFECT_COPY) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    }
};

} // namespace

CTabWindow::CTabWindow(CFilesWindow* filesWindow) : CWindow(ooStatic)
{
    CALL_STACK_MESSAGE_NONE
    FilesWindow = filesWindow;
    HotIndex = PanelTabSet::npos;
    HotClose = FALSE;
    HotNewTab = FALSE;
    TrackingLeave = FALSE;
    LastEmptyClick = 0;
    LastEmptyPoint.x = LastEmptyPoint.y = -100;
    WheelDelta = 0;
    DragIndex = PanelTabSet::npos;
    DragId = 0;
    DragStart.x = DragStart.y = 0;
    Dragging = FALSE;
    DropGap = PanelTabSet::npos;
    DropTarget = NULL;
}

CTabWindow::~CTabWindow()
{
    CALL_STACK_MESSAGE1("CTabWindow::~CTabWindow()");
}

void CTabWindow::DestroyWindow()
{
    if (HWindow != NULL)
        ::DestroyWindow(HWindow);
}

int CTabWindow::GetNeededHeight()
{
    CALL_STACK_MESSAGE_NONE
    return StripHeight(EnvFontCharHeight);
}

void CTabWindow::Repaint()
{
    if (HWindow != NULL)
    {
        InvalidateRect(HWindow, NULL, FALSE);
        UpdateWindow(HWindow);
    }
}

std::wstring CTabWindow::PresentationTitle(std::size_t index) const
{
    if (MainWindow && MainWindow->FolderTrees)
    {
        const auto title = MainWindow->FolderTrees->ErrorTitle(FilesWindow, FilesWindow->Tabs.At(index).Id);
        if (!title.empty()) return title;
    }
    return DisplayTitle(FilesWindow->Tabs.At(index), LoadStrW(IDS_TREE_FILES));
}
std::wstring CTabWindow::PresentationPath(std::size_t index) const
{
    if (MainWindow && MainWindow->FolderTrees)
    {
        const auto path = MainWindow->FolderTrees->ErrorPath(FilesWindow, FilesWindow->Tabs.At(index).Id);
        if (!path.empty()) return path;
    }
    return FullLocation(FilesWindow->Tabs.At(index));
}

void CTabWindow::Measure(HDC hDC, int width)
{
    const PanelTabSet& tabs = FilesWindow->Tabs;
    HGDIOBJ oldFont = SelectObject(hDC, EnvFont);
    std::vector<int> preferred;
    preferred.reserve(tabs.Count());
    for (std::size_t i = 0; i < tabs.Count(); i++)
    {
        const std::wstring title = PresentationTitle(i);
        SIZE s = {};
        GetTextExtentPoint32W(hDC, title.c_str(), (int)title.size(), &s);
        preferred.push_back(s.cx + 3 * Padding() + CloseSize() * (tabs.At(i).Role == TabRole::OwnedFiles ? 1 : 2) + (tabs.At(i).Role == TabRole::Tree ? CloseSize() + SortBadgeWidth() : 0) + (tabs.At(i).PairKey ? SyncGlyphSize() : 0));
    }
    SelectObject(hDC, oldFont);
    StripMetrics metrics;
    metrics.Available = width;
    metrics.MinWidth = EnvFontCharHeight * 4;
    for (const auto& tab : tabs.Records())
        metrics.MinWidth = (std::max)(metrics.MinWidth, EnvFontCharHeight * 4 +
            (tab.Role == TabRole::Tree ? CloseSize() + SortBadgeWidth() : 0) + (tab.PairKey ? SyncGlyphSize() : 0));
    metrics.MaxWidth = EnvFontCharHeight * 16;
    metrics.OverflowWidth = EnvFontCharHeight + 8;
    metrics.NewTabWidth = EnvFontCharHeight + 8;
    Layout = LayOutStrip(preferred, tabs.Active(), metrics);
    if (const auto button = GetDlgItem(HWindow, IDC_TREE_SORT))
    {
        // Rename/reorder can repaint the strip without a panel layout pass.
        // The child button must follow the same freshly measured geometry.
        const auto bounds = SortRect(tabs.Active());
        RECT previous{}; GetWindowRect(button, &previous);
        MapWindowPoints(nullptr, HWindow, reinterpret_cast<POINT*>(&previous), 2);
        if (!EqualRect(&previous, &bounds))
            MoveWindow(button, bounds.left, bounds.top, (std::max)(0L, bounds.right - bounds.left), (std::max)(0L, bounds.bottom - bounds.top), TRUE);
        ShowWindow(button, bounds.right > bounds.left ? SW_SHOWNA : SW_HIDE);
    }
}

RECT CTabWindow::CloseRect(std::size_t index)
{
    RECT r = {0, 0, 0, 0};
    if (index >= Layout.Slots.size() || !Layout.Slots[index].Visible)
        return r;
    RECT client;
    GetClientRect(HWindow, &client);
    const int size = CloseSize();
    r.right = Layout.Slots[index].Right - Padding() / 2 - 1;
    r.left = r.right - size;
    r.top = (client.bottom + 2 - size) / 2;
    r.bottom = r.top + size;
    return r;
}

RECT CTabWindow::MenuRect(std::size_t index)
{
    RECT result = CloseRect(index);
    if (index < FilesWindow->Tabs.Count() && FilesWindow->Tabs.At(index).Role != TabRole::OwnedFiles)
        OffsetRect(&result, -CloseSize(), 0);
    return result;
}

RECT CTabWindow::SortRect(std::size_t index)
{
    RECT result{};
    if (index >= FilesWindow->Tabs.Count() || FilesWindow->Tabs.At(index).Role != TabRole::Tree ||
        index >= Layout.Slots.size() || !Layout.Slots[index].Visible) return result;
    result = MenuRect(index);
    result.right = result.left - Padding() / 2;
    result.left = result.right - SortBadgeWidth();
    RECT client{}; GetClientRect(HWindow, &client);
    result.top = ActiveLineSize() + 2;
    result.bottom = client.bottom - 2;
    return result;
}

RECT CTabWindow::TreeSortBounds()
{
    RECT client{}; GetClientRect(HWindow, &client);
    HDC dc = GetDC(HWindow);
    if (!dc) return {};
    Measure(dc, client.right); ReleaseDC(HWindow, dc);
    return SortRect(FilesWindow->Tabs.Active());
}

void CTabWindow::PaintSortBadge(HDC dc, RECT bounds, std::size_t index, BOOL focused)
{
    if (index >= FilesWindow->Tabs.Count() || bounds.right <= bounds.left || bounds.bottom <= bounds.top) return;
    const auto& record = FilesWindow->Tabs.At(index);
    const bool active = index == FilesWindow->Tabs.Active();
    const bool activePanel = MainWindow && MainWindow->GetActivePanel() == FilesWindow && MainWindow->CaptionIsActive;
    const bool dark = DarkMode_ShouldUseDark() != FALSE;
    TabColorShades shades{};
    const bool colored = !HighContrastOn() && ShadesFor(record.ColorFor(dark), dark, shades);
    const auto ink = colored ? shades.Text : TabText(active, activePanel, FALSE);
    const auto background = colored ? shades.Tint : TabBackground(active, activePanel, FALSE);
    const auto saved = SaveDC(dc);
    FillSolid(dc, bounds, background);
    const auto pen = CreatePen(PS_SOLID, 1, ink);
    SelectObject(dc, pen); SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, bounds.left, bounds.top, bounds.right, bounds.bottom);
    LOGFONTW font{}; GetObjectW(EnvFont, sizeof(font), &font);
    font.lfHeight = -(std::max)(8, static_cast<int>(bounds.bottom - bounds.top) - 4);
    const auto glyphFont = CreateFontIndirectW(&font);
    SelectObject(dc, glyphFont ? glyphFont : EnvFont); SetTextColor(dc, ink); SetBkMode(dc, TRANSPARENT);
    RECT criterion = bounds; criterion.left += 3; criterion.right = bounds.left + (bounds.right - bounds.left) / 2 + 2;
    if (record.SortType == stTime)
    {
        const int size = (std::max)(8, (std::min)(EnvFontCharHeight - 3, static_cast<int>(bounds.bottom - bounds.top) - 4));
        const int x = criterion.left, y = bounds.top + (bounds.bottom - bounds.top - size) / 2;
        Rectangle(dc, x, y + 2, x + size, y + size);
        MoveToEx(dc, x, y + size / 3 + 2, nullptr); LineTo(dc, x + size, y + size / 3 + 2);
        for (int at : {size / 3, size * 2 / 3})
        { MoveToEx(dc, x + at, y, nullptr); LineTo(dc, x + at, y + 4); }
        MoveToEx(dc, x + 3, y + size - 3, nullptr); LineTo(dc, x + size - 3, y + size - 3);
    }
    else DrawTextW(dc, L"A", 1, &criterion, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
    const bool descending = record.SortType == stTime ? record.ReverseSort != (Configuration.SortNewerOnTop != FALSE) : record.ReverseSort;
    RECT arrow = bounds; arrow.left = criterion.right - 1;
    DrawTextW(dc, descending ? L"\u2193" : L"\u2191", 1, &arrow, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
    if (focused) { InflateRect(&bounds, -2, -2); DrawFocusRect(dc, &bounds); }
    RestoreDC(dc, saved); DeleteObject(pen);
    if (glyphFont) DeleteObject(glyphFont);
}

void CTabWindow::Paint(HDC hDC)
{
    CALL_STACK_MESSAGE1("CTabWindow::Paint()");
    RECT client;
    GetClientRect(HWindow, &client);
    if (client.right <= 0 || client.bottom <= 0)
        return;
    HDC dc = CreateCompatibleDC(hDC);
    HBITMAP bitmap = CreateCompatibleBitmap(hDC, client.right, client.bottom);
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);

    const BOOL dark = DarkMode_ShouldUseDark();
    FillSolid(dc, client, dark ? RGB(24, 24, 25) : GetSysColor(COLOR_BTNFACE));
    Measure(dc, client.right);

    const PanelTabSet& tabs = FilesWindow->Tabs;
    const BOOL activePanel = MainWindow != NULL && MainWindow->GetActivePanel() == FilesWindow && MainWindow->CaptionIsActive;
    HGDIOBJ oldFont = SelectObject(dc, EnvFont);
    SetBkMode(dc, TRANSPARENT);
    const COLORREF edge = dark ? RGB(62, 62, 66) : GetSysColor(COLOR_3DSHADOW);
    const BOOL tabColors = !HighContrastOn();
    for (std::size_t i = 0; i < Layout.Slots.size(); i++)
    {
        const auto& slot = Layout.Slots[i];
        if (!slot.Visible)
            continue;
        const BOOL active = i == tabs.Active();
        const BOOL hot = i == HotIndex;
        RECT tab = {slot.Left, active ? 1 : 3, slot.Right - 1, client.bottom};
        // A colored tab is tinted for the current mode; while it is the active tab, the accent on
        // top is its color's stronger line shade (pale tint and deep line in light mode, deep tint
        // and bright line in dark mode).
        TabColorShades shades{};
        const BOOL colored = tabColors && ShadesFor(tabs.At(i).ColorFor(dark != FALSE), dark != FALSE, shades);
        if (colored)
            FillSolid(dc, tab, hot && !active ? Blend(shades.Tint, dark ? RGB(255, 255, 255) : RGB(0, 0, 0), dark ? 26 : 14) : shades.Tint);
        else
            FillSolid(dc, tab, TabBackground(active, activePanel, hot));
        if (active) // an accent on top: highlighted in the active panel, grey in the other
        {
            RECT accent = {tab.left, tab.top, tab.right, tab.top + ActiveLineSize()};
            FillSolid(dc, accent, colored ? shades.Line : activePanel ? GetSysColor(COLOR_HIGHLIGHT) : (dark ? RGB(90, 90, 96) : GetSysColor(COLOR_GRAYTEXT)));
        }
        RECT side = {tab.right, 1, tab.right + 1, tab.bottom - 1};
        FillSolid(dc, side, edge);

        const std::wstring title = PresentationTitle(i);
        RECT text = {tab.left + Padding(), tab.top, (tabs.At(i).Role == TabRole::Tree ? SortRect(i).left : MenuRect(i).left) - 2, tab.bottom};
        // on a tint the text keeps the color's own readable shade; a dormant tab fades toward it
        const COLORREF ink = colored ? (tabs.At(i).Dormant ? Blend(shades.Text, shades.Tint, 110) : shades.Text)
                                     : TabText(active, activePanel, tabColors && tabs.At(i).Dormant);
        SetTextColor(dc, ink);
        if (tabs.At(i).Role == TabRole::Tree)
        {
            const auto error = MainWindow->GetFolderTrees().TreeError(FilesWindow, tabs.At(i).Id);
            if (!error.empty() && !tabs.At(i).PairKey)
            {
                RECT warning = text; warning.right = warning.left + CloseSize();
                DrawTextW(dc, L"!", 1, &warning, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
            }
            else
            {
                const int x = text.left + 2, y = (tab.top + tab.bottom) / 2;
                HPEN pen = CreatePen(PS_SOLID, 1, ink);
                HGDIOBJ oldPen = SelectObject(dc, pen);
                MoveToEx(dc, x, y - 5, NULL); LineTo(dc, x, y + 5); LineTo(dc, x + 5, y + 5);
                MoveToEx(dc, x, y, NULL); LineTo(dc, x + 5, y);
                Rectangle(dc, x + 4, y - 2, x + 8, y + 2);
                Rectangle(dc, x + 4, y + 3, x + 8, y + 7);
                SelectObject(dc, oldPen); DeleteObject(pen);
            }
            text.left += CloseSize();
        }
        if (tabs.At(i).PairKey)
        {
            const int size = SyncGlyphSize();
            const int top = text.top + ((text.bottom - text.top) - size) / 2;
            const auto state = MainWindow->GetFolderTrees().TreeError(FilesWindow, tabs.At(i).Id).empty() ?
                MainWindow->GetFolderTrees().SynchronizationStatus(FilesWindow, tabs.At(i).Id) : SynchronizationState::Unavailable;
            DrawSynchronizationGlyph(dc, {text.left + 1, top + 1, text.left + size - 1, top + size - 1}, tabs.At(i).SyncMarker, ink, state);
            text.left += size;
        }
        if (tabs.At(i).Role == TabRole::Tree) PaintSortBadge(dc, SortRect(i), i);
        RECT menuRect = MenuRect(i);
        SetTextColor(dc, ink);
        DrawTextW(dc, L"\u25BE", 1, &menuRect, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
        DrawTextW(dc, title.c_str(), (int)title.size(), &text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);

        if (tabs.At(i).Role == TabRole::OwnedFiles)
            continue;
        if (tabs.At(i).Locked)
            DrawLock(dc, CloseRect(i), ink);
        else if (tabs.Count() > 1 && (hot || active))
        {
            RECT cross = CloseRect(i);
            if (hot && HotClose)
                FillSolid(dc, cross, dark ? RGB(80, 80, 86) : GetSysColor(COLOR_3DSHADOW));
            DrawCross(dc, cross, colored ? shades.Text : TabText(active, activePanel, FALSE));
        }
    }
    if (Dragging && DropGap != PanelTabSet::npos)
    {
        // where the dragged tab would go: before tab DropGap, or after the last visible tab
        int x = -1;
        if (DropGap < Layout.Slots.size() && Layout.Slots[DropGap].Visible)
            x = Layout.Slots[DropGap].Left;
        else
        {
            for (const auto& slot : Layout.Slots)
                if (slot.Visible)
                    x = slot.Right - 1;
        }
        if (x >= 0)
        {
            RECT mark = {(std::max)(0, x - 1), 1, x + 2, client.bottom};
            FillSolid(dc, mark, GetSysColor(COLOR_HIGHLIGHT));
        }
    }
    if (Layout.Overflow)
    {
        RECT button = {Layout.OverflowLeft, 3, Layout.NewTab ? Layout.NewTabLeft : client.right, client.bottom};
        FillSolid(dc, button, TabBackground(FALSE, activePanel, FALSE));
        SetTextColor(dc, TabText(FALSE, activePanel, FALSE));
        // a small down triangle, escaped: the sally target is not compiled with /utf-8
        DrawTextW(dc, L"\u25BE", 1, &button, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    }
    if (Layout.NewTab)
    {
        // The new-tab button; at the tab limit it is drawn disabled (its tooltip says why).
        const BOOL full = tabs.IsFull() || (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->HasErrorView(FilesWindow));
        RECT button = {Layout.NewTabLeft, 3, client.right, client.bottom};
        FillSolid(dc, button, TabBackground(FALSE, activePanel, HotNewTab && !full));
        RECT side = {button.left, 1, button.left + 1, button.bottom - 1};
        FillSolid(dc, side, edge);
        SetTextColor(dc, full ? (dark ? RGB(110, 110, 116) : GetSysColor(COLOR_GRAYTEXT)) : TabText(FALSE, activePanel, FALSE));
        DrawTextW(dc, L"+", 1, &button, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    }
    // the line the tabs stand on, open under the active tab
    RECT base = {0, client.bottom - 1, client.right, client.bottom};
    FillSolid(dc, base, edge);
    if (tabs.Active() < Layout.Slots.size() && Layout.Slots[tabs.Active()].Visible)
    {
        RECT open = {Layout.Slots[tabs.Active()].Left, client.bottom - 1, Layout.Slots[tabs.Active()].Right - 1, client.bottom};
        TabColorShades shades{};
        const BOOL colored = tabColors && ShadesFor(tabs.At(tabs.Active()).ColorFor(dark != FALSE), dark != FALSE, shades);
        FillSolid(dc, open, colored ? shades.Tint : TabBackground(TRUE, activePanel, FALSE));
    }

    SelectObject(dc, oldFont);
    BitBlt(hDC, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

void CTabWindow::ShowTabMenu(std::size_t index, POINT screen, unsigned mode)
{
    CALL_STACK_MESSAGE1("CTabWindow::ShowTabMenu()");
    if (FilesWindow->SwitchingTab)
        return;
    PanelTabSet& tabs = FilesWindow->Tabs;
    if (index >= tabs.Count()) return;
    const auto sourceId = tabs.At(index).Id;
    const auto sourceLife = tabs.At(index).Lifetime;
    auto& host = MainWindow->GetFolderTrees();
    const auto typingHold = MainWindow->NamedActions ? MainWindow->NamedActions->HoldPaletteFocus() : std::shared_ptr<void>{};
    auto* opposite = FilesWindow == MainWindow->LeftPanel ? MainWindow->RightPanel : MainWindow->LeftPanel;
    struct Icons { std::vector<HICON> Values; ~Icons() { for (auto icon : Values) if (icon) DestroyIcon(icon); } } icons;
    constexpr DWORD targetFirst = 63000, markerFirst = 63050, markerAutomatic = 63090;
    std::vector<std::pair<std::uint32_t, std::uint64_t>> targets;
    const BOOL several = std::count_if(tabs.Records().begin(), tabs.Records().end(), [](const auto& tab) { return tab.Role != TabRole::OwnedFiles; }) > 1;
    BOOL closableOthers = FALSE; // Close Other Tabs has something to close
    for (std::size_t i = 0; i < tabs.Count(); i++)
        closableOthers = closableOthers || (i != index && !tabs.At(i).Locked);
    CMenuPopup menu;
    MENU_ITEM_INFO separator;
    separator.Mask = MENU_MASK_TYPE;
    separator.Type = MENU_TYPE_SEPARATOR;
    MENU_ITEM_INFO mii;
    mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_STRING;
    mii.Type = MENU_TYPE_STRING;
    auto add = [&](UINT text, DWORD id, DWORD state) {
        std::wstring label = LoadStrW(text);
        if (id == CM_TAB_TREE)
        {
            const auto tab = label.find(L'\t');
            if (tab != std::wstring::npos) label.resize(tab);
            const auto& actions = sally::commands::MainActions(*MainWindow);
            const auto context = index == tabs.Active() ? actions.ShortcutContext(FilesWindow) :
                tabs.At(index).Role == TabRole::Tree ? L"core.main.panel.tree.browse" : L"core.main.panel.browse";
            const auto shortcut = actions.ShortcutText(L"core.tabs.tree", context);
            if (!shortcut.empty()) label += L'\t' + shortcut;
        }
        mii.String = label.data();
        mii.ID = id;
        mii.State = state;
        menu.InsertItem(0xffffffff, TRUE, &mii);
    };
    const BOOL owned = index < tabs.Count() && tabs.At(index).Role == TabRole::OwnedFiles;
    const BOOL tree = index < tabs.Count() && tabs.At(index).Role == TabRole::Tree;
    const BOOL treeMode = index < tabs.Count() && MainWindow->GetFolderTrees().IsTreeMode(FilesWindow, index);
    const BOOL canTree = treeMode || (index < tabs.Count() && !owned && tabs.At(index).Kind == LocationKind::Disk && sally::tree::IsLocalTreeLocation(tabs.At(index).Primary));
    add(host.ToggleLabelResource(FilesWindow, index), CM_TAB_TREE, !canTree ? MENU_STATE_GRAYED : treeMode ? MENU_STATE_CHECKED : 0);
    if (tree)
    {
        add(IDS_MENU_LEFT_SORTBY, IDC_TREE_SORT, 0);
        const auto error = host.TreeError(FilesWindow, sourceId);
        if (!error.empty())
        {
            auto text = error;
            MENU_ITEM_INFO hint{}; hint.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_STATE;
            hint.Type = MENU_TYPE_STRING; hint.State = MENU_STATE_GRAYED; hint.String = text.data();
            menu.InsertItem(0xffffffff, TRUE, &hint);
            add(IDS_TREE_RETRY, IDC_TREE_RETRY, 0);
        }
    }
    auto sync = std::make_unique<CMenuPopup>();
    auto markers = std::make_unique<CMenuPopup>();
    const auto currentKey = tabs.At(index).PairKey;
    for (const auto note : {IDS_SYNC_ALIGN_NOTE, IDS_SYNC_REPLACE_NOTE})
    {
        MENU_ITEM_INFO hint{}; hint.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_STATE;
        hint.Type = MENU_TYPE_STRING; hint.State = MENU_STATE_GRAYED; hint.String = LoadStrW(note);
        sync->InsertItem(0xffffffff, TRUE, &hint);
    }
    MENU_ITEM_INFO automatic{}; automatic.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_ID | MENU_MASK_STATE;
    automatic.State = currentKey ? 0 : MENU_STATE_GRAYED;
    automatic.Type = MENU_TYPE_STRING; automatic.String = LoadStrW(IDS_SYNC_AUTOMATIC); automatic.ID = markerAutomatic;
    markers->InsertItem(0xffffffff, TRUE, &automatic);
    for (std::size_t i = 0; i < opposite->Tabs.Count(); ++i)
    {
        const auto& other = opposite->Tabs.At(i);
        const bool eligible = !(tree && other.Role == TabRole::Tree) && (!tree || (other.Kind == LocationKind::Disk && sally::tree::IsLocalTreeLocation(other.Primary)));
        auto caption = DisplayTitle(other) + L" \u2014 " + FullLocation(other);
        if (!eligible) { caption += L" ("; caption += LoadStrW(tree && other.Role == TabRole::Tree ? IDS_SYNC_REASON_TREES : IDS_SYNC_REASON_LOCAL); caption += L")"; }
        std::wstring escaped; for (auto ch : caption) { if (ch == L'&') escaped += L'&'; escaped += ch; }
        MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_ICON;
        item.HIcon = other.PairKey ? CreateSynchronizationGlyphIcon(other.SyncMarker,
            DarkMode_ShouldUseDark() ? RGB(235,235,235) : GetSysColor(COLOR_MENUTEXT), (std::max)(20, EnvFontCharHeight)) : nullptr;
        icons.Values.push_back(item.HIcon);
        item.Type = MENU_TYPE_STRING; item.ID = targetFirst + static_cast<DWORD>(targets.size()); item.String = escaped.data();
        item.State = !eligible ? MENU_STATE_GRAYED : currentKey && other.PairKey == currentKey ? MENU_STATE_CHECKED : 0;
        sync->InsertItem(0xffffffff, TRUE, &item); targets.emplace_back(other.Id, other.Lifetime);
    }
    for (unsigned marker = 1; marker <= 32; ++marker)
    {
        const auto caption = FormatStrW(LoadStrW(IDS_SYNC_MARKER_NUMBER), marker);
        MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_ICON;
        item.Type = MENU_TYPE_STRING; item.ID = markerFirst + marker - 1; item.String = const_cast<wchar_t*>(caption.c_str());
        bool used = false;
        for (const auto& candidate : tabs.Records()) if (candidate.PairKey && candidate.PairKey != currentKey && candidate.SyncMarker == marker) used = true;
        item.State = !currentKey || used ? MENU_STATE_GRAYED : tabs.At(index).SyncMarker == marker ? MENU_STATE_CHECKED : 0;
        item.HIcon = CreateSynchronizationGlyphIcon(marker, DarkMode_ShouldUseDark() ? RGB(235,235,235) : GetSysColor(COLOR_MENUTEXT), (std::max)(20, EnvFontCharHeight));
        icons.Values.push_back(item.HIcon); markers->InsertItem(0xffffffff, TRUE, &item);
    }
    MENU_ITEM_INFO popup{}; popup.Mask = MENU_MASK_TYPE | MENU_MASK_STRING | MENU_MASK_SUBMENU;
    popup.Type = MENU_TYPE_STRING; popup.String = LoadStrW(IDS_SYNC_MENU); popup.SubMenu = sync.get();
    auto* syncPopup = sync.get(); if (menu.InsertItem(0xffffffff, TRUE, &popup)) sync.release();
    add(IDS_SYNC_STOP, CM_TAB_SYNC_STOP, currentKey ? 0 : MENU_STATE_GRAYED);
    add(IDS_SYNC_SHOW, CM_TAB_PARTNER, currentKey ? 0 : MENU_STATE_GRAYED);
    popup.Mask |= MENU_MASK_STATE; popup.State = currentKey ? 0 : MENU_STATE_GRAYED;
    popup.String = LoadStrW(IDS_SYNC_MARKER); popup.SubMenu = markers.get();
    auto* markerPopup = markers.get(); if (menu.InsertItem(0xffffffff, TRUE, &popup)) markers.release();
    add(IDS_SYNC_RETRY, CM_TAB_SYNC_RETRY, host.CanRetrySynchronization(FilesWindow, sourceId) ? 0 : MENU_STATE_GRAYED);
    if (host.HasErrorView(FilesWindow, sourceId)) add(IDS_SYNC_RETURN, CM_TAB_SYNC_RETURN, 0);
    if (!tree)
    {
        const bool archive = tabs.At(index).Kind == sally::tabs::LocationKind::Archive;
        add(IDS_SYNC_SHOWFOLDERS, CM_TAB_SHOWFOLDERS, archive ? MENU_STATE_CHECKED | MENU_STATE_GRAYED :
            tabs.At(index).ShowFolders ? MENU_STATE_CHECKED : 0);
    }
    menu.InsertItem(0xffffffff, TRUE, &separator);
    add(IDS_MENU_TAB_NEW, CM_TAB_NEW, host.HasErrorView(FilesWindow, sourceId) ? MENU_STATE_GRAYED : 0);
    add(IDS_MENU_TAB_DUPLICATE, CM_TAB_DUPLICATE, (owned || host.HasErrorView(FilesWindow, sourceId)) ? MENU_STATE_GRAYED : 0);
    menu.InsertItem(0xffffffff, TRUE, &separator);
    const BOOL locked = index < tabs.Count() && tabs.At(index).Locked;
    add(IDS_MENU_TAB_CLOSE, CM_TAB_CLOSE, several && !locked && !owned ? 0 : MENU_STATE_GRAYED);
    add(IDS_MENU_TAB_CLOSEOTHERS, CM_TAB_CLOSEOTHERS, closableOthers ? 0 : MENU_STATE_GRAYED);
    add(IDS_MENU_TAB_REOPEN, CM_TAB_REOPEN, tabs.CanReopen() ? 0 : MENU_STATE_GRAYED);
    menu.InsertItem(0xffffffff, TRUE, &separator);
    add(IDS_MENU_TAB_RENAME, CM_TAB_RENAME, 0);
    add(IDS_MENU_TAB_LOCK, CM_TAB_LOCK, owned ? MENU_STATE_GRAYED : locked ? MENU_STATE_CHECKED : 0);
    add(IDS_MENU_TAB_COLOR, CM_TAB_COLOR, 0);
    add(IDS_MENU_TAB_MOVELEFT, CM_TAB_MOVELEFT, index > 0 ? 0 : MENU_STATE_GRAYED);
    add(IDS_MENU_TAB_MOVERIGHT, CM_TAB_MOVERIGHT, index + 1 < tabs.Count() ? 0 : MENU_STATE_GRAYED);
    menu.InsertItem(0xffffffff, TRUE, &separator);
    add(IDS_TAB_COPYPATH, 1, 0);
    menu.InsertItem(0xffffffff, TRUE, &separator);
    add(IDS_MENU_TAB_ALWAYSSHOW, CM_TAB_TOGGLEBAR, Configuration.ShowTabBar ? MENU_STATE_CHECKED : 0);

    auto* tracked = mode == 1 ? syncPopup : mode == 2 ? markerPopup : &menu;
    const int command = tracked->Track(MENU_TRACK_RETURNCMD | MENU_TRACK_RIGHTBUTTON, screen.x, screen.y, HWindow, NULL);
    index = tabs.IndexOf(sourceId);
    if (index == PanelTabSet::npos || tabs.At(index).Lifetime != sourceLife) return;
    if (command >= static_cast<int>(targetFirst) && static_cast<std::size_t>(command - static_cast<int>(targetFirst)) < targets.size())
    {
        const auto chosen = targets[command - targetFirst]; const auto at = opposite->Tabs.IndexOf(chosen.first);
        if (at != PanelTabSet::npos && opposite->Tabs.At(at).Lifetime == chosen.second) host.Synchronize(FilesWindow, sourceId, chosen.first);
        return;
    }
    if (command == markerAutomatic) { host.SetSynchronizationMarker(FilesWindow, sourceId, 0); return; }
    if (command >= markerFirst && command < markerFirst + 32) { host.SetSynchronizationMarker(FilesWindow, sourceId, command - markerFirst + 1); return; }
    if (command == IDC_TREE_SORT || command == IDC_TREE_RETRY)
    {
        if (index != tabs.Active() && !FilesWindow->SwitchToTab(index)) return;
        host.Command(FilesWindow, command);
        return;
    }
    if (command == CM_TAB_SYNC_STOP) { host.StopSynchronization(FilesWindow, sourceId); return; }
    if (command == CM_TAB_SYNC_RETRY) { host.RetrySynchronization(FilesWindow, sourceId); return; }
    if (command == CM_TAB_SYNC_RETURN)
    {
        if (index != tabs.Active() && !FilesWindow->SwitchToTab(index)) return;
        host.ReturnFromError(FilesWindow, sourceId); return;
    }
    if (command == CM_TAB_SHOWFOLDERS)
    {
        if (tabs.At(index).Kind == sally::tabs::LocationKind::Archive) return;
        tabs.At(index).AdoptTreeCompanion();
        tabs.At(index).ShowFolders = !tabs.At(index).ShowFolders;
        if (index == tabs.Active()) { FilesWindow->ShowFoldersInPanel = tabs.At(index).ShowFolders; FilesWindow->RefreshDirectory(); }
        FilesWindow->RepaintTabStrip(); return;
    }
    if (command == 0)
        return;
    if (command == CM_TAB_TREE)
    {
        MainWindow->GetFolderTrees().Toggle(FilesWindow, index);
        return;
    }
    if (command == CM_TAB_PARTNER)
    {
        MainWindow->GetFolderTrees().ShowPartner(FilesWindow, sourceId);
        return;
    }
    if (command == 1)
    {
        if (index < tabs.Count())
        {
            if (index == tabs.Active() && !FilesWindow->SwitchingTab)
                FilesWindow->CaptureActiveTab();
            const std::wstring path = PresentationPath(index);
            CopyTextToClipboardW(path.c_str(), -1, TRUE, FilesWindow->HWindow);
        }
        return;
    }
    // the menu acts on the clicked tab: make it the active one first, except for New Tab
    if (command == CM_TAB_CLOSE)
    {
        FilesWindow->CloseTab(index);
        return;
    }
    if (index < tabs.Count())
    {
        switch (command)
        {
        case CM_TAB_RENAME:
            FilesWindow->RenameTab(index);
            return;
        case CM_TAB_LOCK:
            FilesWindow->ToggleTabLock(index);
            return;
        case CM_TAB_COLOR: // acts on the clicked tab without switching to it
            FilesWindow->ColorTab(index);
            return;
        case CM_TAB_MOVELEFT:
            if (index > 0)
                FilesWindow->MoveTab(index, index - 1);
            return;
        case CM_TAB_MOVERIGHT:
            if (index + 1 < tabs.Count())
                FilesWindow->MoveTab(index, index + 1);
            return;
        }
    }
    if (command == CM_TAB_CLOSEOTHERS || command == CM_TAB_DUPLICATE)
    {
        if (index != tabs.Active() && !FilesWindow->SwitchToTab(index))
            return;
    }
    FilesWindow->TabCommand(command);
}

void CTabWindow::OpenSynchronizationMenu(bool markers)
{
    POINT point{0, GetNeededHeight()};
    const auto at = FilesWindow->Tabs.Active();
    if (at < Layout.Slots.size()) point.x = Layout.Slots[at].Left;
    ClientToScreen(HWindow ? HWindow : FilesWindow->HWindow, &point);
    ShowTabMenu(at, point, markers ? 2 : 1);
}

const wchar_t* CTabWindow::WindowClassName()
{
    static const wchar_t* const name = L"SallyPanelTabStrip";
    static BOOL registered = FALSE;
    if (!registered)
    {
        // as CWINDOW_CLASSNAME2: double clicks, arrow cursor, no redraw on resize
        registered = CWindow::RegisterUniversalClass(CS_DBLCLKS, 0, 0, NULL, LoadCursorW(NULL, (LPCWSTR)IDC_ARROW),
                                                     (HBRUSH)(COLOR_WINDOW + 1), NULL, name, NULL);
        if (!registered && GetLastError() == ERROR_CLASS_ALREADY_EXISTS)
            registered = TRUE;
    }
    return registered ? name : CWINDOW_CLASSNAME2;
}

void CTabWindow::ResetPointerState()
{
    HotIndex = PanelTabSet::npos;
    HotClose = FALSE;
    HotNewTab = FALSE;
    TrackingLeave = FALSE;
    LastEmptyClick = 0;
    WheelDelta = 0;
    DragIndex = PanelTabSet::npos;
    Dragging = FALSE;
    DropGap = PanelTabSet::npos;
    Layout = StripLayout(); // measured again at the next paint
}

void CTabWindow::CancelDrag()
{
    if (DragIndex == PanelTabSet::npos)
        return;
    EndDrag();
    if (HWindow != NULL && GetCapture() == HWindow)
        ReleaseCapture();
}

void CTabWindow::EndDrag()
{
    const BOOL wasDragging = Dragging;
    DragIndex = PanelTabSet::npos;
    Dragging = FALSE;
    DropGap = PanelTabSet::npos;
    if (wasDragging && HWindow != NULL)
        InvalidateRect(HWindow, NULL, FALSE);
}

void CTabWindow::OpenPendingDrops()
{
    CALL_STACK_MESSAGE1("CTabWindow::OpenPendingDrops()");
    if (FilesWindow->SwitchingTab)
    {
        PostMessage(HWindow, TabDropMessage(), 0, 0); // after the path change that is under way
        return;
    }
    std::vector<std::wstring> paths;
    paths.swap(PendingDrops);
    if (paths.empty() || (MainWindow != NULL && MainWindow->HasLockedUI()))
        return;
    if (MainWindow != NULL && MainWindow->GetActivePanel() != FilesWindow)
        MainWindow->ChangePanel(); // the folders open in the panel they were dropped on
    for (const std::wstring& path : paths)
    {
        if (FilesWindow->Tabs.IsFull())
            break;
        FilesWindow->OpenPathInNewTab(path.c_str());
    }
}

void CTabWindow::ShowOverflowMenu()
{
    CALL_STACK_MESSAGE1("CTabWindow::ShowOverflowMenu()");
    PanelTabSet& tabs = FilesWindow->Tabs;
    struct Icons { std::vector<HICON> Values; ~Icons() { for (auto icon : Values) if (icon) DestroyIcon(icon); } } icons;
    std::vector<std::pair<std::uint32_t, std::uint64_t>> identities;
    CMenuPopup menu;
    MENU_ITEM_INFO mii;
    mii.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STATE | MENU_MASK_STRING | MENU_MASK_ICON;
    mii.Type = MENU_TYPE_STRING;
    std::vector<std::wstring> titles;
    titles.reserve(tabs.Count());
    for (std::size_t i = 0; i < tabs.Count(); i++)
    {
        std::wstring title = PresentationTitle(i);
        std::wstring escaped;
        for (wchar_t ch : title) // '&' would become an access key
        {
            if (ch == L'&')
                escaped += L'&';
            escaped += ch;
        }
        titles.push_back(escaped);
    }
    for (std::size_t i = 0; i < tabs.Count(); i++)
    {
        mii.String = titles[i].data();
        mii.ID = (DWORD)(i + 1);
        mii.State = i == tabs.Active() ? MENU_STATE_CHECKED : 0;
        const auto& record = tabs.At(i); identities.emplace_back(record.Id, record.Lifetime);
        mii.HIcon = record.PairKey ? CreateSynchronizationGlyphIcon(record.SyncMarker,
            DarkMode_ShouldUseDark() ? RGB(235,235,235) : GetSysColor(COLOR_MENUTEXT), (std::max)(20, EnvFontCharHeight)) : nullptr;
        icons.Values.push_back(mii.HIcon);
        menu.InsertItem(0xffffffff, TRUE, &mii);
    }
    RECT client;
    GetClientRect(HWindow, &client);
    POINT pt = {Layout.OverflowLeft, client.bottom};
    ClientToScreen(HWindow, &pt);
    const int command = menu.Track(MENU_TRACK_RETURNCMD, pt.x, pt.y, HWindow, NULL);
    if (command > 0 && static_cast<std::size_t>(command) <= identities.size())
    {
        const auto identity = identities[command - 1]; const auto at = tabs.IndexOf(identity.first);
        if (at != PanelTabSet::npos && tabs.At(at).Lifetime == identity.second) FilesWindow->SwitchToTab(at);
    }
}

LRESULT
CTabWindow::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CTabWindow::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    if (uMsg == TabDropMessage() && uMsg != 0)
    {
        OpenPendingDrops();
        return 0;
    }
    switch (uMsg)
    {
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_TREE_SORT && HIWORD(wParam) == BN_CLICKED)
        {
            MainWindow->GetFolderTrees().SortMenu(FilesWindow);
            return 0;
        }
        break;

    case WM_DRAWITEM:
        if (wParam == IDC_TREE_SORT && lParam)
        {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            PaintSortBadge(item->hDC, item->rcItem, FilesWindow->Tabs.Active(), (item->itemState & ODS_FOCUS) != 0);
            return TRUE;
        }
        break;

    case WM_CREATE:
    {
        CTabStripDropTarget* target = new CTabStripDropTarget(this);
        if (RegisterDragDrop(HWindow, target) == S_OK)
            DropTarget = target;
        else
            target->Release();
        break;
    }

    case WM_CANCELMODE: // Escape in a modal loop, a dialog opening: no drag
        CancelDrag();
        break;

    case WM_CAPTURECHANGED:
        if ((HWND)lParam != HWindow)
            EndDrag(); // Escape, another window took the mouse, or the button came up
        break;

    case WM_LBUTTONUP:
    {
        if (DragIndex != PanelTabSet::npos)
        {
            const std::size_t from = FilesWindow->Tabs.IndexOf(DragId);
            const std::size_t gap = DropGap;
            const BOOL drop = Dragging;
            EndDrag();
            if (GetCapture() == HWindow)
                ReleaseCapture();
            if (drop && gap != PanelTabSet::npos && from != PanelTabSet::npos)
                FilesWindow->MoveTabToGap(from, gap);
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return TRUE;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = HANDLES(BeginPaint(HWindow, &ps));
        Paint(dc);
        HANDLES(EndPaint(HWindow, &ps));
        return 0;
    }

    case WM_SIZE:
        InvalidateRect(HWindow, NULL, FALSE);
        break;

    case WM_MOUSEMOVE:
    {
        const int x = (short)LOWORD(lParam);
        const int y = (short)HIWORD(lParam);
        if (DragIndex != PanelTabSet::npos && GetCapture() == HWindow)
        {
            // reorder: past the drag threshold the gap the tab would go to is shown
            if (!Dragging && (abs(x - DragStart.x) > GetSystemMetrics(SM_CXDRAG) ||
                              abs(y - DragStart.y) > GetSystemMetrics(SM_CYDRAG)))
                Dragging = TRUE;
            if (Dragging)
            {
                const std::size_t gap = DropGapAt(Layout, x);
                if (gap != DropGap)
                {
                    DropGap = gap;
                    InvalidateRect(HWindow, NULL, FALSE);
                }
            }
            break;
        }
        const StripHit hit = HitTestStrip(Layout, x);
        std::size_t hot = hit.Kind == StripHitKind::Tab ? hit.Index : PanelTabSet::npos;
        const BOOL hotNewTab = hit.Kind == StripHitKind::NewTab;
        BOOL hotClose = FALSE;
        if (hot >= FilesWindow->Tabs.Count())
            hot = PanelTabSet::npos;
        if (hot != PanelTabSet::npos && FilesWindow->Tabs.Count() > 1 && FilesWindow->Tabs.At(hot).Role != TabRole::OwnedFiles && !FilesWindow->Tabs.At(hot).Locked)
        {
            const RECT cross = CloseRect(hot);
            POINT pt = {x, y};
            hotClose = PtInRect(&cross, pt);
        }
        if (hot != HotIndex || hotClose != HotClose || hotNewTab != HotNewTab)
        {
            HotIndex = hot;
            HotClose = hotClose;
            HotNewTab = hotNewTab;
            InvalidateRect(HWindow, NULL, FALSE);
        }
        // Keyboard and menu activity can clear the shared tooltip while the pointer
        // remains over the same tab. Rearm it independently of hover repainting.
        if (hotNewTab)
            SetCurrentToolTip(HWindow, kNewTabToolTip);
        else
            SetCurrentToolTip(hot != PanelTabSet::npos ? HWindow : NULL, (DWORD)(hot + 1));
        if (!TrackingLeave)
        {
            TRACKMOUSEEVENT tme = {sizeof(tme)};
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = HWindow;
            TrackingLeave = TrackMouseEvent(&tme);
        }
        break;
    }

    case WM_MOUSELEAVE:
    {
        TrackingLeave = FALSE;
        if (HotIndex != PanelTabSet::npos || HotClose || HotNewTab)
        {
            HotIndex = PanelTabSet::npos;
            HotClose = FALSE;
            HotNewTab = FALSE;
            ClearCurrentToolTip(HWindow);
            InvalidateRect(HWindow, NULL, FALSE);
        }
        break;
    }

    case WM_USER_TTGETTEXTW:
    {
        wchar_t* text = (wchar_t*)lParam;
        text[0] = 0;
        if ((DWORD)wParam == kNewTabToolTip)
        {
            std::wstring label;
            if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->HasErrorView(FilesWindow))
                label = LoadStrW(IDS_ACTION_UNAVAILABLE);
            else if (FilesWindow->Tabs.IsFull())
                label = FormatStrW(LoadStrW(IDS_TAB_LIMIT), (int)PanelTabSet::kMaxTabs);
            else
            {
                label = sally::tabs::NewTabButtonLabel(LoadStrW(IDS_MENU_TAB_NEW));
                if (MainWindow)
                {
                    const auto& actions = sally::commands::MainActions(*MainWindow);
                    const auto shortcut = actions.ShortcutText(L"core.tabs.new", actions.ShortcutContext(FilesWindow));
                    if (!shortcut.empty())
                        label += L" (" + shortcut + L")";
                }
            }
            wcsncpy_s(text, TOOLTIP_TEXT_MAX, label.c_str(), _TRUNCATE);
            return 0;
        }
        const std::size_t index = (std::size_t)wParam - 1;
        if (index < FilesWindow->Tabs.Count())
        {
            if (index == FilesWindow->Tabs.Active() && !FilesWindow->SwitchingTab)
                FilesWindow->CaptureActiveTab();
            std::wstring path = PresentationPath(index);
            if (MainWindow && MainWindow->FolderTrees)
            {
                const auto description = MainWindow->FolderTrees->SynchronizationDescription(FilesWindow, FilesWindow->Tabs.At(index).Id);
                if (!description.empty()) path += L"\n" + description;
                const auto error = MainWindow->FolderTrees->TreeError(FilesWindow, FilesWindow->Tabs.At(index).Id);
                if (!error.empty()) path += L"\n" + error;
            }
            wcsncpy_s(text, TOOLTIP_TEXT_MAX, path.c_str(), _TRUNCATE); // the tooltip's fixed buffer
        }
        return 0;
    }

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    {
        if (MainWindow != NULL && MainWindow->HasLockedUI())
            return 0; // a running script owns the panel (Automation's LockMainWindow)
        if (MainWindow != NULL && MainWindow->GetActivePanel() != FilesWindow)
            MainWindow->ChangePanel(); // clicking a tab works in the panel it belongs to
        const int x = (short)LOWORD(lParam);
        const int y = (short)HIWORD(lParam);
        const StripHit hit = HitTestStrip(Layout, x);
        if (hit.Kind == StripHitKind::Tab && hit.Index < FilesWindow->Tabs.Count())
        {
            const RECT cross = CloseRect(hit.Index);
            POINT pt = {x, y};
            const RECT sort = SortRect(hit.Index);
            if (PtInRect(&sort, pt))
            {
                if (FilesWindow->SwitchToTab(hit.Index)) MainWindow->GetFolderTrees().SortMenu(FilesWindow);
                return 0;
            }
            const RECT menu = MenuRect(hit.Index);
            if (PtInRect(&menu, pt))
            {
                POINT screen = {menu.left, menu.bottom};
                ClientToScreen(HWindow, &screen);
                ShowTabMenu(hit.Index, screen);
                return 0;
            }
            if (FilesWindow->Tabs.Count() > 1 && FilesWindow->Tabs.At(hit.Index).Role != TabRole::OwnedFiles && !FilesWindow->Tabs.At(hit.Index).Locked && PtInRect(&cross, pt))
                FilesWindow->CloseTab(hit.Index);
            else
            {
                const std::uint32_t id = FilesWindow->Tabs.At(hit.Index).Id;
                FilesWindow->SwitchToTab(hit.Index);
                // the button still down after the switch: a drag may reorder the tab
                const std::size_t index = FilesWindow->Tabs.IndexOf(id);
                if (index != PanelTabSet::npos && FilesWindow->Tabs.Count() > 1 &&
                    (GetKeyState(VK_LBUTTON) & 0x8000) != 0)
                {
                    DragIndex = index;
                    DragId = id;
                    DragStart = pt;
                    Dragging = FALSE;
                    DropGap = PanelTabSet::npos;
                    SetCapture(HWindow);
                }
            }
        }
        else if (hit.Kind == StripHitKind::Overflow)
            ShowOverflowMenu();
        else if (hit.Kind == StripHitKind::NewTab)
        {
            // the + opens the current folder in a new tab; at the limit it is disabled
            if (!FilesWindow->Tabs.IsFull() && (!MainWindow || !MainWindow->FolderTrees || !MainWindow->FolderTrees->HasErrorView(FilesWindow)))
            {
                FilesWindow->NewTab(FALSE);
                RefreshToolTip(); // the 32nd tab turns the tooltip into the limit text
            }
        }
        else
        {
            // a double click on empty strip space opens a new tab
            const DWORD now = GetMessageTime();
            const BOOL doubleClick = uMsg == WM_LBUTTONDBLCLK ||
                                     (now - LastEmptyClick <= GetDoubleClickTime() &&
                                      abs(x - LastEmptyPoint.x) <= GetSystemMetrics(SM_CXDOUBLECLK) &&
                                      abs(y - LastEmptyPoint.y) <= GetSystemMetrics(SM_CYDOUBLECLK));
            if (doubleClick)
            {
                LastEmptyClick = 0;
                FilesWindow->NewTab(FALSE);
            }
            else
            {
                LastEmptyClick = now;
                LastEmptyPoint.x = x;
                LastEmptyPoint.y = y;
            }
        }
        return 0;
    }

    case WM_MBUTTONUP:
    {
        if (MainWindow != NULL && MainWindow->HasLockedUI())
            return 0;
        const StripHit hit = HitTestStrip(Layout, (short)LOWORD(lParam));
        if (hit.Kind == StripHitKind::Tab)
            FilesWindow->CloseTab(hit.Index);
        return 0;
    }

    case WM_RBUTTONUP:
    {
        if (MainWindow != NULL && MainWindow->HasLockedUI())
            return 0;
        const StripHit hit = HitTestStrip(Layout, (short)LOWORD(lParam));
        const std::size_t index = hit.Kind == StripHitKind::Tab ? hit.Index : FilesWindow->Tabs.Active();
        POINT pt = {(short)LOWORD(lParam), (short)HIWORD(lParam)};
        ClientToScreen(HWindow, &pt);
        ShowTabMenu(index, pt);
        return 0;
    }

    case WM_CONTEXTMENU:
        return 0; // handled in WM_RBUTTONUP (no panel context menu for the strip)

    case WM_MOUSEWHEEL:
    {
        // The hook forwards queued wheel messages without removing the original.
        // Follow the panel's fallback route when a driver bypasses that hook.
        if (MouseWheelMSGThroughHook && MouseWheelMSGTime != 0 && (GetTickCount() - MouseWheelMSGTime < MOUSEWHEELMSG_VALID))
            return 0;
        MouseWheelMSGThroughHook = FALSE;
        MouseWheelMSGTime = GetTickCount();
        MSG message{};
        const DWORD position = GetMessagePos();
        message.pt = {GET_X_LPARAM(position), GET_Y_LPARAM(position)};
        message.message = WM_MOUSEWHEEL;
        message.hwnd = HWindow;
        message.wParam = wParam;
        message.lParam = lParam;
        PostMouseWheelMessage(&message);
        return 0;
    }

    case WM_USER_MOUSEWHEEL: // Sally's wheel hook sends the window under the cursor this
    {
        if ((MainWindow != NULL && MainWindow->HasLockedUI()) || FilesWindow->Tabs.Count() < 2)
            return 0;
        // One tab per notch: high-resolution wheels and touchpads send smaller steps.
        const short delta = (short)HIWORD(wParam);
        if ((delta > 0) != (WheelDelta > 0))
            WheelDelta = 0; // the direction changed
        WheelDelta += delta;
        while (WheelDelta >= WHEEL_DELTA || WheelDelta <= -WHEEL_DELTA)
        {
            const BOOL back = WheelDelta > 0;
            WheelDelta += back ? -WHEEL_DELTA : WHEEL_DELTA;
            if (!FilesWindow->SwitchToTab(back ? FilesWindow->Tabs.PrevIndex() : FilesWindow->Tabs.NextIndex()))
            {
                WheelDelta = 0;
                break;
            }
        }
        return 0;
    }

    case WM_DESTROY:
        if (DropTarget != NULL)
        {
            RevokeDragDrop(HWindow);
            DropTarget->Release();
            DropTarget = NULL;
        }
        PendingDrops.clear();
        ResetPointerState(); // the strip can be recreated (Tab Bar off, 1 tab, then 2 again)
        break;
    }

    return CWindow::WindowProc(uMsg, wParam, lParam);
}
