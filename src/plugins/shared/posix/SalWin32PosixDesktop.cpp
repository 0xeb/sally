// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "SalWindowServices.h"
#include "linux/PosixPath.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <malloc/malloc.h>
#else
#include <malloc.h>
#endif

DWORD& SalPosixCommDlgError();

namespace
{
const SalWindowServices* Services()
{
    static const SalWindowServices* services = []() -> const SalWindowServices* {
        auto get = reinterpret_cast<SalGetWindowServicesFn>(dlsym(RTLD_DEFAULT, SAL_WINDOW_SERVICES_EXPORT));
        const SalWindowServices* s = get != nullptr ? get() : nullptr;
        return s != nullptr && s->version >= SAL_WINDOW_SERVICES_VERSION ? s : nullptr;
    }();
    return services;
}

template <class T>
T* DataOf(HWND window)
{
    return reinterpret_cast<T*>(GetWindowLongPtrW(window, GWLP_USERDATA));
}
template <class T>
bool KeepData(HWND window, UINT message)
{
    if (message == WM_NCCREATE)
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(new T));
    else if (message == WM_NCDESTROY)
    {
        delete DataOf<T>(window);
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    }
    return DataOf<T>(window) != nullptr;
}
HFONT StatusFont()
{
    static HFONT font = [] {
        NONCLIENTMETRICSW metrics{};
        metrics.cbSize = sizeof(metrics);
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
        return CreateFontIndirectW(&metrics.lfStatusFont);
    }();
    return font;
}
HFONT FontOf(HWND window)
{
    const HFONT set = reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0));
    return set != nullptr ? set : StatusFont();
}
void Fill(HDC dc, const RECT& rect, int color)
{
    HBRUSH brush = CreateSolidBrush(GetSysColor(color));
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

LRESULT CALLBACK ScrollBarProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_HSCROLL || message == WM_VSCROLL)
        return SendMessageW(GetParent(window), message, wParam, reinterpret_cast<LPARAM>(window));
    return DefWindowProcW(window, message, wParam, lParam);
}

