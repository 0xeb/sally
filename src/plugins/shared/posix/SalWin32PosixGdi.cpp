// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "SalWindowServices.h"
#include "shlwapi.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <dlfcn.h>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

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
bool OnUiThread()
{
    const SalWindowServices* s = Services();
    return s != nullptr && s->isUiThread() != 0;
}

struct WindowClass
{
    WNDPROC proc = nullptr;
    UINT style = 0;
    HBRUSH background = nullptr;
    HCURSOR cursor = nullptr;
    int extra = 0;
};
std::mutex& ClassLock()
{
    static std::mutex lock;
    return lock;
}
std::map<std::wstring, WindowClass>& Classes()
{
    static std::map<std::wstring, WindowClass> classes;
    return classes;
}
std::wstring Lower(const wchar_t* text)
{
    std::wstring out = text != nullptr ? text : L"";
    for (wchar_t& c : out)
        c = static_cast<wchar_t>(std::towlower(c));
    return out;
}
std::wstring ClassKey(LPCWSTR name)
{
    const auto atom = reinterpret_cast<ULONG_PTR>(name);
    return atom <= 0xFFFF ? L"#" + std::to_wstring(atom) : Lower(name);
}

struct OwnWindow
{
    std::wstring className;
    std::thread::id thread;
    HWND owner = nullptr;
};
std::mutex& WindowLock()
{
    static sal_sync_detail::Undestroyed<std::mutex> lock;
    return lock.Value;
}
std::map<HWND, OwnWindow>& OwnWindows()
{
    static sal_sync_detail::Undestroyed<std::map<HWND, OwnWindow>> windows;
    return windows.Value;
}
std::set<std::thread::id>& QuitThreads()
{
    static sal_sync_detail::Undestroyed<std::set<std::thread::id>> threads;
    return threads.Value;
}
std::set<std::thread::id>& LoopThreads()
{
    static sal_sync_detail::Undestroyed<std::set<std::thread::id>> threads;
    return threads.Value;
}
void RegisterLoopThread()
{
    struct Registration
    {
        Registration()
        {
            std::lock_guard<std::mutex> lock(WindowLock());
            LoopThreads().insert(std::this_thread::get_id());
        }
        ~Registration()
        {
            std::lock_guard<std::mutex> lock(WindowLock());
            LoopThreads().erase(std::this_thread::get_id());
            QuitThreads().erase(std::this_thread::get_id());
        }
    };
    static thread_local Registration registration;
    (void)registration;
}
std::thread::id& DestroyingFor()
{
    static std::thread::id thread;
    return thread;
}
std::vector<std::thread::id>& DestroyQuits()
{
    static std::vector<std::thread::id> threads;
    return threads;
}
int& DestroyDepth()
{
    static int depth = 0;
    return depth;
}
bool IsOwnWindow(HWND window)
{
    std::lock_guard<std::mutex> lock(WindowLock());
    return OwnWindows().count(window) != 0;
}
const WindowClass* ClassOfWindow(HWND window)
{
    std::wstring name;
    {
        std::lock_guard<std::mutex> lock(WindowLock());
        auto it = OwnWindows().find(window);
        if (it == OwnWindows().end())
            return nullptr;
        name = it->second.className;
    }
    std::lock_guard<std::mutex> lock(ClassLock());
    auto it = Classes().find(name);
    return it != Classes().end() ? &it->second : nullptr;
}

void ToInts(const RECT& r, int32_t out[4])
{
    out[0] = r.left, out[1] = r.top, out[2] = r.right, out[3] = r.bottom;
}
}

ATOM RegisterClassW(const WNDCLASSW* windowClass)
{
    if (windowClass == nullptr || windowClass->lpszClassName == nullptr)
        return 0;
    WindowClass c;
    c.proc = windowClass->lpfnWndProc;
    c.style = windowClass->style;
    c.background = windowClass->hbrBackground;
    c.cursor = windowClass->hCursor;
    c.extra = windowClass->cbWndExtra;
    std::lock_guard<std::mutex> lock(ClassLock());
    Classes()[ClassKey(windowClass->lpszClassName)] = c;
    return static_cast<ATOM>(Classes().size() + 0xC000);
}
ATOM RegisterClassExW(const WNDCLASSEXW* windowClass)
{
    if (windowClass == nullptr)
        return 0;
    WNDCLASSW plain{};
    plain.style = windowClass->style;
    plain.lpfnWndProc = windowClass->lpfnWndProc;
    plain.cbWndExtra = windowClass->cbWndExtra;
    plain.hInstance = windowClass->hInstance;
    plain.hCursor = windowClass->hCursor;
    plain.hbrBackground = windowClass->hbrBackground;
    plain.lpszClassName = windowClass->lpszClassName;
    return RegisterClassW(&plain);
}
BOOL UnregisterClassW(LPCWSTR name, HINSTANCE)
{
    std::lock_guard<std::mutex> lock(ClassLock());
    return Classes().erase(ClassKey(name)) != 0 ? TRUE : FALSE;
}

namespace
{
int ControlKind(const std::wstring& key)
{
    if (key == L"toolbarwindow32")
        return 1;
    if (key == L"rebarwindow32")
        return 2;
    if (key == L"combobox")
        return 3;
    if (key == L"edit")
        return 4;
    if (key == L"syslistview32")
        return 5;
    return -1;
}

struct CreateCall
{
    DWORD exStyle;
    LPCWSTR className;
    LPCWSTR name;
    DWORD style;
    int x, y, cx, cy;
    HWND parent;
    HMENU menu;
    LPVOID param;
    HINSTANCE module = nullptr;
    HWND result = nullptr;
    DWORD error = 0;
};
std::map<HINSTANCE, void*>& Accelerators()
{
    static std::map<HINSTANCE, void*> tables;
    return tables;
}
void* ModuleAccelerators(HINSTANCE module)
{
    std::lock_guard<std::mutex> lock(WindowLock());
    auto it = Accelerators().find(module);
    if (it == Accelerators().end() && Accelerators().size() == 1)
        return Accelerators().begin()->second;
    return it != Accelerators().end() ? it->second : nullptr;
}

bool Tracing()
{
    static const bool on = getenv("SALLY_PLUGIN_WINDOW_TRACE") != nullptr;
    return on;
}
void Trace(const char* what, const std::wstring& name, const void* window, DWORD error)
{
    if (!Tracing())
        return;
    std::string text;
    for (wchar_t c : name)
    {
        const auto u = static_cast<uint32_t>(c);
        if (u < 0x80)
            text += static_cast<char>(u);
        else if (u < 0x800)
            text += static_cast<char>(0xC0 | (u >> 6)), text += static_cast<char>(0x80 | (u & 0x3F));
        else
            text += static_cast<char>(0xE0 | (u >> 12)), text += static_cast<char>(0x80 | ((u >> 6) & 0x3F)),
                text += static_cast<char>(0x80 | (u & 0x3F));
    }
    fprintf(stderr, "plugin window: %s %s %p (error %u)\n", what, text.c_str(), window, static_cast<unsigned>(error));
}

void CreateOnUiThread(void* arg)
{
    auto* c = static_cast<CreateCall*>(arg);
    const SalWindowServices* s = Services();
    const std::wstring key = ClassKey(c->className);
    const int control = ControlKind(key);
    WindowClass cls;
    if (control < 0)
    {
        std::lock_guard<std::mutex> lock(ClassLock());
        auto it = Classes().find(key);
        if (it == Classes().end())
        {
            c->error = ERROR_CANNOT_FIND_WND_CLASS;
            Trace("no class", key, nullptr, c->error);
            return;
        }
        cls = it->second;
    }
    if (key == L"scrollbar")
        c->style = (c->style & ~(WS_HSCROLL | WS_VSCROLL)) | ((c->style & SBS_VERT) != 0 ? WS_VSCROLL : WS_HSCROLL);
    const intptr_t id = (c->style & WS_CHILD) != 0 ? reinterpret_cast<intptr_t>(c->menu) : 0;
    const HWND place = c->parent;
    if (c->parent == HWND_MESSAGE)
        c->parent = nullptr, c->style = (c->style & ~(WS_VISIBLE | WS_CHILD)) | WS_POPUP;
    const int32_t rect[4] = {c->x, c->y, c->cx, c->cy};
    void* window = s->createWindow(place, control < 0 ? 0 : control, c->style, c->exStyle, rect,
                                   c->name != nullptr ? c->name : L"",
                                   control < 0 ? reinterpret_cast<SalWindowProc>(cls.proc) : nullptr, id);
    if (window == nullptr)
    {
        c->error = ERROR_NOT_SUPPORTED;
        Trace("refused by the program", key, nullptr, c->error);
        return;
    }
    HWND hwnd = static_cast<HWND>(window);
    if (control >= 0)
    {
        c->result = hwnd;
        return;
    }
    {
        std::lock_guard<std::mutex> lock(WindowLock());
        OwnWindows()[hwnd] = OwnWindow{key, std::this_thread::get_id(), (c->style & WS_CHILD) == 0 ? c->parent : nullptr};
    }
    if ((c->style & WS_CHILD) == 0 && id == 0 && c->menu != nullptr)
        s->setMenu(hwnd, c->menu);
    CREATESTRUCTW cs{};
    cs.lpCreateParams = c->param;
    cs.hMenu = c->menu;
    cs.hwndParent = c->parent;
    cs.cy = c->cy, cs.cx = c->cx, cs.y = c->y, cs.x = c->x;
    cs.style = static_cast<LONG>(c->style);
    cs.lpszName = c->name;
    cs.lpszClass = c->className;
    cs.dwExStyle = c->exStyle;
    const bool nccreated = SendMessageW(hwnd, WM_NCCREATE, 0, reinterpret_cast<LPARAM>(&cs)) != 0;
    if (!nccreated || SendMessageW(hwnd, WM_CREATE, 0, reinterpret_cast<LPARAM>(&cs)) == -1)
    {
        Trace(nccreated ? "WM_CREATE failed" : "WM_NCCREATE failed", key, hwnd, GetLastError());
        DestroyWindow(hwnd);
        c->error = ERROR_CANNOT_FIND_WND_CLASS;
        return;
    }
    RECT client{};
    GetClientRect(hwnd, &client);
    SendMessageW(hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(client.right, client.bottom));
    if ((c->style & WS_VISIBLE) != 0)
        s->show(hwnd, SW_SHOW);
    if ((c->style & WS_CHILD) == 0)
    {
        void* keys = ModuleAccelerators(c->module);
        if (keys != nullptr)
            s->setAccelerators(hwnd, keys);
    }
    Trace("created", key, hwnd, 0);
    c->result = hwnd;
}
}

HWND CreateWindowExW(DWORD exStyle, LPCWSTR className, LPCWSTR name, DWORD style, int x, int y, int cx, int cy, HWND parent,
                     HMENU menu, HINSTANCE module, LPVOID param)
{
    const SalWindowServices* s = Services();
    if (s == nullptr)
    {
        SetLastError(ERROR_NOT_SUPPORTED);
        return nullptr;
    }
    SalPosixRegisterControls();
    CreateCall c{exStyle, className, name, style, x, y, cx, cy, parent, menu, param, module};
    s->runOnUiThread(&CreateOnUiThread, &c);
    if (c.result == nullptr)
        SetLastError(c.error != 0 ? c.error : ERROR_NOT_SUPPORTED);
    else if (!OnUiThread())
    {
        RegisterLoopThread();
        std::lock_guard<std::mutex> lock(WindowLock());
        auto it = OwnWindows().find(c.result);
        if (it != OwnWindows().end())
            it->second.thread = std::this_thread::get_id();
    }
    return c.result;
}

namespace
{
void Descendants(const SalWindowServices* s, HWND window, std::vector<HWND>& out)
{
    std::vector<HWND> children;
    s->enumChildren(window, [](void* child, intptr_t param) -> int {
        reinterpret_cast<std::vector<HWND>*>(param)->push_back(static_cast<HWND>(child));
        return 1;
    }, reinterpret_cast<intptr_t>(&children));
    {
        std::lock_guard<std::mutex> lock(WindowLock());
        for (const auto& w : OwnWindows())
            if (w.second.owner == window)
                children.push_back(w.first);
    }
    for (HWND child : children)
    {
        if (std::find(out.begin(), out.end(), child) != out.end())
            continue;
        Descendants(s, child, out);
        out.push_back(child);
    }
}

void DestroyOnUiThread(void* arg)
{
    HWND window = *static_cast<HWND*>(arg);
    const SalWindowServices* s = Services();
    std::vector<HWND> descendants;
    Descendants(s, window, descendants);
    struct Depth
    {
        std::thread::id before = DestroyingFor();
        Depth() { ++DestroyDepth(); }
        ~Depth()
        {
            DestroyingFor() = before;
            --DestroyDepth();
        }
    } depth;
    auto destroy = [](HWND w) {
        {
            std::lock_guard<std::mutex> lock(WindowLock());
            const auto it = OwnWindows().find(w);
            DestroyingFor() = it != OwnWindows().end() ? it->second.thread : std::thread::id();
        }
        SendMessageW(w, WM_DESTROY, 0, 0);
        DestroyingFor() = std::thread::id();
    };
    destroy(window);
    for (auto it = descendants.rbegin(); it != descendants.rend(); ++it)
        if (s->isWindow(*it))
            destroy(*it);
    for (HWND child : descendants)
        if (s->isWindow(child))
            SendMessageW(child, WM_NCDESTROY, 0, 0);
    SendMessageW(window, WM_NCDESTROY, 0, 0);
    std::vector<HWND> owned;
    {
        std::lock_guard<std::mutex> lock(WindowLock());
        for (HWND child : descendants)
            if (const auto it = OwnWindows().find(child); it != OwnWindows().end() && it->second.owner != nullptr)
                owned.push_back(child);
    }
    for (HWND w : owned)
        if (s->isWindow(w))
            s->destroyWindow(w);
    {
        std::lock_guard<std::mutex> lock(WindowLock());
        OwnWindows().erase(window);
        for (HWND child : descendants)
            OwnWindows().erase(child);
        if (DestroyDepth() == 1)
        {
            for (const std::thread::id& thread : DestroyQuits())
                if (LoopThreads().count(thread) != 0)
                    QuitThreads().insert(thread);
            DestroyQuits().clear();
        }
    }
    s->destroyWindow(window);
}
}