struct StatusPart
{
    int right = -1;
    std::wstring text;
    HICON icon = nullptr;
    bool plain = false;
};
struct StatusBar
{
    std::vector<StatusPart> parts{1};
    int minimum = 0;
    int height = 0;
};
constexpr int StatusTop = 2, StatusGap = 2;
int StatusHeight(HWND window, const StatusBar& bar)
{
    HDC dc = CreateCompatibleDC(nullptr);
    SelectObject(dc, FontOf(window));
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    DeleteDC(dc);
    const int text = tm.tmHeight + (tm.tmInternalLeading != 0 ? tm.tmInternalLeading : 2) + 2;
    return std::max({text, bar.minimum, GetSystemMetrics(SM_CYSIZE) & ~1}) + StatusTop;
}
RECT StatusPartRect(HWND window, const StatusBar& bar, size_t part)
{
    RECT client{};
    GetClientRect(window, &client);
    LONG left = client.left;
    for (size_t i = 0; i < bar.parts.size(); ++i)
    {
        const LONG right = std::max<LONG>(left, bar.parts[i].right == -1 ? client.right : bar.parts[i].right);
        if (i == part)
            return RECT{left, client.top + StatusTop, right, client.bottom};
        left = right + StatusGap;
    }
    return RECT{};
}
void DockStatusBar(HWND window, StatusBar& bar)
{
    bar.height = StatusHeight(window, bar);
    RECT parent{};
    HWND owner = GetParent(window);
    if (owner != nullptr && GetClientRect(owner, &parent))
        MoveWindow(window, 0, parent.bottom - bar.height, parent.right, bar.height, TRUE);
}
void PaintStatusBar(HWND window, const StatusBar& bar, HDC dc)
{
    RECT client{};
    GetClientRect(window, &client);
    const int width = client.right - client.left, height = client.bottom - client.top;
    const SalWindowServices* s = Services();
    if (s == nullptr || width <= 0 || height <= 0)
        return;
    HWND top = GetAncestor(window, GA_ROOT);
    const bool grip = (GetWindowLongW(window, GWL_STYLE) & SBARS_SIZEGRIP) != 0 && (top == nullptr || !IsZoomed(top));
    std::vector<int32_t> panes;
    for (size_t i = 0; i < bar.parts.size(); ++i)
        if (const RECT r = StatusPartRect(window, bar, i); r.right > r.left && !bar.parts[i].plain)
            panes.insert(panes.end(), {static_cast<int32_t>(r.left), static_cast<int32_t>(r.top), static_cast<int32_t>(r.right),
                                       static_cast<int32_t>(r.bottom)});
    std::vector<uint32_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height));
    const uint32_t ink = s->statusBar(pixels.data(), width * 4, width, height, panes.data(), static_cast<int>(panes.size() / 4), grip ? 1 : 0);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    StretchDIBits(dc, 0, 0, width, height, 0, 0, width, height, pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
    SelectObject(dc, FontOf(window));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    for (size_t i = 0; i < bar.parts.size(); ++i)
    {
        const StatusPart& part = bar.parts[i];
        RECT r = StatusPartRect(window, bar, i);
        if (r.right <= r.left)
            continue;
        const int saved = SaveDC(dc);
        IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
        if (part.icon != nullptr)
        {
            const int side = r.bottom - r.top;
            r.left += 2;
            DrawIconEx(dc, r.left, r.top, part.icon, side, side, 0, nullptr, DI_NORMAL);
            r.left += side;
        }
        r.left += 3;
        if (!part.text.empty())
            DrawTextW(dc, part.text.c_str(), static_cast<int>(part.text.size()), &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RestoreDC(dc, saved);
    }
}
LRESULT CALLBACK StatusBarProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCDESTROY || !KeepData<StatusBar>(window, message))
    {
        KeepData<StatusBar>(window, message);
        return DefWindowProcW(window, message, wParam, lParam);
    }
    StatusBar& bar = *DataOf<StatusBar>(window);
    switch (message)
    {
    case WM_CREATE:
        bar.parts[0].text = reinterpret_cast<const CREATESTRUCTW*>(lParam)->lpszName != nullptr
                                ? reinterpret_cast<const CREATESTRUCTW*>(lParam)->lpszName
                                : L"";
        DockStatusBar(window, bar);
        return 0;
    case WM_SIZE:
        if (bar.height != -1)
        {
            RECT client{}, parent{};
            GetClientRect(window, &client);
            GetClientRect(GetParent(window), &parent);
            if (client.right != parent.right || client.bottom != StatusHeight(window, bar) || LOWORD(lParam) != client.right)
                DockStatusBar(window, bar);
        }
        InvalidateRect(window, nullptr, TRUE);
        return 0;
    case WM_GETFONT:
    {
        const LRESULT set = DefWindowProcW(window, message, wParam, lParam);
        return set != 0 ? set : reinterpret_cast<LRESULT>(StatusFont());
    }
    case SB_SETMINHEIGHT:
        bar.minimum = static_cast<int>(wParam);
        return 0;
    case SB_SETPARTS:
    {
        const auto* rights = reinterpret_cast<const int*>(lParam);
        const auto count = static_cast<size_t>(wParam);
        if (rights == nullptr || count == 0 || count > 256)
            return FALSE;
        bar.parts.resize(count);
        for (size_t i = 0; i < count; ++i)
            bar.parts[i].right = rights[i];
        InvalidateRect(window, nullptr, TRUE);
        return TRUE;
    }
    case SB_SETTEXTW:
    {
        const size_t index = wParam & 0xFF;
        if (index >= bar.parts.size())
            return FALSE;
        StatusPart& part = bar.parts[index];
        const std::wstring text = lParam != 0 ? reinterpret_cast<const wchar_t*>(lParam) : L"";
        const bool plain = (wParam & 0x100) != 0;
        if (part.text != text || part.plain != plain)
        {
            part.text = text, part.plain = plain;
            const RECT r = StatusPartRect(window, bar, index);
            InvalidateRect(window, &r, TRUE);
            std::wstring told;
            for (const StatusPart& each : bar.parts)
                if (!each.text.empty())
                    told += (told.empty() ? L"" : L"  ") + each.text;
            SetWindowTextW(window, told.c_str());
        }
        return TRUE;
    }
    case SB_GETTEXTW:
    {
        const size_t index = wParam & 0xFF;
        if (index >= bar.parts.size() || lParam == 0)
            return 0;
        wcscpy(reinterpret_cast<wchar_t*>(lParam), bar.parts[index].text.c_str());
        return static_cast<LRESULT>(bar.parts[index].text.size());
    }
    case SB_SETICON:
    {
        const size_t index = static_cast<int>(wParam) == -1 ? 0 : static_cast<size_t>(wParam);
        if (index >= bar.parts.size())
            return FALSE;
        bar.parts[index].icon = reinterpret_cast<HICON>(lParam);
        InvalidateRect(window, nullptr, TRUE);
        return TRUE;
    }
    case SB_GETRECT:
        if (static_cast<size_t>(wParam) >= bar.parts.size() || lParam == 0)
            return FALSE;
        *reinterpret_cast<RECT*>(lParam) = StatusPartRect(window, bar, static_cast<size_t>(wParam));
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        if (HDC dc = BeginPaint(window, &ps))
            PaintStatusBar(window, bar, dc);
        EndPaint(window, &ps);
        return 0;
    }
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

struct TipTool
{
    HWND window = nullptr;
    UINT_PTR id = 0;
    UINT flags = 0;
    std::wstring text;
};
struct Tip
{
    std::vector<TipTool> tools;
    const TipTool* shown = nullptr;
    int x = 0, y = 0;
    int width = -1;
    size_t over = ~size_t(0);
    DWORD since = 0;
    POINT last{};
    bool dismissed = false;
};
constexpr UINT_PTR TipTimer = 1;
constexpr int TipMargin = 2;
std::vector<std::wstring> TipLines(HDC dc, const std::wstring& text, int width)
{
    std::vector<std::wstring> lines(1);
    if (width < 0)
    {
        lines[0] = text;
        return lines;
    }
    std::wstring word;
    auto flush = [&] {
        SIZE size{};
        const std::wstring joined = lines.back().empty() ? word : lines.back() + L" " + word;
        GetTextExtentPoint32W(dc, joined.c_str(), static_cast<int>(joined.size()), &size);
        if (size.cx > width && !lines.back().empty())
            lines.push_back(word);
        else
            lines.back() = joined;
        word.clear();
    };
    for (wchar_t c : text)
    {
        if (c == L'\r')
            continue;
        if (c == L' ' || c == L'\n')
        {
            flush();
            if (c == L'\n')
                lines.emplace_back();
        }
        else
            word += c;
    }
    flush();
    return lines;
}
void LayoutTip(HWND window, Tip& tip)
{
    HDC dc = CreateCompatibleDC(nullptr);
    SelectObject(dc, FontOf(window));
    int cx = 0, cy = 0;
    for (const std::wstring& line : TipLines(dc, tip.shown->text, tip.width))
    {
        SIZE size{};
        GetTextExtentPoint32W(dc, line.c_str(), static_cast<int>(line.size()), &size);
        cx = std::max<int>(cx, size.cx);
        TEXTMETRICW tm{};
        GetTextMetricsW(dc, &tm);
        cy += tm.tmHeight;
    }
    DeleteDC(dc);
    cx += 2 * TipMargin + 2, cy += 2 * TipMargin + 2;
    const RECT wanted{tip.x, tip.y, tip.x + 1, tip.y + 1};
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    int x = tip.x, y = tip.y;
    if (GetMonitorInfoW(MonitorFromRect(&wanted, MONITOR_DEFAULTTONEAREST), &info))
    {
        x = std::max<int>(info.rcWork.left, std::min<int>(x, info.rcWork.right - cx));
        y = std::max<int>(info.rcWork.top, std::min<int>(y, info.rcWork.bottom - cy));
    }
    SetWindowPos(window, HWND_TOPMOST, x, y, cx, cy, SWP_NOACTIVATE);
}
void ShowTip(HWND window, Tip& tip, const TipTool* tool)
{
    tip.shown = tool;
    if (tool == nullptr || tool->text.empty())
    {
        ShowWindow(window, SW_HIDE);
        return;
    }
    LayoutTip(window, tip);
    ShowWindow(window, 8);
    InvalidateRect(window, nullptr, TRUE);
}
void WatchTools(HWND window, Tip& tip)
{
    POINT p{};
    GetCursorPos(&p);
    const bool pressed = GetAsyncKeyState(1) < 0 || GetAsyncKeyState(2) < 0;
    size_t over = ~size_t(0);
    for (size_t i = 0; i < tip.tools.size() && over == ~size_t(0); ++i)
    {
        const TipTool& tool = tip.tools[i];
        HWND watched = (tool.flags & TTF_IDISHWND) != 0 ? reinterpret_cast<HWND>(tool.id) : tool.window;
        RECT r{};
        if ((tool.flags & TTF_SUBCLASS) != 0 && IsWindowVisible(watched) && GetWindowRect(watched, &r) && p.x >= r.left &&
            p.x < r.right && p.y >= r.top && p.y < r.bottom)
            over = i;
    }
    if (over != tip.over)
    {
        tip.over = over, tip.since = GetTickCount(), tip.dismissed = false;
        if (tip.shown != nullptr)
            ShowTip(window, tip, nullptr);
    }
    if (p.x != tip.last.x || p.y != tip.last.y)
    {
        tip.last = p;
        if (tip.shown == nullptr)
            tip.since = GetTickCount();
    }
    if (pressed)
    {
        tip.dismissed = true;
        if (tip.shown != nullptr)
            ShowTip(window, tip, nullptr);
    }
    if (over != ~size_t(0) && !tip.dismissed && tip.shown == nullptr && GetTickCount() - tip.since >= 500)
    {
        tip.x = p.x, tip.y = p.y + 20;
        ShowTip(window, tip, &tip.tools[over]);
    }
}
LRESULT CALLBACK TipProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCDESTROY || !KeepData<Tip>(window, message))
    {
        KeepData<Tip>(window, message);
        return DefWindowProcW(window, message, wParam, lParam);
    }
    Tip& tip = *DataOf<Tip>(window);
    const auto* info = reinterpret_cast<const TOOLINFOW*>(lParam);
    auto find = [&tip](const TOOLINFOW* tool) -> TipTool* {
        for (TipTool& t : tip.tools)
            if (tool != nullptr && t.window == tool->hwnd && t.id == tool->uId)
                return &t;
        return nullptr;
    };
    switch (message)
    {
    case TTM_ADDTOOLW:
        if (info == nullptr)
            return FALSE;
        tip.shown = nullptr;
        tip.tools.push_back(TipTool{info->hwnd, info->uId, info->uFlags, info->lpszText != nullptr ? info->lpszText : L""});
        if ((info->uFlags & TTF_SUBCLASS) != 0)
            SetTimer(window, TipTimer, 100, nullptr);
        return TRUE;
    case TTM_UPDATETIPTEXTW:
        if (TipTool* tool = find(info))
        {
            tool->text = info->lpszText != nullptr ? info->lpszText : L"";
            if (tip.shown == tool)
                ShowTip(window, tip, tool);
        }
        return 0;
    case TTM_TRACKPOSITION:
        tip.x = static_cast<short>(LOWORD(lParam)), tip.y = static_cast<short>(HIWORD(lParam));
        if (tip.shown != nullptr)
            LayoutTip(window, tip);
        return 0;
    case TTM_TRACKACTIVATE:
    {
        const TipTool* tool = wParam != 0 ? find(info) : nullptr;
        if (tool != tip.shown)
            ShowTip(window, tip, tool);
        return 0;
    }
    case TTM_SETMAXTIPWIDTH:
    {
        const int before = tip.width;
        tip.width = static_cast<int>(lParam);
        return before;
    }
    case WM_TIMER:
        WatchTools(window, tip);
        return 0;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        if (HDC dc = BeginPaint(window, &ps))
        {
            RECT client{};
            GetClientRect(window, &client);
            Fill(dc, client, COLOR_INFOBK);
            HBRUSH edge = CreateSolidBrush(GetSysColor(COLOR_WINDOWFRAME));
            FrameRect(dc, &client, edge);
            DeleteObject(edge);
            SelectObject(dc, FontOf(window));
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GetSysColor(COLOR_INFOTEXT));
            TEXTMETRICW tm{};
            GetTextMetricsW(dc, &tm);
            int y = 1 + TipMargin;
            if (tip.shown != nullptr)
                for (const std::wstring& line : TipLines(dc, tip.shown->text, tip.width))
                {
                    TextOutW(dc, 1 + TipMargin, y, line.c_str(), static_cast<int>(line.size()));
                    y += tm.tmHeight;
                }
        }
        EndPaint(window, &ps);
        return 0;
    }
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}
}