BOOL DestroyWindow(HWND window)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return FALSE;
    if (!IsOwnWindow(window))
    {
        if (s->destroyWindow(window) != 0)
            return TRUE;
        return EndDialog(window, IDCANCEL);
    }
    s->runOnUiThread(&DestroyOnUiThread, &window);
    return TRUE;
}

namespace
{
std::map<HWND, std::thread::id>& ThreadDialogs()
{
    static sal_sync_detail::Undestroyed<std::map<HWND, std::thread::id>> dialogs;
    return dialogs.Value;
}
struct DialogCall
{
    HINSTANCE module;
    int resId;
    HWND parent;
    DLGPROC proc;
    LPARAM param;
    HWND result = nullptr;
};
void CreateDialogOnUiThread(void* arg)
{
    auto* c = static_cast<DialogCall*>(arg);
    c->result = static_cast<HWND>(Services()->createDialog(c->module, c->resId, c->parent,
                                                           reinterpret_cast<SalWindowProc>(c->proc), c->param));
}
}
HWND SalCreateDialogParam(HINSTANCE module, int resId, HWND parent, DLGPROC proc, LPARAM param)
{
    const SalWindowServices* s = Services();
    if (s == nullptr)
        return nullptr;
    DialogCall c{module, resId, parent, proc, param};
    s->runOnUiThread(&CreateDialogOnUiThread, &c);
    if (c.result != nullptr)
    {
        if (!OnUiThread())
            RegisterLoopThread();
        std::lock_guard<std::mutex> lock(WindowLock());
        ThreadDialogs()[c.result] = std::this_thread::get_id();
    }
    Trace(c.result != nullptr ? "dialog created" : "dialog refused", std::to_wstring(resId), c.result, 0);
    return c.result;
}

BOOL GetMessageW(LPMSG message, HWND, UINT, UINT)
{
    if (message != nullptr)
        memset(message, 0, sizeof(*message));
    if (OnUiThread())
        return FALSE;
    RegisterLoopThread();
    const auto me = std::this_thread::get_id();
    for (;;)
    {
        {
            std::lock_guard<std::mutex> lock(WindowLock());
            if (QuitThreads().erase(me) != 0)
            {
                if (message != nullptr)
                    message->message = WM_QUIT;
                return FALSE;
            }
            bool any = false;
            for (const auto& w : OwnWindows())
                if (w.second.thread == me)
                {
                    any = true;
                    break;
                }
            for (auto it = ThreadDialogs().begin(); it != ThreadDialogs().end();)
            {
                if (!IsWindow(it->first))
                {
                    it = ThreadDialogs().erase(it);
                    continue;
                }
                if (it->second == me)
                    any = true;
                ++it;
            }
            if (!any)
            {
                if (message != nullptr)
                    message->message = WM_QUIT;
                return FALSE;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}
void PostQuitMessage(int)
{
    if (OnUiThread())
    {
        const std::thread::id thread = DestroyingFor();
        if (thread != std::thread::id() && thread != std::this_thread::get_id())
            DestroyQuits().push_back(thread);
        return;
    }
    RegisterLoopThread();
    std::lock_guard<std::mutex> lock(WindowLock());
    QuitThreads().insert(std::this_thread::get_id());
}
BOOL TranslateMessage(const MSG*) { return FALSE; }
LRESULT DispatchMessageW(const MSG* message)
{
    return message != nullptr && message->hwnd != nullptr
               ? SendMessageW(message->hwnd, message->message, message->wParam, message->lParam)
               : 0;
}

LRESULT DefWindowProcW(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return 0;
    switch (message)
    {
    case WM_NCCREATE:
        return TRUE;
    case WM_SETTEXT:
        Trace("text", reinterpret_cast<const wchar_t*>(lParam) != nullptr ? reinterpret_cast<const wchar_t*>(lParam) : L"", window, 0);
        return s->setText(window, reinterpret_cast<const wchar_t*>(lParam)) != 0 ? TRUE : FALSE;
    case WM_GETTEXT:
        return s->getText(window, reinterpret_cast<wchar_t*>(lParam), static_cast<int>(wParam));
    case WM_GETTEXTLENGTH:
        return s->getText(window, nullptr, 0);
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        BeginPaint(window, &ps);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
    {
        const WindowClass* c = ClassOfWindow(window);
        if (c == nullptr || c->background == nullptr)
            return 0;
        RECT r{};
        GetClientRect(window, &r);
        FillRect(reinterpret_cast<HDC>(wParam), &r, c->background);
        return 1;
    }
    case WM_SETCURSOR:
    {
        const WindowClass* c = ClassOfWindow(window);
        if (c != nullptr && c->cursor != nullptr)
            SetCursor(c->cursor);
        return c != nullptr && c->cursor != nullptr ? TRUE : FALSE;
    }
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
    {
        HWND parent = GetParent(window);
        return parent != nullptr ? SendMessageW(parent, message, wParam, lParam) : 0;
    }
    default:
        return 0;
    }
}

BOOL InvalidateRect(HWND window, const RECT* rect, BOOL)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return FALSE;
    int32_t r[4];
    if (rect != nullptr)
        ToInts(*rect, r);
    return s->invalidate(window, rect != nullptr ? r : nullptr) != 0 ? TRUE : FALSE;
}
BOOL ValidateRect(HWND, const RECT*) { return TRUE; }
BOOL UpdateWindow(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->update(window) != 0 ? TRUE : FALSE;
}
BOOL RedrawWindow(HWND window, const RECT* rect, HRGN, UINT flags)
{
    InvalidateRect(window, rect, (flags & RDW_ERASE) != 0);
    if ((flags & RDW_UPDATENOW) != 0)
        UpdateWindow(window);
    return TRUE;
}
UINT_PTR SetTimer(HWND window, UINT_PTR id, UINT milliseconds, TIMERPROC)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->setTimer(window, id, milliseconds) != 0 ? id : 0;
}
BOOL KillTimer(HWND window, UINT_PTR id)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->killTimer(window, id) != 0 ? TRUE : FALSE;
}
HWND SetCapture(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr ? static_cast<HWND>(s->setCapture(window)) : nullptr;
}
BOOL ReleaseCapture()
{
    const SalWindowServices* s = Services();
    if (s != nullptr)
        s->setCapture(nullptr);
    return TRUE;
}
HWND GetCapture()
{
    const SalWindowServices* s = Services();
    return s != nullptr ? static_cast<HWND>(s->getCapture()) : nullptr;
}
BOOL GetCursorPos(LPPOINT point)
{
    const SalWindowServices* s = Services();
    int32_t p[2] = {};
    if (point == nullptr || s == nullptr || s->cursorPos(0, p) == 0)
        return FALSE;
    point->x = p[0], point->y = p[1];
    return TRUE;
}
BOOL SetCursorPos(int x, int y)
{
    const SalWindowServices* s = Services();
    int32_t p[2] = {x, y};
    return s != nullptr && s->cursorPos(1, p) != 0 ? TRUE : FALSE;
}
SHORT GetAsyncKeyState(int key)
{
    const SalWindowServices* s = Services();
    return s != nullptr ? static_cast<SHORT>(s->asyncKeyState(key)) : 0;
}
SHORT GetKeyState(int key)
{
    return GetAsyncKeyState(key);
}
BOOL SetForegroundWindow(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->windowState(window, -100 - SW_SHOW) != 0 ? TRUE : FALSE;
}
BOOL IsZoomed(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->windowState(window, 0) != 0 ? TRUE : FALSE;
}
BOOL IsIconic(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->windowState(window, 1) != 0 ? TRUE : FALSE;
}
BOOL ScrollWindowEx(HWND window, int dx, int dy, const RECT* scroll, const RECT*, HRGN, LPRECT updated, UINT)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return FALSE;
    int32_t r[4];
    if (scroll != nullptr)
        ToInts(*scroll, r);
    if (updated != nullptr)
        GetClientRect(window, updated);
    return s->scrollWindow(window, dx, dy, scroll != nullptr ? r : nullptr) != 0 ? TRUE : FALSE;
}

namespace
{
int ScrollBarCall(HWND window, int bar, int set, UINT mask, int32_t info[5], int show)
{
    const SalWindowServices* s = Services();
    if (bar == SB_CTL)
    {
        bar = (GetWindowLongW(window, GWL_STYLE) & SBS_VERT) != 0 ? SB_VERT : SB_HORZ;
        if (set != 0)
            mask |= SIF_DISABLENOSCROLL;
    }
    return s != nullptr && window != nullptr ? s->scrollBar(window, bar, set, mask, info, show) : 0;
}
}
int SetScrollInfo(HWND window, int bar, LPCSCROLLINFO info, BOOL)
{
    if (info == nullptr)
        return 0;
    int32_t v[5] = {info->nMin, info->nMax, static_cast<int32_t>(info->nPage), info->nPos, info->nTrackPos};
    return ScrollBarCall(window, bar, 1, info->fMask, v, -1);
}
BOOL GetScrollInfo(HWND window, int bar, LPSCROLLINFO info)
{
    if (info == nullptr)
        return FALSE;
    int32_t v[5] = {};
    ScrollBarCall(window, bar, 0, SIF_ALL, v, -1);
    if ((info->fMask & SIF_RANGE) != 0)
        info->nMin = v[0], info->nMax = v[1];
    if ((info->fMask & SIF_PAGE) != 0)
        info->nPage = static_cast<UINT>(v[2]);
    if ((info->fMask & SIF_POS) != 0)
        info->nPos = v[3];
    if ((info->fMask & SIF_TRACKPOS) != 0)
        info->nTrackPos = v[4];
    return TRUE;
}
int SetScrollPos(HWND window, int bar, int pos, BOOL)
{
    int32_t v[5] = {0, 0, 0, pos, 0};
    int32_t before[5] = {};
    ScrollBarCall(window, bar, 0, SIF_ALL, before, -1);
    ScrollBarCall(window, bar, 1, SIF_POS, v, -1);
    return before[3];
}
int GetScrollPos(HWND window, int bar)
{
    int32_t v[5] = {};
    ScrollBarCall(window, bar, 0, SIF_ALL, v, -1);
    return v[3];
}
BOOL ShowScrollBar(HWND window, int bar, BOOL show)
{
    if (bar == SB_CTL)
    {
        ShowWindow(window, show ? SW_SHOW : SW_HIDE);
        return TRUE;
    }
    int32_t v[5] = {};
    if (bar == SB_BOTH)
    {
        ScrollBarCall(window, SB_HORZ, 0, 0, v, show ? 1 : 0);
        ScrollBarCall(window, SB_VERT, 0, 0, v, show ? 1 : 0);
        return TRUE;
    }
    ScrollBarCall(window, bar, 0, 0, v, show ? 1 : 0);
    return TRUE;
}
BOOL EnableScrollBar(HWND, UINT, UINT) { return TRUE; }

namespace
{
HWND& CaretWindow()
{
    static HWND window = nullptr;
    return window;
}
}
BOOL CreateCaret(HWND window, HBITMAP, int cx, int cy)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return FALSE;
    if (CaretWindow() != nullptr && CaretWindow() != window)
        s->caret(CaretWindow(), 1, 0, 0, 0, 0);
    CaretWindow() = window;
    return s->caret(window, 0, 0, 0, cx, cy) != 0 ? TRUE : FALSE;
}
BOOL DestroyCaret()
{
    const SalWindowServices* s = Services();
    if (s == nullptr || CaretWindow() == nullptr)
        return FALSE;
    s->caret(CaretWindow(), 1, 0, 0, 0, 0);
    CaretWindow() = nullptr;
    return TRUE;
}
BOOL SetCaretPos(int x, int y)
{
    const SalWindowServices* s = Services();
    return s != nullptr && CaretWindow() != nullptr && s->caret(CaretWindow(), 2, x, y, 0, 0) != 0 ? TRUE : FALSE;
}
BOOL ShowCaret(HWND window)
{
    const SalWindowServices* s = Services();
    HWND w = window != nullptr ? window : CaretWindow();
    return s != nullptr && w != nullptr && s->caret(w, 3, 0, 0, 0, 0) != 0 ? TRUE : FALSE;
}
BOOL HideCaret(HWND window)
{
    const SalWindowServices* s = Services();
    HWND w = window != nullptr ? window : CaretWindow();
    return s != nullptr && w != nullptr && s->caret(w, 4, 0, 0, 0, 0) != 0 ? TRUE : FALSE;
}