void SalPosixRegisterControls()
{
    static std::once_flag once;
    std::call_once(once, [] {
        const struct
        {
            LPCWSTR name;
            WNDPROC proc;
        } controls[] = {{L"SCROLLBAR", &ScrollBarProc}, {STATUSCLASSNAMEW, &StatusBarProc}, {TOOLTIPS_CLASSW, &TipProc}};
        for (const auto& control : controls)
        {
            WNDCLASSW c{};
            c.lpszClassName = control.name;
            c.lpfnWndProc = control.proc;
            c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            RegisterClassW(&c);
        }
    });
}

HWND GetAncestor(HWND window, UINT relation)
{
    if (window == nullptr || !IsWindow(window))
        return nullptr;
    if (relation == GA_PARENT)
        return GetParent(window);
    for (;;)
    {
        if (SalPosixIsPluginWindow(window) && (GetWindowLongW(window, GWL_STYLE) & WS_CHILD) == 0)
            return window;
        HWND parent = GetParent(window);
        if (parent == nullptr)
            return window;
        window = parent;
    }
}
HWND SetActiveWindow(HWND window)
{
    HWND before = GetActiveWindow();
    SetForegroundWindow(window);
    return before;
}
DWORD GetMessagePos()
{
    POINT p{};
    GetCursorPos(&p);
    return static_cast<DWORD>(MAKELONG(p.x, p.y));
}