HWND GetWindow(HWND window, UINT relation)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return nullptr;
    struct Find
    {
        HWND after;
        bool next;
        HWND found;
    } find{window, relation == GW_HWNDNEXT, nullptr};
    if (relation == GW_OWNER)
        return GetParent(window);
    HWND parent = relation == GW_CHILD ? window : GetParent(window);
    if (parent == nullptr)
        return nullptr;
    s->enumChildren(parent, [](void* child, intptr_t param) -> int {
        auto* f = reinterpret_cast<Find*>(param);
        if (!f->next)
        {
            f->found = static_cast<HWND>(child);
            return 0;
        }
        if (child == f->after)
            f->next = false;
        return 1;
    }, reinterpret_cast<intptr_t>(&find));
    return find.found;
}
HWND ChildWindowFromPoint(HWND parent, POINT point)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || parent == nullptr)
        return nullptr;
    struct Find
    {
        POINT p;
        HWND found;
        const SalWindowServices* s;
    } find{point, parent, s};
    ClientToScreen(parent, &find.p);
    s->enumChildren(parent, [](void* child, intptr_t param) -> int {
        auto* f = reinterpret_cast<Find*>(param);
        int32_t r[4];
        if (f->s->isVisible(child) && f->s->rect(child, 0, r) != 0)
        {
            if (f->p.x >= r[0] && f->p.x < r[2] && f->p.y >= r[1] && f->p.y < r[3])
            {
                f->found = static_cast<HWND>(child);
                return 0;
            }
        }
        return 1;
    }, reinterpret_cast<intptr_t>(&find));
    return find.found;
}
BOOL GetWindowPlacement(HWND window, WINDOWPLACEMENT* placement)
{
    if (placement == nullptr || window == nullptr)
        return FALSE;
    RECT r{};
    GetWindowRect(window, &r);
    placement->flags = 0;
    placement->showCmd = IsZoomed(window) ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
    placement->rcNormalPosition = r;
    placement->ptMinPosition = POINT{-1, -1};
    placement->ptMaxPosition = POINT{-1, -1};
    return TRUE;
}
BOOL SetWindowPlacement(HWND window, const WINDOWPLACEMENT* placement)
{
    if (placement == nullptr || window == nullptr)
        return FALSE;
    const RECT& r = placement->rcNormalPosition;
    MoveWindow(window, r.left, r.top, r.right - r.left, r.bottom - r.top, TRUE);
    ShowWindow(window, static_cast<int>(placement->showCmd));
    return TRUE;
}
namespace
{
struct DeferredMove
{
    HWND window;
    int x, y, cx, cy;
    UINT flags;
};
struct DeferredMoves
{
    std::vector<DeferredMove> moves;
};
}
HDWP BeginDeferWindowPos(int) { return reinterpret_cast<HDWP>(new DeferredMoves); }
HDWP DeferWindowPos(HDWP info, HWND window, HWND, int x, int y, int cx, int cy, UINT flags)
{
    if (info == nullptr)
        return nullptr;
    reinterpret_cast<DeferredMoves*>(info)->moves.push_back(DeferredMove{window, x, y, cx, cy, flags});
    return info;
}
BOOL EndDeferWindowPos(HDWP info)
{
    auto* moves = reinterpret_cast<DeferredMoves*>(info);
    if (moves == nullptr)
        return FALSE;
    for (const DeferredMove& m : moves->moves)
        SetWindowPos(m.window, nullptr, m.x, m.y, m.cx, m.cy, m.flags);
    delete moves;
    return TRUE;
}
int MapWindowPoints(HWND from, HWND to, LPPOINT points, UINT count)
{
    if (points == nullptr)
        return 0;
    for (UINT i = 0; i < count; ++i)
    {
        if (from != nullptr)
            ClientToScreen(from, &points[i]);
        if (to != nullptr)
            ScreenToClient(to, &points[i]);
    }
    return 0;
}
void DragAcceptFiles(HWND window, BOOL accept)
{
    const SalWindowServices* s = Services();
    if (s != nullptr && window != nullptr)
        s->acceptDrops(window, accept);
}
UINT DragQueryFileW(HDROP drop, UINT index, LPWSTR file, UINT size)
{
    const auto* files = reinterpret_cast<const SalDroppedFiles*>(drop);
    if (files == nullptr)
        return 0;
    if (index == 0xFFFFFFFFu)
        return static_cast<UINT>(files->count);
    if (index >= static_cast<UINT>(files->count))
        return 0;
    const wchar_t* path = files->paths[index];
    const size_t length = wcslen(path);
    if (file == nullptr)
        return static_cast<UINT>(length);
    if (size == 0)
        return 0;
    const size_t copied = std::min<size_t>(length, size - 1);
    wmemcpy(file, path, copied);
    file[copied] = 0;
    return static_cast<UINT>(copied);
}
BOOL DragQueryPoint(HDROP drop, LPPOINT point)
{
    const auto* files = reinterpret_cast<const SalDroppedFiles*>(drop);
    if (files == nullptr || point == nullptr)
        return FALSE;
    *point = POINT{files->x, files->y};
    return TRUE;
}
void DragFinish(HDROP) {}

int GetSystemMetrics(int index)
{
    switch (index)
    {
    case SM_CXVSCROLL:
    case SM_CYHSCROLL: return 17;
    case SM_CYCAPTION: return 23;
    case SM_CXSIZE:
    case SM_CYSIZE: return 25;
    case SM_CXBORDER:
    case SM_CYBORDER: return 1;
    case SM_CXEDGE:
    case SM_CYEDGE: return 2;
    case SM_CXFRAME:
    case SM_CYFRAME: return 4;
    case SM_CXSMICON:
    case SM_CYSMICON: return 16;
    case SM_CXICON:
    case SM_CYICON: return 32;
    case SM_CXDOUBLECLK:
    case SM_CYDOUBLECLK: return 4;
    case SM_CXSCREEN:
    case SM_CYSCREEN:
    {
        int32_t whole[4] = {}, free[4] = {};
        const SalWindowServices* s = Services();
        if (s == nullptr || s->screens(0, whole, free) <= 0)
            return index == SM_CXSCREEN ? 1920 : 1080;
        return index == SM_CXSCREEN ? whole[2] - whole[0] : whole[3] - whole[1];
    }
    case SM_CMONITORS:
    {
        int32_t whole[4] = {}, free[4] = {};
        const SalWindowServices* s = Services();
        return s != nullptr ? std::max(1, s->screens(0, whole, free)) : 1;
    }
    default: return 0;
    }
}
HMONITOR MonitorFromRect(const RECT* rect, DWORD flags)
{
    const SalWindowServices* s = Services();
    if (rect == nullptr)
        return nullptr;
    int32_t whole[4] = {}, free[4] = {};
    const int count = s != nullptr ? s->screens(0, whole, free) : 0;
    int best = -1, nearest = 0;
    long long most = 0, least = -1;
    for (int i = 0; i < count; ++i)
    {
        if (s->screens(i, whole, free) <= i)
            break;
        const long long cx = std::min<long long>(std::max(rect->right, rect->left + 1), whole[2]) - std::max(rect->left, whole[0]);
        const long long cy = std::min<long long>(std::max(rect->bottom, rect->top + 1), whole[3]) - std::max(rect->top, whole[1]);
        if (cx > 0 && cy > 0 && cx * cy > most)
            most = cx * cy, best = i;
        const long long dx = cx > 0 ? 0 : 1 - cx, dy = cy > 0 ? 0 : 1 - cy;
        if (least < 0 || dx * dx + dy * dy < least)
            least = dx * dx + dy * dy, nearest = i;
    }
    if (best < 0 && flags == MONITOR_DEFAULTTONULL)
        return nullptr;
    const int chosen = best >= 0 ? best : flags == MONITOR_DEFAULTTONEAREST ? nearest : 0;
    return reinterpret_cast<HMONITOR>(static_cast<uintptr_t>(chosen) + 1);
}
HMONITOR MonitorFromPoint(POINT point, DWORD flags)
{
    const RECT r{point.x, point.y, point.x, point.y};
    return MonitorFromRect(&r, flags);
}
HMONITOR MonitorFromWindow(HWND window, DWORD flags)
{
    RECT r{};
    if (window == nullptr || !GetWindowRect(window, &r))
        return flags == MONITOR_DEFAULTTONULL ? nullptr : reinterpret_cast<HMONITOR>(static_cast<uintptr_t>(1));
    return MonitorFromRect(&r, flags);
}
BOOL GetMonitorInfoW(HMONITOR monitor, LPMONITORINFO info)
{
    if (monitor == nullptr || info == nullptr || info->cbSize < sizeof(MONITORINFO))
        return FALSE;
    const int index = static_cast<int>(reinterpret_cast<uintptr_t>(monitor)) - 1;
    const SalWindowServices* s = Services();
    int32_t whole[4] = {}, free[4] = {};
    if (s == nullptr || s->screens(index, whole, free) <= index)
        return FALSE;
    info->rcMonitor = {whole[0], whole[1], whole[2], whole[3]};
    info->rcWork = {free[0], free[1], free[2], free[3]};
    info->dwFlags = index == 0 ? MONITORINFOF_PRIMARY : 0;
    return TRUE;
}
BOOL SystemParametersInfoW(UINT action, UINT, PVOID value, UINT)
{
    if (action == SPI_GETNONCLIENTMETRICS && value != nullptr)
    {
        auto* m = static_cast<NONCLIENTMETRICSW*>(value);
        const UINT size = m->cbSize;
        memset(m, 0, sizeof(*m));
        m->cbSize = size;
        m->iBorderWidth = 1, m->iScrollWidth = 17, m->iScrollHeight = 17, m->iCaptionHeight = 23, m->iMenuHeight = 19;
        LOGFONTW font{};
        font.lfHeight = -11;
        font.lfWeight = 400;
        wcscpy(font.lfFaceName, L"Tahoma");
        m->lfCaptionFont = m->lfSmCaptionFont = m->lfMenuFont = m->lfStatusFont = m->lfMessageFont = font;
        return TRUE;
    }
    if (action == SPI_GETICONTITLELOGFONT && value != nullptr)
    {
        NONCLIENTMETRICSW m{};
        m.cbSize = sizeof(m);
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(m), &m, 0);
        *static_cast<LOGFONTW*>(value) = m.lfMessageFont;
        return TRUE;
    }
    if (action == SPI_GETWORKAREA && value != nullptr)
    {
        *static_cast<RECT*>(value) = RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        return TRUE;
    }
    return FALSE;
}
LONG GetDialogBaseUnits() { return MAKELONG(6, 13); }
int MulDiv(int number, int numerator, int denominator)
{
    if (denominator == 0)
        return -1;
    const long long product = static_cast<long long>(number) * numerator;
    const long long half = (product < 0) != (denominator < 0) ? -(std::llabs(denominator) / 2) : std::llabs(denominator) / 2;
    return static_cast<int>((product + half) / denominator);
}

BOOL OffsetRect(LPRECT rect, int dx, int dy)
{
    if (rect == nullptr)
        return FALSE;
    rect->left += dx, rect->right += dx, rect->top += dy, rect->bottom += dy;
    return TRUE;
}
BOOL InflateRect(LPRECT rect, int dx, int dy)
{
    if (rect == nullptr)
        return FALSE;
    rect->left -= dx, rect->right += dx, rect->top -= dy, rect->bottom += dy;
    return TRUE;
}
BOOL EqualRect(const RECT* a, const RECT* b)
{
    return a != nullptr && b != nullptr && a->left == b->left && a->top == b->top && a->right == b->right && a->bottom == b->bottom;
}
BOOL IsRectEmpty(const RECT* rect) { return rect == nullptr || rect->left >= rect->right || rect->top >= rect->bottom; }
BOOL IntersectRect(LPRECT out, const RECT* a, const RECT* b)
{
    if (out == nullptr || a == nullptr || b == nullptr)
        return FALSE;
    RECT r{std::max(a->left, b->left), std::max(a->top, b->top), std::min(a->right, b->right), std::min(a->bottom, b->bottom)};
    if (IsRectEmpty(&r))
    {
        *out = RECT{};
        return FALSE;
    }
    *out = r;
    return TRUE;
}
BOOL UnionRect(LPRECT out, const RECT* a, const RECT* b)
{
    if (out == nullptr || a == nullptr || b == nullptr)
        return FALSE;
    if (IsRectEmpty(a))
        *out = *b;
    else if (IsRectEmpty(b))
        *out = *a;
    else
        *out = RECT{std::min(a->left, b->left), std::min(a->top, b->top), std::max(a->right, b->right), std::max(a->bottom, b->bottom)};
    return !IsRectEmpty(out);
}

namespace
{
enum class Kind
{
    Pen,
    Brush,
    Font,
    Bitmap,
    Palette,
    Region,
    Icon
};
struct GdiObject
{
    Kind kind;
    bool stock = false;
    explicit GdiObject(Kind k) : kind(k) {}
    virtual ~GdiObject() = default;
};
struct Pen : GdiObject
{
    int style = PS_SOLID, width = 1;
    COLORREF color = 0;
    Pen() : GdiObject(Kind::Pen) {}
};
struct Brush : GdiObject
{
    bool hollow = false;
    bool pattern = false;
    bool hatched = false;
    std::uint8_t rows[8] = {};
    COLORREF color = 0;
    Brush() : GdiObject(Kind::Brush) {}
};
struct Font : GdiObject
{
    LOGFONTW logical{};
    Font() : GdiObject(Kind::Font) {}
};
struct Bitmap : GdiObject
{
    void* surface = nullptr;
    int cx = 0, cy = 0;
    std::vector<std::uint8_t> dib;
    int stride = 0;
    bool bottomUp = false;
    std::vector<std::uint8_t> rows;
    Bitmap() : GdiObject(Kind::Bitmap) {}
    ~Bitmap() override;
};
struct Icon : GdiObject
{
    void* surface = nullptr;
    int cx = 0, cy = 0;
    Icon() : GdiObject(Kind::Icon) {}
    ~Icon() override;
};
struct Palette : GdiObject
{
    std::vector<PALETTEENTRY> entries;
    Palette() : GdiObject(Kind::Palette) {}
};
struct Region : GdiObject
{
    RECT box{};
    Region() : GdiObject(Kind::Region) {}
};

constexpr uintptr_t SolidBrushTag = uintptr_t(1) << 40;

std::mutex& ObjectLock()
{
    static std::mutex lock;
    return lock;
}
bool& Unloading()
{
    static bool unloading = false;
    return unloading;
}
struct ObjectSet
{
    std::set<GdiObject*> objects;
    ~ObjectSet()
    {
        Unloading() = true;
        for (GdiObject* o : objects)
            delete o;
    }
};
std::set<GdiObject*>& LiveObjects()
{
    static ObjectSet set;
    return set.objects;
}
Bitmap::~Bitmap()
{
    const SalWindowServices* s = Services();
    if (s != nullptr && surface != nullptr && !Unloading())
        s->destroySurface(surface);
}
Icon::~Icon()
{
    const SalWindowServices* s = Services();
    if (s != nullptr && surface != nullptr && !Unloading())
        s->destroySurface(surface);
}
template <class T>
T* Track(T* object)
{
    std::lock_guard<std::mutex> lock(ObjectLock());
    LiveObjects().insert(object);
    return object;
}
GdiObject* ObjectOf(HGDIOBJ handle)
{
    auto* o = static_cast<GdiObject*>(handle);
    std::lock_guard<std::mutex> lock(ObjectLock());
    return LiveObjects().count(o) != 0 ? o : nullptr;
}

GdiObject* Stock(int index)
{
    static std::map<int, GdiObject*> stock = [] {
        std::map<int, GdiObject*> m;
        auto brush = [](COLORREF c, bool hollow) {
            auto* b = Track(new Brush);
            b->color = c, b->hollow = hollow, b->stock = true;
            return static_cast<GdiObject*>(b);
        };
        auto pen = [](COLORREF c, int style) {
            auto* p = Track(new Pen);
            p->color = c, p->style = style, p->stock = true;
            return static_cast<GdiObject*>(p);
        };
        auto font = [](const wchar_t* face, int height, bool fixed) {
            auto* f = Track(new Font);
            f->logical.lfHeight = height;
            f->logical.lfWeight = 400;
            f->logical.lfPitchAndFamily = fixed ? FIXED_PITCH : 0;
            wcscpy(f->logical.lfFaceName, face);
            f->stock = true;
            return static_cast<GdiObject*>(f);
        };
        m[WHITE_BRUSH] = brush(RGB(255, 255, 255), false);
        m[LTGRAY_BRUSH] = brush(RGB(192, 192, 192), false);
        m[GRAY_BRUSH] = brush(RGB(128, 128, 128), false);
        m[BLACK_BRUSH] = brush(RGB(0, 0, 0), false);
        m[NULL_BRUSH] = brush(0, true);
        m[WHITE_PEN] = pen(RGB(255, 255, 255), PS_SOLID);
        m[BLACK_PEN] = pen(RGB(0, 0, 0), PS_SOLID);
        m[NULL_PEN] = pen(0, PS_NULL);
        m[ANSI_FIXED_FONT] = font(L"Courier New", -13, true);
        m[ANSI_VAR_FONT] = font(L"Tahoma", -11, false);
        m[SYSTEM_FONT] = font(L"Tahoma", -11, false);
        m[DEFAULT_GUI_FONT] = font(L"Tahoma", -11, false);
        auto* palette = Track(new Palette);
        palette->stock = true;
        m[DEFAULT_PALETTE] = palette;
        return m;
    }();
    auto it = stock.find(index);
    return it != stock.end() ? it->second : nullptr;
}

struct DcState
{
    Pen* pen = nullptr;
    Brush* brush = nullptr;
    Font* font = nullptr;
    Bitmap* bitmap = nullptr;
    COLORREF text = 0, background = RGB(255, 255, 255);
    int mode = OPAQUE;
    UINT align = 0;
    POINT position{};
    POINT origin{};
    POINT brushOrigin{};
    int stretch = BLACKONWHITE;
    RECT clip{-0x40000000, -0x40000000, 0x40000000, 0x40000000};
};
struct Dc
{
    HWND window = nullptr;
    void* surface = nullptr;
    bool memory = false;
    int printer = 0;
    DcState state;
    std::vector<DcState> saved;
    void* Target() const { return memory ? (state.bitmap != nullptr ? state.bitmap->surface : nullptr) : surface; }
};
struct DcSet
{
    std::set<Dc*> dcs;
    ~DcSet()
    {
        for (Dc* d : dcs)
            delete d;
    }
};
std::set<Dc*>& LiveDcs()
{
    static DcSet set;
    return set.dcs;
}
Dc* DcOf(HDC handle)
{
    auto* d = reinterpret_cast<Dc*>(handle);
    std::lock_guard<std::mutex> lock(ObjectLock());
    return LiveDcs().count(d) != 0 ? d : nullptr;
}
Dc* NewDc()
{
    auto* d = new Dc;
    d->state.pen = static_cast<Pen*>(Stock(BLACK_PEN));
    d->state.brush = static_cast<Brush*>(Stock(WHITE_BRUSH));
    d->state.font = static_cast<Font*>(Stock(SYSTEM_FONT));
    std::lock_guard<std::mutex> lock(ObjectLock());
    LiveDcs().insert(d);
    return d;
}
void FreeDc(Dc* d)
{
    {
        std::lock_guard<std::mutex> lock(ObjectLock());
        LiveDcs().erase(d);
    }
    delete d;
}

bool BrushColor(HBRUSH handle, COLORREF& color, bool* pattern = nullptr)
{
    const auto value = reinterpret_cast<uintptr_t>(handle);
    if (pattern != nullptr)
        *pattern = false;
    if ((value & ~uintptr_t(0xFFFFFF)) == SolidBrushTag)
    {
        color = static_cast<COLORREF>(value & 0xFFFFFF);
        return true;
    }
    if (value > 0 && value <= 31)
    {
        color = GetSysColor(static_cast<int>(value) - 1);
        return true;
    }
    GdiObject* o = ObjectOf(handle);
    if (o == nullptr || o->kind != Kind::Brush)
        return false;
    auto* b = static_cast<Brush*>(o);
    if (b->hollow)
        return false;
    color = b->color;
    if (pattern != nullptr)
        *pattern = b->pattern;
    return true;
}

SalFontSpec SpecOf(const Font* f)
{
    const LOGFONTW& l = f->logical;
    return SalFontSpec{l.lfFaceName, static_cast<int>(l.lfHeight), static_cast<int>(l.lfWeight), l.lfItalic != 0,
                       l.lfUnderline != 0, l.lfPitchAndFamily};
}
RECT OnSurface(const Dc* d, const RECT& r)
{
    const POINT& o = d->state.origin;
    return RECT{r.left + o.x, r.top + o.y, r.right + o.x, r.bottom + o.y};
}
const int32_t* ClipOf(const Dc* d, int32_t out[4])
{
    ToInts(d->state.clip, out);
    return out;
}
}

HDC GetDC(HWND window)
{
    const SalWindowServices* s = Services();
    if (s == nullptr)
        return nullptr;
    if (window == nullptr)
    {
        return reinterpret_cast<HDC>(NewDc());
    }
    int32_t r[4] = {};
    void* surface = s->windowSurface(window, r);
    Dc* d = NewDc();
    d->window = window;
    d->surface = surface;
    return reinterpret_cast<HDC>(d);
}
HDC GetWindowDC(HWND window) { return GetDC(window); }
int ReleaseDC(HWND window, HDC dc)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || d->memory)
        return 0;
    const SalWindowServices* s = Services();
    if (s != nullptr && window != nullptr && d->surface != nullptr)
        s->update(window);
    FreeDc(d);
    return 1;
}
HDC CreateCompatibleDC(HDC)
{
    Dc* d = NewDc();
    d->memory = true;
    return reinterpret_cast<HDC>(d);
}
BOOL DeleteDC(HDC dc)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return FALSE;
    FreeDc(d);
    return TRUE;
}
int SaveDC(HDC dc)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return 0;
    d->saved.push_back(d->state);
    return static_cast<int>(d->saved.size());
}
BOOL RestoreDC(HDC dc, int saved)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || d->saved.empty())
        return FALSE;
    size_t index = saved < 0 ? d->saved.size() + static_cast<size_t>(saved) : static_cast<size_t>(saved) - 1;
    if (index >= d->saved.size())
        return FALSE;
    d->state = d->saved[index];
    d->saved.resize(index);
    return TRUE;
}
HDC SalPosixPrinterDc(int printer)
{
    Dc* d = NewDc();
    d->printer = printer;
    return reinterpret_cast<HDC>(d);
}
int SalPosixPrinterOf(HDC dc)
{
    const Dc* d = DcOf(dc);
    return d != nullptr ? d->printer : 0;
}
int GetDeviceCaps(HDC dc, int index)
{
    if (const int printer = SalPosixPrinterOf(dc); printer != 0)
    {
        static const int order[] = {LOGPIXELSX, LOGPIXELSY, HORZRES, VERTRES, PHYSICALWIDTH, PHYSICALHEIGHT, PHYSICALOFFSETX, PHYSICALOFFSETY};
        const SalWindowServices* s = Services();
        int32_t caps[8] = {};
        const auto* found = std::find(std::begin(order), std::end(order), index);
        return found != std::end(order) && s != nullptr && s->printerCaps(printer, caps) != 0 ? caps[found - order] : 0;
    }
    switch (index)
    {
    case LOGPIXELSX:
    case LOGPIXELSY: return 96;
    case BITSPIXEL: return 32;
    case PLANES: return 1;
    case RASTERCAPS: return 0;
    default: return 0;
    }
}

HDC BeginPaint(HWND window, LPPAINTSTRUCT paint)
{
    if (paint != nullptr)
        memset(paint, 0, sizeof(*paint));
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return nullptr;
    int32_t r[4] = {};
    void* surface = IsOwnWindow(window) ? s->windowSurface(window, r) : s->beginPaint(window, r);
    if (surface == nullptr)
        return nullptr;
    Dc* d = NewDc();
    d->window = window;
    d->surface = surface;
    if (!IsOwnWindow(window))
        d->state.font = nullptr;
    HDC dc = reinterpret_cast<HDC>(d);
    if (paint != nullptr)
    {
        paint->hdc = dc;
        paint->rcPaint = RECT{r[0], r[1], r[2], r[3]};
        paint->fErase = TRUE;
    }
    if (IsOwnWindow(window))
        SendMessageW(window, WM_ERASEBKGND, reinterpret_cast<WPARAM>(dc), 0);
    return dc;
}
BOOL EndPaint(HWND, const PAINTSTRUCT* paint)
{
    if (paint != nullptr)
    {
        Dc* d = DcOf(paint->hdc);
        if (d != nullptr)
            FreeDc(d);
    }
    return TRUE;
}

HPEN CreatePen(int style, int width, COLORREF color)
{
    auto* p = Track(new Pen);
    p->style = style, p->width = width < 1 ? 1 : width, p->color = color;
    return reinterpret_cast<HPEN>(static_cast<GdiObject*>(p));
}
HBRUSH CreateSolidBrush(COLORREF color) { return reinterpret_cast<HBRUSH>(SolidBrushTag | (color & 0xFFFFFF)); }
HBRUSH CreateBrushIndirect(const LOGBRUSH* brush)
{
    if (brush == nullptr)
        return nullptr;
    if (brush->lbStyle == BS_NULL)
        return static_cast<HBRUSH>(GetStockObject(NULL_BRUSH));
    return CreateSolidBrush(brush->lbColor);
}
BOOL DrawEdge(HDC dc, LPRECT rect, UINT edge, UINT flags)
{
    if (rect == nullptr)
        return FALSE;
    RECT r = *rect;
    struct Layer
    {
        UINT bit;
        int lightTopLeft, darkBottomRight;
    };
    const Layer layers[] = {{BDR_RAISEDOUTER, COLOR_3DLIGHT, COLOR_3DDKSHADOW}, {BDR_SUNKENOUTER, COLOR_3DSHADOW, COLOR_3DHILIGHT},
                            {BDR_RAISEDINNER, COLOR_3DHILIGHT, COLOR_3DSHADOW}, {BDR_SUNKENINNER, COLOR_3DDKSHADOW, COLOR_3DLIGHT}};
    auto line = [dc](int l, int t, int rr, int b, int color) {
        if (rr <= l || b <= t)
            return;
        const RECT band{l, t, rr, b};
        HBRUSH brush = CreateSolidBrush(GetSysColor(color));
        FillRect(dc, &band, brush);
        DeleteObject(brush);
    };
    for (int outer = 0; outer < 2; ++outer)
    {
        const Layer* drawn = nullptr;
        for (int i = outer == 0 ? 0 : 2; i < (outer == 0 ? 2 : 4); ++i)
            if ((edge & layers[i].bit) != 0)
                drawn = &layers[i];
        if (drawn == nullptr)
            continue;
        const int light = (flags & BF_MONO) != 0 ? COLOR_WINDOWFRAME : drawn->lightTopLeft;
        const int dark = (flags & BF_MONO) != 0 ? COLOR_WINDOWFRAME : drawn->darkBottomRight;
        if (flags & BF_TOP)
            line(r.left, r.top, r.right - 1, r.top + 1, light);
        if (flags & BF_LEFT)
            line(r.left, r.top, r.left + 1, r.bottom - 1, light);
        if (flags & BF_RIGHT)
            line(r.right - 1, r.top, r.right, r.bottom, dark);
        if (flags & BF_BOTTOM)
            line(r.left, r.bottom - 1, r.right, r.bottom, dark);
        if (flags & BF_LEFT)
            ++r.left;
        if (flags & BF_TOP)
            ++r.top;
        if (flags & BF_RIGHT)
            --r.right;
        if (flags & BF_BOTTOM)
            --r.bottom;
    }
    if (flags & BF_MIDDLE)
        line(r.left, r.top, r.right, r.bottom, COLOR_3DFACE);
    if (flags & BF_ADJUST)
        *rect = r;
    return TRUE;
}
BOOL TrackMouseEvent(LPTRACKMOUSEEVENT track)
{
    const SalWindowServices* s = Services();
    if (track == nullptr || s == nullptr)
        return FALSE;
    if ((track->dwFlags & TME_LEAVE) != 0 && (track->dwFlags & TME_CANCEL) == 0)
        return s->trackLeave(track->hwndTrack) != 0 ? TRUE : FALSE;
    return TRUE;
}
LONG GetMessageTime() { return static_cast<LONG>(GetTickCount()); }
HBRUSH GetSysColorBrush(int index) { return reinterpret_cast<HBRUSH>(static_cast<uintptr_t>(index + 1)); }
HBRUSH CreatePatternBrush(HBITMAP bitmap)
{
    auto* b = Track(new Brush);
    b->pattern = true;
    if (GdiObject* o = ObjectOf(bitmap); o != nullptr && o->kind == Kind::Bitmap && static_cast<Bitmap*>(o)->rows.size() == 8)
    {
        std::copy_n(static_cast<Bitmap*>(o)->rows.begin(), 8, b->rows);
        b->hatched = true;
    }
    b->color = RGB(128, 128, 128);
    return reinterpret_cast<HBRUSH>(static_cast<GdiObject*>(b));
}
HFONT CreateFontIndirectW(const LOGFONTW* font)
{
    if (font == nullptr)
        return nullptr;
    auto* f = Track(new Font);
    f->logical = *font;
    return reinterpret_cast<HFONT>(static_cast<GdiObject*>(f));
}
HBITMAP CreateCompatibleBitmap(HDC, int cx, int cy)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || cx <= 0 || cy <= 0)
        return nullptr;
    auto* b = Track(new Bitmap);
    b->surface = s->createSurface(cx, cy);
    b->cx = cx, b->cy = cy;
    return reinterpret_cast<HBITMAP>(static_cast<GdiObject*>(b));
}
HBITMAP CreateDIBSection(HDC, const BITMAPINFO* info, UINT, void** bits, HANDLE, DWORD)
{
    const SalWindowServices* s = Services();
    if (bits != nullptr)
        *bits = nullptr;
    if (s == nullptr || info == nullptr || info->bmiHeader.biBitCount != 32 || info->bmiHeader.biCompression != BI_RGB ||
        info->bmiHeader.biWidth <= 0 || info->bmiHeader.biHeight == 0)
        return nullptr;
    const int cx = info->bmiHeader.biWidth;
    const int cy = info->bmiHeader.biHeight < 0 ? -info->bmiHeader.biHeight : info->bmiHeader.biHeight;
    auto* b = Track(new Bitmap);
    b->cx = cx, b->cy = cy;
    b->stride = cx * 4;
    b->bottomUp = info->bmiHeader.biHeight > 0;
    b->dib.assign(static_cast<size_t>(b->stride) * cy, 0);
    b->surface = b->bottomUp ? s->createSurface(cx, cy) : s->dibSurface(b->dib.data(), cx, cy, b->stride);
    if (bits != nullptr)
        *bits = b->dib.data();
    return reinterpret_cast<HBITMAP>(static_cast<GdiObject*>(b));
}
HBITMAP CreateBitmap(int cx, int cy, UINT planes, UINT bitsPerPixel, const void* bits)
{
    auto* b = Track(new Bitmap);
    b->cx = cx, b->cy = cy;
    if (cx == 8 && cy == 8 && planes == 1 && bitsPerPixel == 1 && bits != nullptr)
        for (int row = 0; row < 8; ++row)
            b->rows.push_back(static_cast<const std::uint8_t*>(bits)[row * 2]);
    return reinterpret_cast<HBITMAP>(static_cast<GdiObject*>(b));
}
HPALETTE CreatePalette(const LOGPALETTE* logical)
{
    auto* p = Track(new Palette);
    if (logical != nullptr)
        p->entries.assign(logical->palPalEntry, logical->palPalEntry + logical->palNumEntries);
    return reinterpret_cast<HPALETTE>(static_cast<GdiObject*>(p));
}
UINT SetPaletteEntries(HPALETTE palette, UINT start, UINT count, const PALETTEENTRY* entries)
{
    GdiObject* o = ObjectOf(palette);
    if (o == nullptr || o->kind != Kind::Palette || entries == nullptr)
        return 0;
    auto* p = static_cast<Palette*>(o);
    if (p->entries.size() < start + count)
        p->entries.resize(start + count);
    std::copy(entries, entries + count, p->entries.begin() + start);
    return count;
}
HPALETTE SelectPalette(HDC, HPALETTE palette, BOOL) { return palette; }
UINT RealizePalette(HDC) { return 0; }
HRGN CreateRectRgn(int left, int top, int right, int bottom)
{
    auto* r = Track(new Region);
    r->box = RECT{left, top, right, bottom};
    return reinterpret_cast<HRGN>(static_cast<GdiObject*>(r));
}
int CombineRgn(HRGN target, HRGN a, HRGN b, int mode)
{
    GdiObject* t = ObjectOf(target);
    GdiObject* x = ObjectOf(a);
    GdiObject* y = ObjectOf(b);
    if (t == nullptr || t->kind != Kind::Region || x == nullptr || x->kind != Kind::Region)
        return ERROR;
    RECT out = static_cast<Region*>(x)->box;
    if (mode != RGN_COPY && y != nullptr && y->kind == Kind::Region)
    {
        const RECT& other = static_cast<Region*>(y)->box;
        if (mode == RGN_AND)
            IntersectRect(&out, &out, &other);
        else if (mode == RGN_OR)
            UnionRect(&out, &out, &other);
    }
    static_cast<Region*>(t)->box = out;
    return IsRectEmpty(&out) ? NULLREGION : SIMPLEREGION;
}
HGDIOBJ GetStockObject(int index) { return Stock(index); }
BOOL DeleteObject(HGDIOBJ handle)
{
    GdiObject* o = ObjectOf(handle);
    if (o == nullptr)
        return handle != nullptr;
    if (o->stock)
        return TRUE;
    {
        std::lock_guard<std::mutex> lock(ObjectLock());
        LiveObjects().erase(o);
    }
    delete o;
    return TRUE;
}
HGDIOBJ SelectObject(HDC dc, HGDIOBJ handle)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || handle == nullptr)
        return nullptr;
    GdiObject* o = ObjectOf(handle);
    if (o == nullptr)
    {
        COLORREF color;
        if (!BrushColor(static_cast<HBRUSH>(handle), color))
            return nullptr;
        auto* b = Track(new Brush);
        b->color = color;
        GdiObject* before = d->state.brush;
        d->state.brush = b;
        return before;
    }
    GdiObject* before = nullptr;
    switch (o->kind)
    {
    case Kind::Pen: before = d->state.pen, d->state.pen = static_cast<Pen*>(o); break;
    case Kind::Brush: before = d->state.brush, d->state.brush = static_cast<Brush*>(o); break;
    case Kind::Font: before = d->state.font, d->state.font = static_cast<Font*>(o); break;
    case Kind::Bitmap: before = d->state.bitmap, d->state.bitmap = static_cast<Bitmap*>(o); break;
    case Kind::Region:
    {
        const RECT box = static_cast<Region*>(o)->box;
        d->state.clip = box;
        return reinterpret_cast<HGDIOBJ>(SIMPLEREGION);
    }
    case Kind::Palette: return o;
    case Kind::Icon: return nullptr;
    }
    return before != nullptr ? before : Stock(SYSTEM_FONT);
}
HGDIOBJ GetCurrentObject(HDC dc, UINT type)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return nullptr;
    switch (type)
    {
    case 1: return d->state.pen;
    case 2: return d->state.brush;
    case 6: return d->state.font;
    case 7: return d->state.bitmap;
    default: return nullptr;
    }
}
int GetObjectW(HANDLE handle, int size, LPVOID buffer)
{
    GdiObject* o = ObjectOf(handle);
    if (o == nullptr)
        return 0;
    if (o->kind == Kind::Font)
    {
        if (buffer == nullptr)
            return sizeof(LOGFONTW);
        if (size < static_cast<int>(sizeof(LOGFONTW)))
            return 0;
        memcpy(buffer, &static_cast<Font*>(o)->logical, sizeof(LOGFONTW));
        return sizeof(LOGFONTW);
    }
    if (o->kind == Kind::Bitmap)
    {
        if (buffer == nullptr)
            return sizeof(BITMAP);
        if (size < static_cast<int>(sizeof(BITMAP)))
            return 0;
        auto* b = static_cast<Bitmap*>(o);
        BITMAP bm{};
        bm.bmWidth = b->cx, bm.bmHeight = b->cy, bm.bmPlanes = 1, bm.bmBitsPixel = 32, bm.bmWidthBytes = b->cx * 4;
        memcpy(buffer, &bm, sizeof(bm));
        return sizeof(bm);
    }
    return 0;
}