BOOL RegisterHotKey(HWND window, int id, UINT modifiers, UINT key)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && key != 0 && s->hotKey(window, id, modifiers, key) != 0 ? TRUE : FALSE;
}
BOOL UnregisterHotKey(HWND window, int id)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->hotKey(window, id, 0, 0) != 0 ? TRUE : FALSE;
}
DWORD GetClipboardSequenceNumber()
{
    const SalWindowServices* s = Services();
    return s != nullptr ? s->clipboardSequence() : 0;
}
bool SalPosixClipboardPictureSize(int& cx, int& cy)
{
    const SalWindowServices* s = Services();
    int32_t size[2] = {};
    if (s == nullptr || s->clipboardPicture(size, nullptr, 0) == 0)
        return false;
    cx = size[0], cy = size[1];
    return true;
}
bool SalPosixReadClipboardPicture(void* pixels, int stride, int cx, int cy)
{
    const SalWindowServices* s = Services();
    int32_t size[2] = {cx, cy};
    return s != nullptr && pixels != nullptr && s->clipboardPicture(size, pixels, stride) != 0;
}
bool SalPosixWriteClipboardPicture(const void* pixels, int stride, int cx, int cy)
{
    const SalWindowServices* s = Services();
    return s != nullptr && s->setClipboardPicture(pixels, stride, cx, cy) != 0;
}
BOOL AddClipboardFormatListener(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->clipboardListener(window, 1) != 0 ? TRUE : FALSE;
}
BOOL RemoveClipboardFormatListener(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->clipboardListener(window, 0) != 0 ? TRUE : FALSE;
}
BOOL IsClipboardFormatAvailable(UINT format)
{
    const SalWindowServices* s = Services();
    int32_t size[2] = {};
    return s != nullptr && (format == CF_BITMAP || format == CF_DIB || format == CF_DIBV5) &&
                   s->clipboardPicture(size, nullptr, 0) != 0
               ? TRUE
               : FALSE;
}

namespace
{
BOOL FileDialog(LPOPENFILENAMEW dialog, bool save)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || dialog == nullptr || dialog->lpstrFile == nullptr || dialog->nMaxFile < 2)
        return FALSE;
    SalPosixCommDlgError() = 0;
    static thread_local std::wstring waiting;
    std::wstring path = std::move(waiting);
    waiting.clear();
    if (path.empty())
    {
        SalFileDialog request{};
        request.save = save ? 1 : 0;
        request.title = dialog->lpstrTitle;
        request.filter = dialog->lpstrFilter;
        request.folder = dialog->lpstrInitialDir;
        request.extension = dialog->lpstrDefExt;
        request.askOverwrite = (dialog->Flags & OFN_OVERWRITEPROMPT) != 0 ? 1 : 0;
        request.filterIndex = static_cast<int>(dialog->nFilterIndex);
        request.file = dialog->lpstrFile;
        request.chosen = [](void* arg, const wchar_t* chosen) { *static_cast<std::wstring*>(arg) = chosen; };
        request.arg = &path;
        HINSTANCE module = nullptr;
        if ((dialog->Flags & OFN_ENABLEHOOK) != 0 && (dialog->Flags & OFN_ENABLETEMPLATEHANDLE) != 0 && dialog->lpfnHook != nullptr &&
            SalPosixTemplateOf(dialog->hInstance, module, request.panelId))
        {
            request.panelModule = module;
            request.panelProc = reinterpret_cast<SalWindowProc>(dialog->lpfnHook);
            request.panelParam = reinterpret_cast<intptr_t>(dialog);
        }
        if (s->fileDialog(dialog->hwndOwner, &request) == 0 || path.empty())
            return FALSE;
        dialog->nFilterIndex = static_cast<DWORD>(request.filterIndex);
    }
    if (path.size() >= dialog->nMaxFile)
    {
        *reinterpret_cast<WORD*>(dialog->lpstrFile) = static_cast<WORD>(std::min<size_t>(path.size() + 1, 0xFFFF));
        SalPosixCommDlgError() = FNERR_BUFFERTOOSMALL;
        waiting = std::move(path);
        return FALSE;
    }
    wmemcpy(dialog->lpstrFile, path.c_str(), path.size() + 1);
    const size_t slash = path.find_last_of(L"\\/");
    const size_t name = slash != std::wstring::npos ? slash + 1 : 0;
    const size_t dot = path.find_last_of(L'.');
    dialog->nFileOffset = static_cast<WORD>(name);
    dialog->nFileExtension = static_cast<WORD>(dot != std::wstring::npos && dot > name ? dot + 1 : 0);
    if (dialog->lpstrFileTitle != nullptr && dialog->nMaxFileTitle > 0)
        lstrcpynW(dialog->lpstrFileTitle, path.c_str() + name, static_cast<int>(dialog->nMaxFileTitle));
    return TRUE;
}
}
BOOL GetOpenFileNameW(LPOPENFILENAMEW dialog) { return FileDialog(dialog, false); }
BOOL GetSaveFileNameW(LPOPENFILENAMEW dialog) { return FileDialog(dialog, true); }