COLORREF SetTextColor(HDC dc, COLORREF color)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return CLR_INVALID;
    const COLORREF before = d->state.text;
    d->state.text = color;
    return before;
}
COLORREF GetTextColor(HDC dc)
{
    Dc* d = DcOf(dc);
    return d != nullptr ? d->state.text : CLR_INVALID;
}
COLORREF SetBkColor(HDC dc, COLORREF color)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return CLR_INVALID;
    const COLORREF before = d->state.background;
    d->state.background = color;
    return before;
}
COLORREF GetBkColor(HDC dc)
{
    Dc* d = DcOf(dc);
    return d != nullptr ? d->state.background : CLR_INVALID;
}
int SetBkMode(HDC dc, int mode)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return 0;
    const int before = d->state.mode;
    d->state.mode = mode;
    return before;
}
int GetBkMode(HDC dc)
{
    Dc* d = DcOf(dc);
    return d != nullptr ? d->state.mode : 0;
}
UINT SetTextAlign(HDC dc, UINT align)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return 0;
    const UINT before = d->state.align;
    d->state.align = align;
    return before;
}
int SetStretchBltMode(HDC dc, int mode)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return 0;
    const int before = d->state.stretch;
    d->state.stretch = mode;
    return before;
}
BOOL SetViewportOrgEx(HDC dc, int x, int y, LPPOINT previous)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return FALSE;
    if (previous != nullptr)
        *previous = d->state.origin;
    d->state.origin = POINT{x, y};
    return TRUE;
}
BOOL GetViewportOrgEx(HDC dc, LPPOINT origin)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || origin == nullptr)
        return FALSE;
    *origin = d->state.origin;
    return TRUE;
}
BOOL SetBrushOrgEx(HDC dc, int x, int y, LPPOINT previous)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return FALSE;
    if (previous != nullptr)
        *previous = d->state.brushOrigin;
    d->state.brushOrigin = POINT{x, y};
    return TRUE;
}
int ExcludeClipRect(HDC dc, int left, int top, int right, int bottom)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return ERROR;
    const POINT& o = d->state.origin;
    left += o.x, right += o.x, top += o.y, bottom += o.y;
    RECT& c = d->state.clip;
    if (left <= c.left && right >= c.right)
    {
        if (top <= c.top && bottom > c.top)
            c.top = bottom;
        else if (bottom >= c.bottom && top < c.bottom)
            c.bottom = top;
    }
    else if (top <= c.top && bottom >= c.bottom)
    {
        if (left <= c.left && right > c.left)
            c.left = right;
        else if (right >= c.right && left < c.right)
            c.right = left;
    }
    return IsRectEmpty(&c) ? NULLREGION : SIMPLEREGION;
}
int IntersectClipRect(HDC dc, int left, int top, int right, int bottom)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return ERROR;
    const RECT r = OnSurface(d, RECT{left, top, right, bottom});
    if (!IntersectRect(&d->state.clip, &d->state.clip, &r))
        return NULLREGION;
    return SIMPLEREGION;
}
int SelectClipRgn(HDC dc, HRGN region)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return ERROR;
    GdiObject* o = ObjectOf(region);
    if (o == nullptr || o->kind != Kind::Region)
    {
        d->state.clip = DcState().clip;
        return SIMPLEREGION;
    }
    d->state.clip = static_cast<Region*>(o)->box;
    return SIMPLEREGION;
}
int GetClipBox(HDC dc, LPRECT rect)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || rect == nullptr)
        return ERROR;
    *rect = d->state.clip;
    if (d->window != nullptr)
    {
        RECT client{};
        GetClientRect(d->window, &client);
        IntersectRect(rect, rect, &client);
    }
    else if (d->memory && d->state.bitmap != nullptr)
    {
        const RECT all{0, 0, d->state.bitmap->cx, d->state.bitmap->cy};
        IntersectRect(rect, rect, &all);
    }
    OffsetRect(rect, -d->state.origin.x, -d->state.origin.y);
    return IsRectEmpty(rect) ? NULLREGION : SIMPLEREGION;
}

BOOL MoveToEx(HDC dc, int x, int y, LPPOINT previous)
{
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return FALSE;
    if (previous != nullptr)
        *previous = d->state.position;
    d->state.position = POINT{x, y};
    return TRUE;
}
BOOL LineTo(HDC dc, int x, int y)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr)
        return FALSE;
    const Pen* p = d->state.pen;
    if (p != nullptr && p->style != PS_NULL && d->Target() != nullptr)
    {
        int32_t clip[4];
        const POINT& o = d->state.origin;
        s->line(d->Target(), ClipOf(d, clip), d->state.position.x + o.x, d->state.position.y + o.y, x + o.x, y + o.y, p->color,
                p->width, p->style);
    }
    d->state.position = POINT{x, y};
    return TRUE;
}
int FillRect(HDC dc, const RECT* rect, HBRUSH brush)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || rect == nullptr || d->Target() == nullptr)
        return 0;
    COLORREF color;
    bool pattern = false;
    if (!BrushColor(brush, color, &pattern))
        return 0;
    int32_t r[4], clip[4];
    ToInts(OnSurface(d, *rect), r);
    if (pattern)
        if (const auto* b = static_cast<Brush*>(ObjectOf(brush)); b != nullptr && b->hatched)
            return s->fillPattern(d->Target(), ClipOf(d, clip), r, b->rows, d->state.brushOrigin.x, d->state.brushOrigin.y,
                                  d->state.text, d->state.background, 0);
    return s->fill(d->Target(), ClipOf(d, clip), r, color, 0);
}
int FrameRect(HDC dc, const RECT* rect, HBRUSH brush)
{
    if (rect == nullptr)
        return 0;
    const RECT edges[4] = {{rect->left, rect->top, rect->right, rect->top + 1},
                           {rect->left, rect->bottom - 1, rect->right, rect->bottom},
                           {rect->left, rect->top, rect->left + 1, rect->bottom},
                           {rect->right - 1, rect->top, rect->right, rect->bottom}};
    for (const RECT& e : edges)
        FillRect(dc, &e, brush);
    return 1;
}
BOOL InvertRect(HDC dc, const RECT* rect)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || rect == nullptr || d->Target() == nullptr)
        return FALSE;
    int32_t r[4], clip[4];
    ToInts(OnSurface(d, *rect), r);
    return s->fill(d->Target(), ClipOf(d, clip), r, 0, 1) != 0 ? TRUE : FALSE;
}
BOOL DrawFocusRect(HDC dc, const RECT* rect)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || rect == nullptr || d->Target() == nullptr || IsRectEmpty(rect))
        return FALSE;
    static const uint8_t dots[8] = {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55};
    const RECT r = OnSurface(d, *rect);
    int32_t clip[4];
    ClipOf(d, clip);
    const int32_t edges[4][4] = {{r.left, r.top, r.right, r.top + 1},
                                 {r.left, r.bottom - 1, r.right, r.bottom},
                                 {r.left, r.top + 1, r.left + 1, r.bottom - 1},
                                 {r.right - 1, r.top + 1, r.right, r.bottom - 1}};
    for (const auto& edge : edges)
        s->fillPattern(d->Target(), clip, edge, dots, 0, 0, 0, 0, 1);
    return TRUE;
}
int StretchDIBits(HDC dc, int x, int y, int cx, int cy, int sx, int sy, int scx, int scy, const void* bits,
                  const BITMAPINFO* info, UINT, DWORD rop)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || (d->Target() == nullptr && d->printer == 0) || bits == nullptr || info == nullptr || rop != SRCCOPY ||
        info->bmiHeader.biBitCount != 32 || info->bmiHeader.biCompression != BI_RGB || info->bmiHeader.biHeight == 0)
        return 0;
    const int width = info->bmiHeader.biWidth;
    const bool bottomUp = info->bmiHeader.biHeight > 0;
    const int height = bottomUp ? info->bmiHeader.biHeight : -info->bmiHeader.biHeight;
    const int stride = width * 4;
    const auto* first = static_cast<const std::uint8_t*>(bits);
    if (bottomUp)
    {
        first += static_cast<size_t>(stride) * static_cast<size_t>(height - 1);
        sy = height - sy - scy;
    }
    const int32_t target[4] = {x + d->state.origin.x, y + d->state.origin.y, cx, cy};
    const int32_t source[4] = {sx, sy, scx, scy};
    if (d->printer != 0)
        return !bottomUp && s->printPixels(d->printer, target, first, stride, width, height, source) != 0 ? height : GDI_ERROR;
    int32_t clip[4];
    return s->drawPixels(d->Target(), ClipOf(d, clip), target, first, bottomUp ? -stride : stride, width, height, source,
                         d->state.stretch == HALFTONE ? 1 : 0) != 0
               ? height
               : 0;
}
BOOL PatBlt(HDC dc, int x, int y, int cx, int cy, DWORD rop)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || d->Target() == nullptr)
        return FALSE;
    int32_t r[4], clip[4];
    ToInts(OnSurface(d, RECT{x, y, x + cx, y + cy}), r);
    if (rop == PATINVERT || rop == DSTINVERT)
        return s->fill(d->Target(), ClipOf(d, clip), r, 0, 1) != 0 ? TRUE : FALSE;
    const Brush* b = d->state.brush;
    if (b == nullptr || b->hollow)
        return TRUE;
    return s->fill(d->Target(), ClipOf(d, clip), r, b->color, 0) != 0 ? TRUE : FALSE;
}
BOOL Rectangle(HDC dc, int left, int top, int right, int bottom)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || d->Target() == nullptr)
        return FALSE;
    int32_t clip[4];
    ClipOf(d, clip);
    const POINT& o = d->state.origin;
    left += o.x, right += o.x, top += o.y, bottom += o.y;
    const Brush* b = d->state.brush;
    if (b != nullptr && !b->hollow)
    {
        const int32_t inside[4] = {left + 1, top + 1, right - 1, bottom - 1};
        s->fill(d->Target(), clip, inside, b->color, b->pattern ? 1 : 0);
    }
    const Pen* p = d->state.pen;
    if (p != nullptr && p->style != PS_NULL)
    {
        s->line(d->Target(), clip, left, top, right - 1, top, p->color, p->width, p->style);
        s->line(d->Target(), clip, right - 1, top, right - 1, bottom - 1, p->color, p->width, p->style);
        s->line(d->Target(), clip, right - 1, bottom - 1, left, bottom - 1, p->color, p->width, p->style);
        s->line(d->Target(), clip, left, bottom - 1, left, top, p->color, p->width, p->style);
    }
    return TRUE;
}
BOOL BitBlt(HDC dc, int x, int y, int cx, int cy, HDC source, int sx, int sy, DWORD rop)
{
    return StretchBlt(dc, x, y, cx, cy, source, sx, sy, cx, cy, rop);
}
BOOL StretchBlt(HDC dc, int x, int y, int cx, int cy, HDC source, int sx, int sy, int scx, int scy, DWORD rop)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || d->Target() == nullptr)
        return FALSE;
    int32_t clip[4];
    x += d->state.origin.x, y += d->state.origin.y;
    if (rop == BLACKNESS || rop == WHITENESS)
    {
        const int32_t r[4] = {x, y, x + cx, y + cy};
        return s->fill(d->Target(), ClipOf(d, clip), r, rop == BLACKNESS ? 0x000000u : 0xFFFFFFu, 0) != 0 ? TRUE : FALSE;
    }
    if (rop == DSTINVERT || rop == PATINVERT)
    {
        const int32_t r[4] = {x, y, x + cx, y + cy};
        return s->fill(d->Target(), ClipOf(d, clip), r, 0, 1) != 0 ? TRUE : FALSE;
    }
    Dc* from = DcOf(source);
    if (from == nullptr || from->Target() == nullptr)
        return FALSE;
    if (Bitmap* b = from->memory ? from->state.bitmap : nullptr; b != nullptr && !b->dib.empty())
        s->writeSurface(b->surface, b->dib.data(), b->stride, b->cx, b->cy, b->bottomUp ? 1 : 0);
    sx += from->state.origin.x, sy += from->state.origin.y;
    return s->blit(d->Target(), ClipOf(d, clip), x, y, cx, cy, from->Target(), sx, sy, scx, scy) != 0 ? TRUE : FALSE;
}

namespace
{
const Font* FontOfDc(const Dc* d) { return d->state.font != nullptr ? d->state.font : static_cast<Font*>(Stock(SYSTEM_FONT)); }
bool Measure(const Dc* d, LPCWSTR text, int length, std::vector<int32_t>* cumulative, int32_t metrics[6])
{
    const SalWindowServices* s = Services();
    if (s == nullptr)
        return false;
    const SalFontSpec spec = SpecOf(FontOfDc(d));
    int32_t m[6] = {};
    if (cumulative != nullptr)
        cumulative->assign(static_cast<size_t>(length > 0 ? length : 0), 0);
    const int ok = s->measure(&spec, text != nullptr ? text : L"", length,
                              cumulative != nullptr && length > 0 ? cumulative->data() : nullptr, metrics != nullptr ? metrics : m);
    return ok != 0;
}
}

BOOL GetTextMetricsW(HDC dc, LPTEXTMETRICW metrics)
{
    if (metrics == nullptr)
        return FALSE;
    memset(metrics, 0, sizeof(*metrics));
    Dc* d = DcOf(dc);
    if (d == nullptr)
        return FALSE;
    int32_t m[6] = {};
    if (!Measure(d, L"", 0, nullptr, m))
        return FALSE;
    const LOGFONTW& l = FontOfDc(d)->logical;
    metrics->tmHeight = m[0], metrics->tmAscent = m[1], metrics->tmDescent = m[2];
    metrics->tmAveCharWidth = m[3], metrics->tmMaxCharWidth = m[4], metrics->tmInternalLeading = m[5];
    metrics->tmWeight = l.lfWeight != 0 ? l.lfWeight : 400;
    metrics->tmItalic = l.lfItalic;
    metrics->tmUnderlined = l.lfUnderline;
    metrics->tmPitchAndFamily = static_cast<BYTE>((l.lfPitchAndFamily & 3) == FIXED_PITCH ? 0 : 1);
    metrics->tmFirstChar = 0x20, metrics->tmLastChar = 0xFFFC, metrics->tmDefaultChar = 0x1F, metrics->tmBreakChar = 0x20;
    metrics->tmCharSet = l.lfCharSet;
    metrics->tmDigitizedAspectX = metrics->tmDigitizedAspectY = 96;
    return TRUE;
}
BOOL GetTextExtentPoint32W(HDC dc, LPCWSTR text, int length, LPSIZE size)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || size == nullptr || length < 0)
        return FALSE;
    std::vector<int32_t> widths;
    int32_t m[6] = {};
    if (!Measure(d, text, length, &widths, m))
        return FALSE;
    size->cx = widths.empty() ? 0 : widths.back();
    size->cy = m[0];
    return TRUE;
}
BOOL GetTextExtentExPointW(HDC dc, LPCWSTR text, int length, int maxExtent, LPINT fit, LPINT dx, LPSIZE size)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || length < 0)
        return FALSE;
    std::vector<int32_t> widths;
    int32_t m[6] = {};
    if (!Measure(d, text, length, &widths, m))
        return FALSE;
    int n = 0;
    for (int i = 0; i < length; ++i)
    {
        if (dx != nullptr)
            dx[i] = widths[static_cast<size_t>(i)];
        if (fit != nullptr && widths[static_cast<size_t>(i)] <= maxExtent)
            n = i + 1;
    }
    if (fit != nullptr)
        *fit = n;
    if (size != nullptr)
    {
        size->cx = widths.empty() ? 0 : widths.back();
        size->cy = m[0];
    }
    return TRUE;
}
BOOL GetCharWidth32W(HDC dc, UINT first, UINT last, LPINT widths)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || widths == nullptr || last < first)
        return FALSE;
    for (UINT c = first; c <= last; ++c)
    {
        const wchar_t ch = static_cast<wchar_t>(c);
        std::vector<int32_t> w;
        if (!Measure(d, &ch, 1, &w, nullptr))
            return FALSE;
        widths[c - first] = w.empty() ? 0 : w[0];
    }
    return TRUE;
}
BOOL ExtTextOutW(HDC dc, int x, int y, UINT options, const RECT* rect, LPCWSTR text, UINT length, const INT* dx)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || d->Target() == nullptr)
        return FALSE;
    int32_t clip[4];
    ClipOf(d, clip);
    RECT placed{};
    if (rect != nullptr)
    {
        placed = OnSurface(d, *rect);
        rect = &placed;
    }
    x += d->state.origin.x, y += d->state.origin.y;
    if ((options & ETO_CLIPPED) != 0 && rect != nullptr)
    {
        RECT c = d->state.clip;
        IntersectRect(&c, &c, rect);
        ToInts(c, clip);
    }
    int32_t opaqueRect[4];
    const bool opaqueBox = (options & ETO_OPAQUE) != 0 && rect != nullptr;
    if (opaqueBox)
        ToInts(*rect, opaqueRect);
    if (d->state.font == nullptr && !IsOwnWindow(d->window))
    {
        if (opaqueBox)
            s->fillRect(d->surface, opaqueRect, d->state.background);
        if (text == nullptr || length == 0)
            return TRUE;
        int32_t r[4] = {x, y, rect != nullptr ? rect->right : x + 0x10000, rect != nullptr ? rect->bottom : y + 0x10000};
        s->drawText(d->surface, text, static_cast<int>(length), r, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX, d->state.text, 1,
                    d->state.background);
        return TRUE;
    }
    std::vector<int32_t> advances;
    if (dx != nullptr)
        advances.assign(dx, dx + length);
    const SalFontSpec spec = SpecOf(FontOfDc(d));
    const bool opaque = d->state.mode == OPAQUE || opaqueBox;
    s->text(d->Target(), clip, &spec, x, y, text != nullptr ? text : L"", static_cast<int>(length),
            dx != nullptr ? advances.data() : nullptr, d->state.text, opaque ? 1 : 0, d->state.background,
            opaqueBox ? opaqueRect : nullptr);
    if ((d->state.align & 1) != 0)
    {
        std::vector<int32_t> w;
        Measure(d, text, static_cast<int>(length), &w, nullptr);
        d->state.position.x = x - d->state.origin.x + (w.empty() ? 0 : w.back());
    }
    return TRUE;
}
BOOL TextOutW(HDC dc, int x, int y, LPCWSTR text, int length)
{
    return ExtTextOutW(dc, x, y, 0, nullptr, text, length < 0 ? 0u : static_cast<UINT>(length), nullptr);
}
BOOL PolyTextOutW(HDC dc, const POLYTEXTW* texts, int count)
{
    if (texts == nullptr)
        return FALSE;
    for (int i = 0; i < count; ++i)
    {
        const POLYTEXTW& t = texts[i];
        if (!ExtTextOutW(dc, t.x, t.y, t.uiFlags, (t.uiFlags & (ETO_CLIPPED | ETO_OPAQUE)) != 0 ? &t.rcl : nullptr, t.lpstr,
                         t.n, t.pdx))
            return FALSE;
    }
    return TRUE;
}
int DrawTextW(HDC dc, LPCWSTR text, int length, LPRECT rect, UINT format)
{
    return DrawTextExW(dc, const_cast<LPWSTR>(text), length, rect, format, nullptr);
}
int DrawTextExW(HDC dc, LPWSTR text, int length, LPRECT rect, UINT format, LPDRAWTEXTPARAMS)
{
    Dc* d = DcOf(dc);
    const SalWindowServices* s = Services();
    if (d == nullptr || s == nullptr || text == nullptr || rect == nullptr)
        return 0;
    if (length < 0)
        length = static_cast<int>(wcslen(text));
    if (d->state.font == nullptr && !IsOwnWindow(d->window))
    {
        int32_t r[4];
        ToInts(OnSurface(d, *rect), r);
        return s->drawText(d->surface, text, length, r, format, d->state.text, d->state.mode == TRANSPARENT ? 1 : 0,
                           d->state.background);
    }
    std::wstring line(text, static_cast<size_t>(length));
    if ((format & DT_NOPREFIX) == 0)
    {
        std::wstring plain;
        for (size_t i = 0; i < line.size(); ++i)
        {
            if (line[i] == L'&' && i + 1 < line.size())
                ++i;
            plain += line[i];
        }
        line = plain;
    }
    std::vector<int32_t> widths;
    int32_t m[6] = {};
    if (!Measure(d, line.c_str(), static_cast<int>(line.size()), &widths, m))
        return 0;
    int width = widths.empty() ? 0 : widths.back();
    if ((format & (DT_END_ELLIPSIS | DT_PATH_ELLIPSIS)) != 0 && width > rect->right - rect->left)
    {
        if ((format & DT_PATH_ELLIPSIS) != 0)
        {
            std::vector<wchar_t> buffer(line.begin(), line.end());
            buffer.push_back(0);
            PathCompactPathW(dc, buffer.data(), static_cast<UINT>(rect->right - rect->left));
            line = buffer.data();
        }
        else
        {
            std::vector<int32_t> dots;
            Measure(d, L"...", 3, &dots, nullptr);
            const int room = rect->right - rect->left - (dots.empty() ? 0 : dots.back());
            size_t n = 0;
            while (n < widths.size() && widths[n] <= room)
                ++n;
            line = line.substr(0, n) + L"...";
        }
        if ((format & DT_MODIFYSTRING) != 0)
            wcsncpy(text, line.c_str(), static_cast<size_t>(length));
        Measure(d, line.c_str(), static_cast<int>(line.size()), &widths, m);
        width = widths.empty() ? 0 : widths.back();
    }
    if ((format & DT_CALCRECT) != 0)
    {
        rect->right = rect->left + width;
        rect->bottom = rect->top + m[0];
        return m[0];
    }
    const int x = (format & DT_RIGHT) != 0 ? rect->right - width : (format & DT_CENTER) != 0 ? rect->left + (rect->right - rect->left - width) / 2
                                                                                             : rect->left;
    const int y = (format & DT_BOTTOM) != 0 ? rect->bottom - m[0] : (format & DT_VCENTER) != 0 ? rect->top + (rect->bottom - rect->top) / 2 - m[0] / 2
                                                                                              : rect->top;
    ExtTextOutW(dc, x, y, (format & DT_NOCLIP) != 0 ? 0 : ETO_CLIPPED, rect, line.c_str(), static_cast<UINT>(line.size()), nullptr);
    return m[0];
}
BOOL PathCompactPathW(HDC dc, LPWSTR path, UINT width)
{
    Dc* d = DcOf(dc);
    if (d == nullptr || path == nullptr)
        return FALSE;
    std::wstring text = path;
    std::vector<int32_t> widths;
    Measure(d, text.c_str(), static_cast<int>(text.size()), &widths, nullptr);
    if (widths.empty() || widths.back() <= static_cast<int32_t>(width))
        return TRUE;
    const size_t slash = text.find_last_of(L"\\/");
    const std::wstring tail = slash != std::wstring::npos ? text.substr(slash) : text;
    for (size_t keep = slash != std::wstring::npos ? slash : 0; keep > 0; --keep)
    {
        const std::wstring candidate = text.substr(0, keep) + L"..." + tail;
        Measure(d, candidate.c_str(), static_cast<int>(candidate.size()), &widths, nullptr);
        if (!widths.empty() && widths.back() <= static_cast<int32_t>(width))
        {
            wcscpy(path, candidate.c_str());
            return TRUE;
        }
    }
    const std::wstring shortest = L"..." + tail;
    wcsncpy(path, shortest.c_str(), text.size());
    path[text.size()] = 0;
    return TRUE;
}