int SHFileOperationW(LPSHFILEOPSTRUCTW operation)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || operation == nullptr || operation->pFrom == nullptr)
        return ERROR_INVALID_PARAMETER;
    operation->fAnyOperationsAborted = FALSE;
    for (LPCWSTR from = operation->pFrom; *from != 0; from += wcslen(from) + 1)
    {
        if (operation->wFunc == FO_DELETE)
        {
            const DWORD error = (operation->fFlags & FOF_ALLOWUNDO) != 0 ? s->moveToTrash(operation->hwnd, from)
                                : DeleteFileW(from)                      ? ERROR_SUCCESS
                                                                         : GetLastError();
            if (error == ERROR_CANCELLED)
                operation->fAnyOperationsAborted = TRUE;
            if (error != ERROR_SUCCESS)
                return static_cast<int>(error);
        }
        else if (operation->wFunc == FO_COPY && operation->pTo != nullptr)
        {
            if (!CopyFileW(from, operation->pTo, (operation->fFlags & FOF_NOCONFIRMATION) == 0))
                return static_cast<int>(GetLastError());
        }
        else
            return ERROR_NOT_SUPPORTED;
    }
    return 0;
}
HINSTANCE ShellExecuteW(HWND owner, LPCWSTR, LPCWSTR file, LPCWSTR, LPCWSTR, int)
{
    const SalWindowServices* s = Services();
    const bool asked = s != nullptr && file != nullptr && s->openExternal(owner, file) == 0;
    return reinterpret_cast<HINSTANCE>(static_cast<uintptr_t>(asked ? 42 : 2));
}

BOOL PrintDlgW(LPPRINTDLGW dialog)
{
    SalPosixCommDlgError() = 0;
    const SalWindowServices* s = Services();
    if (s == nullptr || dialog == nullptr)
        return FALSE;
    const auto* before = static_cast<const DEVMODEW*>(dialog->hDevMode);
    const bool kept = before != nullptr && GlobalSize(dialog->hDevMode) >= sizeof(DEVMODEW);
    std::wstring names[2];
    uint32_t error = 0;
    const int printer = s->choosePrinter(
        dialog->hwndOwner, (dialog->Flags & PD_RETURNDEFAULT) != 0 ? 0 : 1, kept ? static_cast<int>(before->dmReserved) : 0, &error,
        [](void* arg, const wchar_t* name, const wchar_t* place) {
            auto* to = static_cast<std::wstring*>(arg);
            to[0] = name, to[1] = place;
        },
        names);
    if (printer == 0)
    {
        SalPosixCommDlgError() = error;
        return FALSE;
    }
    const size_t head = (sizeof(DEVNAMES) + sizeof(wchar_t) - 1) / sizeof(wchar_t);
    const size_t place = head + names[0].size() + 1, count = place + names[1].size() + 1;
    HGLOBAL mode = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(DEVMODEW));
    HGLOBAL named = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, count * sizeof(wchar_t));
    if (mode == nullptr || named == nullptr || count > 0xFFFF)
    {
        if (mode != nullptr)
            GlobalFree(mode);
        if (named != nullptr)
            GlobalFree(named);
        return FALSE;
    }
    auto* m = static_cast<DEVMODEW*>(GlobalLock(mode));
    m->dmSize = sizeof(DEVMODEW);
    m->dmReserved = printer;
    GlobalUnlock(mode);
    auto* text = static_cast<wchar_t*>(GlobalLock(named));
    auto* n = reinterpret_cast<DEVNAMES*>(text);
    n->wDeviceOffset = static_cast<WORD>(head);
    n->wOutputOffset = static_cast<WORD>(place);
    n->wDriverOffset = static_cast<WORD>(count - 1);
    wmemcpy(text + head, names[0].c_str(), names[0].size() + 1);
    wmemcpy(text + place, names[1].c_str(), names[1].size() + 1);
    GlobalUnlock(named);
    if (dialog->hDevMode != nullptr)
        GlobalFree(dialog->hDevMode);
    if (dialog->hDevNames != nullptr)
        GlobalFree(dialog->hDevNames);
    dialog->hDevMode = mode;
    dialog->hDevNames = named;
    if ((dialog->Flags & PD_RETURNDC) != 0)
        dialog->hDC = SalPosixPrinterDc(printer);
    return TRUE;
}
HDC CreateDCW(LPCWSTR, LPCWSTR, LPCWSTR, const DEVMODEW* mode)
{
    const SalWindowServices* s = Services();
    int32_t caps[8] = {};
    if (s == nullptr || mode == nullptr || s->printerCaps(static_cast<int>(mode->dmReserved), caps) == 0)
        return nullptr;
    return SalPosixPrinterDc(static_cast<int>(mode->dmReserved));
}
namespace
{
int PrintJob(HDC dc, int operation, LPCWSTR name)
{
    const SalWindowServices* s = Services();
    const int printer = SalPosixPrinterOf(dc);
    const int done = s != nullptr && printer != 0 ? s->printJob(printer, operation, name) : 0;
    if (done < 0)
        SetLastError(ERROR_CANCELLED);
    return done > 0 ? 1 : -1;
}
}
int StartDocW(HDC dc, const DOCINFOW* info) { return PrintJob(dc, 0, info != nullptr ? info->lpszDocName : nullptr); }
int StartPage(HDC dc) { return PrintJob(dc, 1, nullptr); }
int EndPage(HDC dc) { return PrintJob(dc, 2, nullptr); }
int EndDoc(HDC dc) { return PrintJob(dc, 3, nullptr); }
int AbortDoc(HDC dc) { return PrintJob(dc, 4, nullptr); }