DWORD CheckMenuItem(HMENU menu, UINT item, UINT flags)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || menu == nullptr)
        return static_cast<DWORD>(-1);
    const int before = s->menuState(menu, item, (flags & MF_BYPOSITION) != 0, 0, 0);
    if (before < 0)
        return static_cast<DWORD>(-1);
    const UINT state = (static_cast<UINT>(before) & ~MFS_CHECKED) | ((flags & MF_CHECKED) != 0 ? MFS_CHECKED : 0);
    s->menuState(menu, item, (flags & MF_BYPOSITION) != 0, 1, state);
    return (static_cast<UINT>(before) & MFS_CHECKED) != 0 ? MF_CHECKED : MF_UNCHECKED;
}
BOOL CheckMenuRadioItem(HMENU menu, UINT first, UINT last, UINT check, UINT flags)
{
    if (menu == nullptr || first > last || check < first || check > last)
        return FALSE;
    const UINT by = flags & MF_BYPOSITION;
    for (UINT item = first; item <= last; ++item)
        CheckMenuItem(menu, item, by | (item == check ? MF_CHECKED : MF_UNCHECKED));
    return TRUE;
}
BOOL DestroyAcceleratorTable(HACCEL) { return TRUE; }
UINT GetMenuState(HMENU menu, UINT item, UINT flags)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || menu == nullptr)
        return static_cast<UINT>(-1);
    const int state = s->menuState(menu, item, (flags & MF_BYPOSITION) != 0, 0, 0);
    return state < 0 ? static_cast<UINT>(-1) : static_cast<UINT>(state);
}
int GetMenuStringW(HMENU menu, UINT item, LPWSTR text, int size, UINT flags)
{
    const auto* s = Services();
    if (s)
        return s->menuText(menu, item, (flags & MF_BYPOSITION) != 0, text, size);
    if (text != nullptr && size > 0)
        text[0] = 0;
    return 0;
}
BOOL ModifyMenuW(HMENU, UINT, UINT, UINT_PTR, LPCWSTR) { return FALSE; }
BOOL TrackPopupMenu(HMENU menu, UINT flags, int x, int y, int, HWND window, const RECT*)
{
    return TrackPopupMenuEx(menu, flags, x, y, window, nullptr);
}

HIMAGELIST ImageList_Create(int cx, int cy, UINT flags, int, int)
{
    auto* list = new SalImageList{};
    list->cx = cx, list->cy = cy;
    list->hasMask = (flags & ILC_MASK) != 0 ? 1 : 0;
    return reinterpret_cast<HIMAGELIST>(list);
}
BOOL ImageList_Destroy(HIMAGELIST handle)
{
    auto* list = reinterpret_cast<SalImageList*>(handle);
    if (list == nullptr)
        return FALSE;
    const SalWindowServices* s = Services();
    if (s != nullptr && list->surface != nullptr)
        s->destroySurface(list->surface);
    delete list;
    return TRUE;
}
int ImageList_AddMasked(HIMAGELIST handle, HBITMAP bitmap, COLORREF mask)
{
    auto* list = reinterpret_cast<SalImageList*>(handle);
    const SalWindowServices* s = Services();
    GdiObject* o = ObjectOf(bitmap);
    if (list == nullptr || s == nullptr || o == nullptr || o->kind != Kind::Bitmap || list->cx <= 0 || list->cy <= 0)
        return -1;
    auto* b = static_cast<Bitmap*>(o);
    if (b->surface == nullptr)
        return -1;
    const int added = std::max(1, b->cx / list->cx);
    const int first = list->count;
    void* grown = list->alpha != 0 ? s->alphaSurface((list->count + added) * list->cx, list->cy)
                                   : s->createSurface((list->count + added) * list->cx, list->cy);
    if (list->surface != nullptr)
    {
        s->blit(grown, nullptr, 0, 0, list->count * list->cx, list->cy, list->surface, 0, 0, list->count * list->cx, list->cy);
        s->destroySurface(list->surface);
    }
    s->blit(grown, nullptr, first * list->cx, 0, added * list->cx, list->cy, b->surface, 0, 0, added * list->cx, list->cy);
    list->surface = grown;
    list->count += added;
    list->mask = mask;
    list->hasMask = 1;
    return first;
}

BOOL SalPosixGrayscaleAndMaskBitmaps(HBITMAP source, COLORREF transparent, HBITMAP& gray, HBITMAP& mask)
{
    gray = mask = nullptr;
    const SalWindowServices* s = Services();
    GdiObject* o = ObjectOf(source);
    if (s == nullptr || o == nullptr || o->kind != Kind::Bitmap)
        return FALSE;
    auto* from = static_cast<Bitmap*>(o);
    if (from->surface == nullptr)
        return FALSE;
    if (!from->dib.empty())
        s->writeSurface(from->surface, from->dib.data(), from->stride, from->cx, from->cy, from->bottomUp ? 1 : 0);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = from->cx;
    info.bmiHeader.biHeight = -from->cy;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *grayBits = nullptr, *maskBits = nullptr;
    gray = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &grayBits, nullptr, 0);
    mask = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &maskBits, nullptr, 0);
    if (gray == nullptr || mask == nullptr || s->readSurface(from->surface, grayBits, from->cx * 4, from->cx, from->cy) == 0)
    {
        DeleteObject(gray);
        DeleteObject(mask);
        gray = mask = nullptr;
        return FALSE;
    }
    auto* pixels = static_cast<std::uint32_t*>(grayBits);
    auto* holes = static_cast<std::uint32_t*>(maskBits);
    for (size_t i = 0; i < static_cast<size_t>(from->cx) * static_cast<size_t>(from->cy); ++i)
    {
        const std::uint32_t r = (pixels[i] >> 16) & 0xFF, g = (pixels[i] >> 8) & 0xFF, b = pixels[i] & 0xFF;
        const bool hole = RGB(r, g, b) == transparent;
        holes[i] = hole ? 0xFFFFFFFFu : 0xFF000000u;
        const std::uint32_t level = std::min<std::uint32_t>(255, (55 * r + 183 * g + 19 * b) / 255);
        pixels[i] = 0xFF000000u | (hole ? pixels[i] & 0xFFFFFF : level * 0x010101u);
    }
    return TRUE;
}
int ImageList_Add(HIMAGELIST handle, HBITMAP bitmap, HBITMAP mask)
{
    auto* list = reinterpret_cast<SalImageList*>(handle);
    const SalWindowServices* s = Services();
    GdiObject* o = ObjectOf(bitmap);
    if (list == nullptr || s == nullptr || o == nullptr || o->kind != Kind::Bitmap || list->cx <= 0 || list->cy <= 0)
        return -1;
    auto pixelsOf = [s](Bitmap* b, std::vector<std::uint32_t>& pixels) {
        if (!b->dib.empty())
            s->writeSurface(b->surface, b->dib.data(), b->stride, b->cx, b->cy, b->bottomUp ? 1 : 0);
        pixels.assign(static_cast<size_t>(b->cx) * static_cast<size_t>(b->cy), 0);
        return b->surface != nullptr && s->readSurface(b->surface, pixels.data(), b->cx * 4, b->cx, b->cy) != 0;
    };
    auto* image = static_cast<Bitmap*>(o);
    std::vector<std::uint32_t> pixels, holes;
    if (!pixelsOf(image, pixels))
        return -1;
    GdiObject* m = ObjectOf(mask);
    auto* cover = m != nullptr && m->kind == Kind::Bitmap ? static_cast<Bitmap*>(m) : nullptr;
    const bool masked = cover != nullptr && cover->cx == image->cx && cover->cy == image->cy && pixelsOf(cover, holes);
    for (size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = masked && (holes[i] & 0xFFFFFF) != 0 ? 0 : pixels[i] | 0xFF000000u;
    const int count = std::max(1, image->cx / list->cx);
    const int first = list->count;
    void* grown = s->alphaSurface((list->count + count) * list->cx, list->cy);
    if (list->surface != nullptr)
    {
        s->blit(grown, nullptr, 0, 0, list->count * list->cx, list->cy, list->surface, 0, 0, list->count * list->cx, list->cy);
        s->destroySurface(list->surface);
    }
    s->writeAlpha(grown, first * list->cx, 0, pixels.data(), image->cx * 4, image->cx, std::min(image->cy, list->cy));
    list->surface = grown;
    list->count += count;
    list->alpha = 1;
    return first;
}

namespace
{
std::wstring ResourceFile(HINSTANCE module, const wchar_t* type, LPCWSTR name, const wchar_t* extension)
{
    const auto id = reinterpret_cast<ULONG_PTR>(name);
    if (id > 0xFFFF)
        return std::wstring();
    wchar_t path[4096];
    const DWORD n = GetModuleFileNameW(reinterpret_cast<HMODULE>(module), path, 4096);
    if (n == 0 || n >= 4096)
        return std::wstring();
    std::wstring folder(path, n);
    const size_t slash = folder.find_last_of(L'/');
    folder = slash != std::wstring::npos ? folder.substr(0, slash) : L".";
    return folder + L"/res/" + type + L"-" + std::to_wstring(id) + extension;
}
constexpr uintptr_t CursorTag = uintptr_t(1) << 41;
}
namespace
{
HICON LoadIconSized(HINSTANCE module, LPCWSTR name, int size, bool shared);
}
HANDLE LoadImageW(HINSTANCE module, LPCWSTR name, UINT type, int cx, int, UINT flags)
{
    const SalWindowServices* s = Services();
    if (s != nullptr && type == IMAGE_ICON)
        return reinterpret_cast<HANDLE>(LoadIconSized(module, name, cx > 0 ? cx : GetSystemMetrics(SM_CXICON), (flags & LR_SHARED) != 0));
    if (s == nullptr || type != IMAGE_BITMAP)
        return nullptr;
    const std::wstring file = ResourceFile(module, L"bitmap", name, L".bmp");
    int32_t size[2] = {};
    void* surface = file.empty() ? nullptr : s->loadImage(file.c_str(), size);
    if (surface == nullptr)
    {
        SetLastError(ERROR_RESOURCE_NAME_NOT_FOUND);
        return nullptr;
    }
    auto* b = Track(new Bitmap);
    b->surface = surface;
    b->cx = size[0], b->cy = size[1];
    return reinterpret_cast<HANDLE>(static_cast<GdiObject*>(b));
}
HBITMAP LoadBitmapW(HINSTANCE module, LPCWSTR name) { return static_cast<HBITMAP>(LoadImageW(module, name, IMAGE_BITMAP, 0, 0, 0)); }
HCURSOR LoadCursorW(HINSTANCE module, LPCWSTR name)
{
    const auto id = reinterpret_cast<ULONG_PTR>(name);
    if (module == nullptr && id <= 0xFFFF)
        return reinterpret_cast<HCURSOR>(CursorTag | id);
    const SalWindowServices* s = Services();
    const std::wstring file = ResourceFile(module, L"cursor", name, L".cur");
    const int shape = s != nullptr && !file.empty() ? s->loadCursor(file.c_str()) : 0;
    return reinterpret_cast<HCURSOR>(CursorTag | static_cast<uint16_t>(shape != 0 ? shape : 32512));
}
HCURSOR SetCursor(HCURSOR cursor)
{
    static HCURSOR current = nullptr;
    const SalWindowServices* s = Services();
    const HCURSOR before = current;
    current = cursor;
    const auto value = reinterpret_cast<uintptr_t>(cursor);
    if (s != nullptr && (value & ~uintptr_t(0xFFFF)) == CursorTag)
        s->setCursor(nullptr, static_cast<int16_t>(value & 0xFFFF));
    else if (s != nullptr && cursor == nullptr)
        s->setCursor(nullptr, 0);
    return before;
}

BOOL ChooseColorW(LPCHOOSECOLORW choose)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || choose == nullptr)
        return FALSE;
    uint32_t color = (choose->Flags & CC_RGBINIT) != 0 ? static_cast<uint32_t>(choose->rgbResult) : 0;
    if (s->chooseColor(choose->hwndOwner, &color) == 0)
        return FALSE;
    choose->rgbResult = static_cast<COLORREF>(color);
    return TRUE;
}
BOOL ChooseFontW(LPCHOOSEFONTW choose)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || choose == nullptr || choose->lpLogFont == nullptr)
        return FALSE;
    LOGFONTW& lf = *choose->lpLogFont;
    wchar_t face[32] = {};
    if ((choose->Flags & CF_INITTOLOGFONTSTRUCT) != 0)
        wcsncpy(face, lf.lfFaceName, 31);
    int32_t height = (choose->Flags & CF_INITTOLOGFONTSTRUCT) != 0 ? lf.lfHeight : 0;
    int32_t weight = lf.lfWeight, italic = lf.lfItalic, points = 0;
    if (s->chooseFont(choose->hwndOwner, face, &height, &weight, &italic, (choose->Flags & CF_FIXEDPITCHONLY) != 0 ? 1 : 0,
                      &points) == 0)
        return FALSE;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    lf.lfFaceName[LF_FACESIZE - 1] = 0;
    lf.lfHeight = height;
    lf.lfWeight = weight;
    lf.lfItalic = static_cast<BYTE>(italic);
    choose->iPointSize = points;
    return TRUE;
}

namespace
{
struct TemplateRef
{
    uint32_t magic;
    HINSTANCE module;
    int id;
};
constexpr uint32_t TemplateMagic = 0x53414C54;
}
const DLGTEMPLATE* SalDialogTemplate(HINSTANCE module, int id)
{
    static std::mutex lock;
    static std::map<std::pair<HINSTANCE, int>, std::unique_ptr<TemplateRef>> refs;
    std::lock_guard<std::mutex> guard(lock);
    std::unique_ptr<TemplateRef>& ref = refs[{module, id}];
    if (!ref)
        ref.reset(new TemplateRef{TemplateMagic, module, id});
    return reinterpret_cast<const DLGTEMPLATE*>(ref.get());
}
bool SalPosixTemplateOf(const void* templ, HINSTANCE& module, int& id)
{
    const auto* ref = static_cast<const TemplateRef*>(templ);
    if (ref == nullptr || ref->magic != TemplateMagic)
        return false;
    module = ref->module, id = ref->id;
    return true;
}
HPROPSHEETPAGE CreatePropertySheetPageW(LPCPROPSHEETPAGEW page)
{
    return page != nullptr ? reinterpret_cast<HPROPSHEETPAGE>(new PROPSHEETPAGEW(*page)) : nullptr;
}
INT_PTR PropertySheetW(LPCPROPSHEETHEADERW header)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || header == nullptr || header->nPages == 0)
        return -1;
    const bool records = (header->dwFlags & PSH_PROPSHEETPAGE) != 0;
    std::vector<const PROPSHEETPAGEW*> made;
    std::vector<SalSheetPage> pages;
    for (UINT i = 0; i < header->nPages; ++i)
    {
        const PROPSHEETPAGEW* page = records ? &header->ppsp[i] : reinterpret_cast<const PROPSHEETPAGEW*>(header->phpage[i]);
        if (page == nullptr)
            return -1;
        if (!records)
            made.push_back(page);
        SalSheetPage p{};
        if ((page->dwFlags & PSP_DLGINDIRECT) != 0)
        {
            const auto* ref = reinterpret_cast<const TemplateRef*>(page->pResource);
            if (ref == nullptr || ref->magic != TemplateMagic)
                return -1;
            p.module = ref->module, p.resId = ref->id;
        }
        else
            p.module = page->hInstance, p.resId = static_cast<int>(reinterpret_cast<uintptr_t>(page->pszTemplate));
        p.proc = reinterpret_cast<SalWindowProc>(page->pfnDlgProc);
        p.param = reinterpret_cast<intptr_t>(page);
        p.title = (page->dwFlags & PSP_USETITLE) != 0 ? page->pszTitle : nullptr;
        pages.push_back(p);
    }
    using Callback = int (*)(void*, uint32_t, intptr_t);
    const Callback callback = (header->dwFlags & PSH_USECALLBACK) != 0 ? reinterpret_cast<Callback>(header->pfnCallback) : nullptr;
    const INT_PTR result = s->propertySheet(header->hwndParent, header->pszCaption, pages.data(), static_cast<int>(pages.size()),
                                            static_cast<int>(header->nStartPage), header->dwFlags, callback);
    for (const PROPSHEETPAGEW* page : made)
        delete page;
    return result;
}
HANDLE OpenEventA(DWORD, BOOL, LPCSTR)
{
    SetLastError(ERROR_FILE_NOT_FOUND);
    return nullptr;
}

BOOL GetStringTypeW(DWORD infoType, LPCWSTR text, int length, LPWORD types)
{
    if (text == nullptr || types == nullptr || infoType != CT_CTYPE3)
        return FALSE;
    if (length < 0)
        length = static_cast<int>(wcslen(text)) + 1;
    for (int i = 0; i < length; ++i)
    {
        const wchar_t c = text[i];
        WORD t = 0;
        const bool combining = (c >= 0x0300 && c <= 0x036F) || (c >= 0x0483 && c <= 0x0489) || (c >= 0x0591 && c <= 0x05BD) ||
                               (c >= 0x0610 && c <= 0x061A) || (c >= 0x064B && c <= 0x065F) || c == 0x0670 ||
                               (c >= 0x06D6 && c <= 0x06ED) || (c >= 0x0900 && c <= 0x0903) || (c >= 0x093A && c <= 0x094F) ||
                               (c >= 0x1AB0 && c <= 0x1AFF) || (c >= 0x1DC0 && c <= 0x1DFF) || (c >= 0x20D0 && c <= 0x20FF) ||
                               (c >= 0xFE20 && c <= 0xFE2F);
        if (combining)
            t |= C3_NONSPACING | C3_DIACRITIC;
        if ((c >= 0x064B && c <= 0x0652) || (c >= 0x093E && c <= 0x094C))
            t |= C3_VOWELMARK;
        if (std::iswpunct(c) != 0)
            t |= C3_SYMBOL;
        types[i] = t;
    }
    return TRUE;
}

DWORD GetSysColor(int index)
{
    const SalWindowServices* s = Services();
    return s != nullptr ? s->sysColor(index) : 0;
}
namespace
{
HICON IconOf(void* surface, const int32_t size[2])
{
    if (surface == nullptr)
        return nullptr;
    auto* icon = Track(new Icon);
    icon->surface = surface;
    icon->cx = size[0], icon->cy = size[1];
    return reinterpret_cast<HICON>(static_cast<GdiObject*>(icon));
}
Icon* IconObject(HICON handle)
{
    GdiObject* o = ObjectOf(reinterpret_cast<HGDIOBJ>(handle));
    return o != nullptr && o->kind == Kind::Icon ? static_cast<Icon*>(o) : nullptr;
}
std::mutex& SharedIconLock()
{
    static sal_sync_detail::Undestroyed<std::mutex> lock;
    return lock.Value;
}
std::map<std::pair<std::wstring, int>, HICON>& SharedIcons()
{
    static std::map<std::pair<std::wstring, int>, HICON> icons;
    return icons;
}
template <class Load>
HICON SharedIcon(const std::wstring& from, int size, Load load)
{
    std::lock_guard<std::mutex> hold(SharedIconLock());
    HICON& icon = SharedIcons()[{from, size}];
    if (icon == nullptr)
    {
        icon = load();
        if (icon != nullptr)
            IconObject(icon)->stock = true;
    }
    return icon;
}
HICON LoadIconSized(HINSTANCE module, LPCWSTR name, int size, bool shared)
{
    const SalWindowServices* s = Services();
    if (s == nullptr)
        return nullptr;
    int32_t got[2] = {};
    if (module == nullptr)
    {
        if (!IS_INTRESOURCE(name))
            return nullptr;
        const int id = static_cast<int>(reinterpret_cast<ULONG_PTR>(name));
        return SharedIcon(std::to_wstring(id), size, [&] { return IconOf(s->systemIcon(id, size, got), got); });
    }
    const std::wstring file = ResourceFile(module, L"icon", name, L".ico");
    if (file.empty())
        return nullptr;
    const auto load = [&] { return IconOf(s->iconFile(file.c_str(), size, got), got); };
    return shared ? SharedIcon(file, size, load) : load();
}
}
extern "C" __attribute__((visibility("default"))) void SalPosixModuleUnloading()
{
    if (SalPosixModulePinned)
        return;
    {
        std::lock_guard<std::mutex> hold(SharedIconLock());
        SharedIcons().clear();
    }
    std::vector<GdiObject*> pictures;
    {
        std::lock_guard<std::mutex> lock(ObjectLock());
        auto& objects = LiveObjects();
        for (auto it = objects.begin(); it != objects.end();)
        {
            const bool picture = (*it)->kind == Kind::Icon || ((*it)->kind == Kind::Bitmap && !(*it)->stock);
            if (picture)
                pictures.push_back(*it);
            it = picture ? objects.erase(it) : std::next(it);
        }
    }
    for (GdiObject* picture : pictures)
        delete picture;
}
HICON LoadIconW(HINSTANCE module, LPCWSTR name) { return LoadIconSized(module, name, GetSystemMetrics(SM_CXICON), true); }
UINT ExtractIconExW(LPCWSTR, int, HICON*, HICON*, UINT) { return 0; }
BOOL DrawIconEx(HDC dc, int x, int y, HICON handle, int cx, int cy, UINT, HBRUSH, UINT)
{
    Dc* d = DcOf(dc);
    Icon* icon = IconObject(handle);
    const SalWindowServices* s = Services();
    if (d == nullptr || icon == nullptr || s == nullptr || d->Target() == nullptr)
        return FALSE;
    int32_t clip[4];
    return s->blit(d->Target(), ClipOf(d, clip), x + d->state.origin.x, y + d->state.origin.y, cx > 0 ? cx : icon->cx, cy > 0 ? cy : icon->cy, icon->surface, 0, 0, icon->cx,
                   icon->cy) != 0
               ? TRUE
               : FALSE;
}
BOOL DrawIcon(HDC dc, int x, int y, HICON icon) { return DrawIconEx(dc, x, y, icon, 0, 0, 0, nullptr, DI_NORMAL); }
BOOL DestroyIcon(HICON handle)
{
    Icon* icon = IconObject(handle);
    if (icon == nullptr)
        return handle != nullptr;
    if (icon->stock)
        return TRUE;
    {
        std::lock_guard<std::mutex> lock(ObjectLock());
        if (LiveObjects().erase(icon) == 0)
            return TRUE;
    }
    delete icon;
    return TRUE;
}
HICON SalPosixFileIcon(LPCWSTR path, int directory, int size)
{
    const SalWindowServices* s = Services();
    int32_t got[2] = {};
    return s != nullptr && path != nullptr ? IconOf(s->fileIcon(path, directory, size, got), got) : nullptr;
}
int ImageList_ReplaceIcon(HIMAGELIST handle, int index, HICON icon)
{
    auto* list = reinterpret_cast<SalImageList*>(handle);
    const SalWindowServices* s = Services();
    Icon* i = IconObject(icon);
    if (list == nullptr || s == nullptr || i == nullptr || index < -1 || index >= list->count || list->cx <= 0 || list->cy <= 0)
        return -1;
    if (index >= 0)
    {
        void* fresh = s->alphaSurface(list->count * list->cx, list->cy);
        if (index > 0)
            s->blit(fresh, nullptr, 0, 0, index * list->cx, list->cy, list->surface, 0, 0, index * list->cx, list->cy);
        const int after = list->count - index - 1;
        if (after > 0)
            s->blit(fresh, nullptr, (index + 1) * list->cx, 0, after * list->cx, list->cy, list->surface, (index + 1) * list->cx, 0,
                    after * list->cx, list->cy);
        s->blit(fresh, nullptr, index * list->cx, 0, list->cx, list->cy, i->surface, 0, 0, i->cx, i->cy);
        s->destroySurface(list->surface);
        list->surface = fresh;
        list->alpha = 1;
        return index;
    }
    void* grown = s->alphaSurface((list->count + 1) * list->cx, list->cy);
    if (list->surface != nullptr)
    {
        s->blit(grown, nullptr, 0, 0, list->count * list->cx, list->cy, list->surface, 0, 0, list->count * list->cx, list->cy);
        s->destroySurface(list->surface);
    }
    s->blit(grown, nullptr, list->count * list->cx, 0, list->cx, list->cy, i->surface, 0, 0, i->cx, i->cy);
    list->surface = grown;
    list->alpha = 1;
    return list->count++;
}

#include "common/IProcess.h"
IProcess* GetPosixProcess();
IProcess* gProcess = GetPosixProcess();

void SalPluginSleep(DWORD milliseconds)
{
    const SalWindowServices* s = Services();
    if (s != nullptr && s->isUiThread() != 0)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
        do
            s->pumpEvents(10);
        while (std::chrono::steady_clock::now() < end);
        return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

void* SalPosixBitmapSurface(HBITMAP handle)
{
    GdiObject* object = ObjectOf(handle);
    return object != nullptr && object->kind == Kind::Bitmap ? static_cast<Bitmap*>(object)->surface : nullptr;
}
void* SalPosixIconSurface(HICON handle)
{
    const Icon* icon = IconObject(handle);
    return icon != nullptr ? icon->surface : nullptr;
}
bool SalPosixFontSpecOf(HFONT font, SalFontSpec& spec)
{
    GdiObject* object = ObjectOf(font);
    if (object == nullptr || object->kind != Kind::Font)
        return false;
    spec = SpecOf(static_cast<const Font*>(object));
    return true;
}

bool SalPosixIsPluginWindow(HWND window)
{
    if (window == nullptr)
        return false;
    if (IsOwnWindow(window))
        return true;
    const SalWindowServices* s = Services();
    for (void* w = s != nullptr ? s->parent(window) : nullptr; w != nullptr; w = s->parent(w))
        if (IsOwnWindow(static_cast<HWND>(w)))
            return true;
    return false;
}

HMENU SalLoadMenu(HINSTANCE module, int resId)
{
    const SalWindowServices* s = Services();
    return s != nullptr ? static_cast<HMENU>(s->loadMenu(module, resId)) : nullptr;
}
HACCEL SalLoadAccelerators(HINSTANCE module, int resId)
{
    const SalWindowServices* s = Services();
    void* table = s != nullptr ? s->loadAccelerators(module, resId) : nullptr;
    if (table == nullptr && s != nullptr)
    {
        const std::wstring file = ResourceFile(module, L"accelerators", MAKEINTRESOURCEW(resId), L".txt");
        std::string path;
        for (wchar_t c : file)
            path += static_cast<char>(c < 0x80 ? c : '?');
        if (FILE* f = file.empty() ? nullptr : fopen(path.c_str(), "r"))
        {
            std::vector<int32_t> keys;
            int vk = 0, mods = 0, command = 0;
            while (fscanf(f, "%d %d %d", &vk, &mods, &command) == 3)
                keys.push_back(vk), keys.push_back(mods), keys.push_back(command);
            fclose(f);
            if (!keys.empty())
                table = s->makeAccelerators(keys.data(), static_cast<int>(keys.size() / 3));
        }
    }
    if (table != nullptr)
    {
        std::lock_guard<std::mutex> lock(WindowLock());
        Accelerators()[module] = table;
    }
    return static_cast<HACCEL>(table);
}
BOOL SetMenu(HWND window, HMENU menu)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr && s->setMenu(window, menu) != 0 ? TRUE : FALSE;
}
HMENU GetSubMenu(HMENU menu, int position)
{
    const SalWindowServices* s = Services();
    return s != nullptr && menu != nullptr ? static_cast<HMENU>(s->subMenu(menu, position)) : nullptr;
}
BOOL TrackPopupMenuEx(HMENU menu, UINT flags, int x, int y, HWND window, void*)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || menu == nullptr)
        return FALSE;
    return s->trackPopup(menu, x, y, window, (flags & TPM_RETURNCMD) != 0 ? 1 : 0);
}