bool SalPosixCaptureScreen(HWND owner, int area, bool cursor, const std::function<void(const void* pixels, int stride, int cx, int cy)>& taken)
{
    const SalWindowServices* s = Services();
    return s != nullptr && s->captureScreen(
                               owner, area, cursor ? 1 : 0,
                               [](void* arg, const void* pixels, int stride, int cx, int cy) {
                                   (*static_cast<const std::function<void(const void*, int, int, int)>*>(arg))(pixels, stride, cx, cy);
                               },
                               const_cast<void*>(static_cast<const void*>(&taken))) != 0;
}
bool SalPosixWallpaper(int operation, LPCWSTR file)
{
    const SalWindowServices* s = Services();
    return s != nullptr && s->wallpaper(operation, file) != 0;
}
std::wstring SalPosixWallpaperFolder()
{
    const SalWindowServices* s = Services();
    const int length = s != nullptr ? s->wallpaperFolder(nullptr, 0) : 0;
    if (length <= 0)
        return std::wstring();
    std::vector<wchar_t> path(static_cast<size_t>(length) + 1);
    return s->wallpaperFolder(path.data(), length + 1) == length ? std::wstring(path.data()) : std::wstring();
}

DWORD WaitForSingleObject(HANDLE object, DWORD milliseconds) { return SalWaitPumpingPosix(object, milliseconds); }
SIZE_T GlobalSize(HGLOBAL memory)
{
#ifdef __APPLE__
    return memory != nullptr ? malloc_size(memory) : 0;
#else
    return memory != nullptr ? malloc_usable_size(memory) : 0;
#endif
}
namespace
{
int DateTimeText(bool time, const SYSTEMTIME* value, LPWSTR text, int size)
{
    SYSTEMTIME now{};
    if (value == nullptr)
    {
        GetLocalTime(&now);
        value = &now;
    }
    const int32_t fields[6] = {value->wYear, value->wMonth, value->wDay, value->wHour, value->wMinute, value->wSecond};
    wchar_t buffer[200] = {};
    const SalWindowServices* s = Services();
    const int length = s != nullptr ? s->dateTimeText(time ? 1 : 0, fields, buffer, 200) : 0;
    if (length <= 0)
        return 0;
    if (size == 0)
        return length + 1;
    if (text == nullptr || size <= length)
    {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    wmemcpy(text, buffer, static_cast<size_t>(length) + 1);
    return length + 1;
}
}
int GetDateFormatW(LCID, DWORD, const SYSTEMTIME* date, LPCWSTR, LPWSTR text, int size)
{
    return DateTimeText(false, date, text, size);
}
int GetTimeFormatW(LCID, DWORD, const SYSTEMTIME* time, LPCWSTR, LPWSTR text, int size)
{
    return DateTimeText(true, time, text, size);
}
