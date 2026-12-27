// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "SalWindowServices.h"

#include "common/SalSync.h"

#include <chrono>
#include <condition_variable>
#include <deque>
#include <dlfcn.h>
#include <map>
#include <mutex>
#include <string>
#include <utility>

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

int CopyText(const std::wstring& text, LPWSTR out, int size)
{
    if (out == nullptr || size <= 0)
        return 0;
    const int n = static_cast<int>(text.size()) < size - 1 ? static_cast<int>(text.size()) : size - 1;
    wmemcpy(out, text.c_str(), static_cast<size_t>(n));
    out[n] = 0;
    return n;
}
}

DWORD SalWaitPumpingPosix(HANDLE object, DWORD milliseconds)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || s->isUiThread() == 0)
        return SalWaitForSingleObject(object, milliseconds);
    const DWORD start = GetTickCount();
    for (;;)
    {
        s->drainUiCalls();
        const DWORD result = SalWaitForSingleObject(object, 5);
        if (result != WAIT_TIMEOUT)
            return result;
        if (milliseconds != INFINITE && GetTickCount() - start >= milliseconds)
            return WAIT_TIMEOUT;
    }
}
void SalPumpPosix(DWORD milliseconds)
{
    const SalWindowServices* s = Services();
    const DWORD start = GetTickCount();
    do
    {
        if (s != nullptr && s->isUiThread() != 0)
            s->drainUiCalls();
        Sleep(5);
    } while (GetTickCount() - start < milliseconds);
}
BOOL SalRevealItemPosix(HWND owner, LPCWSTR path)
{
    const SalWindowServices* s = Services();
    return s != nullptr && s->revealItem != nullptr && s->revealItem(owner, path) == 0 ? TRUE : FALSE;
}

INT_PTR SalDialogBoxParam(HINSTANCE module, int resID, HWND parent, DLGPROC proc, LPARAM param)
{
    const SalWindowServices* s = Services();
    if (s == nullptr)
        return IDCANCEL;
    return s->dialogBox(module, resID, parent, reinterpret_cast<SalWindowProc>(proc), param);
}
INT_PTR DialogBoxParamW(HINSTANCE module, LPCWSTR resource, HWND parent, DLGPROC proc, LPARAM param)
{
    const auto id = reinterpret_cast<ULONG_PTR>(resource);
    if (id > 0xFFFF)
        return -1;
    return SalDialogBoxParam(module, static_cast<int>(id), parent, proc, param);
}
INT_PTR DialogBoxIndirectParamW(HINSTANCE, const void*, HWND, DLGPROC, LPARAM) { return -1; }

namespace
{
struct SentMessage
{
    HWND window;
    UINT message;
    WPARAM wParam;
    LPARAM lParam;
    LRESULT result = 0;
    bool done = false;
};
std::mutex sentLock;
std::condition_variable sentChanged;
std::deque<SentMessage*> sentMessages;

void DeliverSentMessages(const SalWindowServices* s)
{
    for (;;)
    {
        SentMessage* m = nullptr;
        {
            std::lock_guard<std::mutex> lock(sentLock);
            if (sentMessages.empty())
                return;
            m = sentMessages.front();
            sentMessages.pop_front();
        }
        const LRESULT result = s->sendMessage(m->window, m->message, m->wParam, m->lParam);
        {
            std::lock_guard<std::mutex> lock(sentLock);
            m->result = result;
            m->done = true;
        }
        sentChanged.notify_all();
    }
}
}

namespace
{
std::mutex& SetFontsLock()
{
    static sal_sync_detail::Undestroyed<std::mutex> lock;
    return lock.Value;
}
std::map<HWND, HFONT>& SetFonts()
{
    static std::map<HWND, HFONT> fonts;
    return fonts;
}
}

LRESULT SendMessageW(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return 0;
    if (message == STM_SETICON || (message == STM_SETIMAGE && wParam == IMAGE_ICON))
        return SendMessageW(window, SAL_WM_SETICONSURFACE, 0,
                            reinterpret_cast<LPARAM>(SalPosixIconSurface(
                                reinterpret_cast<HICON>(message == STM_SETICON ? static_cast<LPARAM>(wParam) : lParam))));
    if (message == WM_SETFONT || message == WM_GETFONT)
    {
        if (message == WM_GETFONT)
        {
            std::lock_guard<std::mutex> guard(SetFontsLock());
            const auto found = SetFonts().find(window);
            if (found != SetFonts().end())
                return reinterpret_cast<LRESULT>(found->second);
        }
        else
        {
            SalFontSpec spec{};
            const HFONT font = reinterpret_cast<HFONT>(wParam);
            const bool known = font != nullptr && SalPosixFontSpecOf(font, spec);
            {
                std::lock_guard<std::mutex> guard(SetFontsLock());
                if (known)
                    SetFonts()[window] = font;
                else
                    SetFonts().erase(window);
            }
            return SendMessageW(window, SAL_WM_SETFONTSPEC, static_cast<WPARAM>(LOWORD(lParam)),
                                known ? reinterpret_cast<LPARAM>(&spec) : 0);
        }
    }
    if (s->isUiThread() != 0)
        return s->sendMessage(window, message, wParam, lParam);
    if (SalPosixIsPluginWindow(window))
    {
        SentMessage m{window, message, wParam, lParam};
        s->runOnUiThread([](void* arg) {
            auto* sent = static_cast<SentMessage*>(arg);
            sent->result = Services()->sendMessage(sent->window, sent->message, sent->wParam, sent->lParam);
        }, &m);
        return m.result;
    }
    SentMessage m{window, message, wParam, lParam};
    std::unique_lock<std::mutex> lock(sentLock);
    sentMessages.push_back(&m);
    sentChanged.notify_all();
    sentChanged.wait(lock, [&m] { return m.done; });
    return m.result;
}

DWORD MsgWaitForMultipleObjects(DWORD count, const HANDLE* handles, BOOL waitAll, DWORD milliseconds, DWORD)
{
    const SalWindowServices* s = Services();
    const auto start = std::chrono::steady_clock::now();
    for (;;)
    {
        if (s != nullptr && s->isUiThread() != 0)
            DeliverSentMessages(s);
        const DWORD result = count == 0 ? WAIT_TIMEOUT : SalWaitForMultipleObjects(count, handles, waitAll != FALSE, 0);
        if (result != WAIT_TIMEOUT)
            return result;
        if (milliseconds != INFINITE &&
            std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(milliseconds))
            return WAIT_TIMEOUT;
        if (s != nullptr && s->isUiThread() != 0)
            s->pumpEvents(10);
        std::unique_lock<std::mutex> lock(sentLock);
        sentChanged.wait_for(lock, std::chrono::milliseconds(5), [] { return !sentMessages.empty(); });
    }
}
BOOL PeekMessageW(LPMSG, HWND, UINT, UINT, UINT) { return FALSE; }
BOOL PostMessageW(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    const SalWindowServices* s = Services();
    if (s != nullptr && window != nullptr && s->postMessage(window, message, wParam, lParam) != 0)
        return TRUE;
    if (window == nullptr || !IsWindow(window))
        return FALSE;
    SendMessageW(window, message, wParam, lParam);
    return TRUE;
}
LRESULT CallWindowProcW(WNDPROC proc, HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    return proc != nullptr ? proc(window, message, wParam, lParam) : 0;
}
BOOL SetWindowSubclass(HWND window, SUBCLASSPROC proc, UINT_PTR id, DWORD_PTR data)
{
    const auto* s = Services();
    return s && s->isUiThread() && s->setSubclass(window, proc, id, data);
}
BOOL GetWindowSubclass(HWND window, SUBCLASSPROC proc, UINT_PTR id, DWORD_PTR* data)
{
    const auto* s = Services();
    return s && s->isUiThread() && s->getSubclass(window, proc, id, data);
}
BOOL RemoveWindowSubclass(HWND window, SUBCLASSPROC proc, UINT_PTR id)
{
    const auto* s = Services();
    return s && s->isUiThread() && s->removeSubclass(window, proc, id);
}
LRESULT DefSubclassProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    const auto* s = Services();
    return s && s->isUiThread() ? s->nextSubclass(window, message, wParam, lParam) : 0;
}
HWND GetDlgItem(HWND dialog, int id)
{
    const SalWindowServices* s = Services();
    return s != nullptr && dialog != nullptr ? static_cast<HWND>(s->dlgItem(dialog, id)) : nullptr;
}
BOOL EndDialog(HWND dialog, INT_PTR result)
{
    const SalWindowServices* s = Services();
    return s != nullptr && dialog != nullptr ? s->endDialog(dialog, result) : FALSE;
}
BOOL IsWindow(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->isWindow(window) : FALSE;
}
HWND GetParent(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? static_cast<HWND>(s->parent(window)) : nullptr;
}
BOOL IsChild(HWND parent, HWND window)
{
    if (!parent || window == parent)
        return FALSE;
    while ((window = GetParent(window)) != nullptr)
        if (window == parent)
            return TRUE;
    return FALSE;
}
BOOL GetComboBoxInfo(HWND combo, COMBOBOXINFO* info)
{
    wchar_t name[32];
    if (!info || info->cbSize != sizeof(*info) || !GetClassNameW(combo, name, 32) || wcscasecmp(name, L"ComboBox"))
        return FALSE;
    RECT client{};
    if (!GetClientRect(combo, &client))
        return FALSE;
    HWND item = GetWindow(combo, GW_CHILD);
    *info = {sizeof(*info), client, client, 0, combo, item ? item : combo, nullptr};
    info->rcButton.right -= 2;
    info->rcButton.left = std::max<LONG>(0, info->rcButton.right - 17);
    info->rcItem.right = info->rcButton.left;
    return TRUE;
}
int GetDlgCtrlID(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->ctrlId(window) : 0;
}
BOOL EnableWindow(HWND window, BOOL enable)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->enable(window, enable) : FALSE;
}
BOOL IsWindowEnabled(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->isEnabled(window) : FALSE;
}
BOOL ShowWindow(HWND window, int command)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->show(window, command) : FALSE;
}
BOOL IsWindowVisible(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->isVisible(window) : FALSE;
}
HWND SetFocus(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr ? static_cast<HWND>(s->setFocus(window)) : nullptr;
}
HWND GetFocus()
{
    const SalWindowServices* s = Services();
    return s != nullptr ? static_cast<HWND>(s->focus()) : nullptr;
}
HWND GetActiveWindow()
{
    const SalWindowServices* s = Services();
    return s != nullptr ? static_cast<HWND>(s->activeWindow()) : nullptr;
}
HWND GetForegroundWindow() { return GetActiveWindow(); }
LONG_PTR GetWindowLongPtrW(HWND window, int index)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->windowLong(window, index) : 0;
}
LONG_PTR SetWindowLongPtrW(HWND window, int index, LONG_PTR value)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->setWindowLong(window, index, value) : 0;
}
LONG GetWindowLongW(HWND window, int index) { return static_cast<LONG>(GetWindowLongPtrW(window, index)); }
LONG SetWindowLongW(HWND window, int index, LONG value) { return static_cast<LONG>(SetWindowLongPtrW(window, index, value)); }
static BOOL Rect(HWND window, int client, LPRECT rect)
{
    const SalWindowServices* s = Services();
    int32_t r[4] = {0, 0, 0, 0};
    if (rect == nullptr || s == nullptr || window == nullptr)
        return FALSE;
    struct Ask
    {
        const SalWindowServices* s;
        HWND window;
        int client;
        int32_t* r;
        int ok;
    } ask{s, window, client, r, 0};
    if (s->version >= 5 && s->isUiThread() == 0)
        s->runOnUiThread([](void* arg) {
            auto* a = static_cast<Ask*>(arg);
            a->ok = a->s->rect(a->window, a->client, a->r);
        }, &ask);
    else
        ask.ok = s->rect(window, client, r);
    if (!ask.ok)
        return FALSE;
    rect->left = r[0], rect->top = r[1], rect->right = r[2], rect->bottom = r[3];
    return TRUE;
}
BOOL GetClientRect(HWND window, LPRECT rect) { return Rect(window, 1, rect); }
BOOL GetWindowRect(HWND window, LPRECT rect) { return Rect(window, 0, rect); }
BOOL SetWindowPos(HWND window, HWND, int x, int y, int cx, int cy, UINT flags)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? s->setPos(window, x, y, cx, cy, flags) : FALSE;
}
BOOL MoveWindow(HWND window, int x, int y, int cx, int cy, BOOL)
{
    return SetWindowPos(window, nullptr, x, y, cx, cy, SWP_NOZORDER | SWP_NOACTIVATE);
}
BOOL ClientToScreen(HWND window, LPPOINT point)
{
    RECT client{};
    if (point == nullptr || !Rect(window, 2, &client))
        return FALSE;
    point->x += client.left, point->y += client.top;
    return TRUE;
}
BOOL ScreenToClient(HWND window, LPPOINT point)
{
    RECT client{};
    if (point == nullptr || !Rect(window, 2, &client))
        return FALSE;
    point->x -= client.left, point->y -= client.top;
    return TRUE;
}
BOOL EnumChildWindows(HWND parent, WNDENUMPROC proc, LPARAM param)
{
    const SalWindowServices* s = Services();
    return s != nullptr && parent != nullptr && proc != nullptr
               ? s->enumChildren(parent, reinterpret_cast<SalWindowEnumProc>(proc), param)
               : FALSE;
}
int GetClassNameW(HWND window, LPWSTR name, int size)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || window == nullptr)
        return CopyText(std::wstring(), name, size);
    return s->className(window, name, size);
}
int MessageBoxW(HWND owner, LPCWSTR text, LPCWSTR caption, UINT type)
{
    const SalWindowServices* s = Services();
    return s != nullptr ? s->messageBox(owner, text != nullptr ? text : L"", caption != nullptr ? caption : L"", type)
                        : IDCANCEL;
}

int GetWindowTextLengthW(HWND window) { return static_cast<int>(SendMessageW(window, WM_GETTEXTLENGTH, 0, 0)); }
int GetWindowTextW(HWND window, LPWSTR text, int size)
{
    if (text == nullptr || size <= 0)
        return 0;
    text[0] = 0;
    return static_cast<int>(SendMessageW(window, WM_GETTEXT, static_cast<WPARAM>(size), reinterpret_cast<LPARAM>(text)));
}
BOOL SetWindowTextW(HWND window, LPCWSTR text)
{
    return SendMessageW(window, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(text != nullptr ? text : L"")) != 0;
}
BOOL SetDlgItemTextW(HWND dialog, int id, LPCWSTR text) { return SetWindowTextW(GetDlgItem(dialog, id), text); }
UINT GetDlgItemTextW(HWND dialog, int id, LPWSTR text, int size)
{
    HWND item = GetDlgItem(dialog, id);
    if (item == nullptr)
    {
        CopyText(std::wstring(), text, size);
        return 0;
    }
    return static_cast<UINT>(GetWindowTextW(item, text, size));
}
BOOL CheckDlgButton(HWND dialog, int id, UINT check)
{
    HWND item = GetDlgItem(dialog, id);
    if (item == nullptr)
        return FALSE;
    SendMessageW(item, BM_SETCHECK, check, 0);
    return TRUE;
}
UINT IsDlgButtonChecked(HWND dialog, int id) { return static_cast<UINT>(SendDlgItemMessageW(dialog, id, BM_GETCHECK, 0, 0)); }
LRESULT SendDlgItemMessageW(HWND dialog, int id, UINT message, WPARAM wParam, LPARAM lParam)
{
    HWND item = GetDlgItem(dialog, id);
    return item != nullptr ? SendMessageW(item, message, wParam, lParam) : 0;
}
UINT GetDlgItemInt(HWND dialog, int id, BOOL* translated, BOOL isSigned)
{
    wchar_t text[64];
    GetDlgItemTextW(dialog, id, text, 64);
    wchar_t* end = nullptr;
    const long long value = isSigned ? wcstoll(text, &end, 10) : static_cast<long long>(wcstoull(text, &end, 10));
    const bool ok = end != text && end != nullptr && *end == 0;
    if (translated != nullptr)
        *translated = ok ? TRUE : FALSE;
    return ok ? static_cast<UINT>(value) : 0;
}
BOOL SetDlgItemInt(HWND dialog, int id, UINT value, BOOL isSigned)
{
    const std::wstring text = isSigned ? std::to_wstring(static_cast<int>(value)) : std::to_wstring(value);
    return SetDlgItemTextW(dialog, id, text.c_str());
}

BOOL IsDialogMessageW(HWND, LPMSG) { return FALSE; }
int TranslateAcceleratorW(HWND, HACCEL, LPMSG) { return 0; }
BOOL FlashWindow(HWND, BOOL) { return FALSE; }
UINT GetDriveTypeW(LPCWSTR root) { return root != nullptr && root[0] != 0 ? DRIVE_FIXED : DRIVE_NO_ROOT_DIR; }

HMENU GetMenu(HWND window)
{
    const SalWindowServices* s = Services();
    return s != nullptr && window != nullptr ? static_cast<HMENU>(s->menu(window)) : nullptr;
}
BOOL EnableMenuItem(HMENU menu, UINT item, UINT flags)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || menu == nullptr)
        return -1;
    const bool byPosition = (flags & MF_BYPOSITION) != 0;
    const int before = s->menuState(menu, item, byPosition, 0, 0);
    if (before < 0 || s->menuState(menu, item, byPosition, 1, (before & ~MFS_DISABLED) | (flags & MFS_DISABLED)) < 0)
        return -1;
    return before & MFS_DISABLED;
}
HMENU GetSystemMenu(HWND, BOOL) { return nullptr; }
HMENU CreatePopupMenu()
{
    const auto* s = Services();
    return s ? static_cast<HMENU>(s->createMenu()) : nullptr;
}
BOOL DestroyMenu(HMENU menu)
{
    const auto* s = Services();
    return s && s->destroyMenu(menu);
}
int GetMenuItemCount(HMENU menu)
{
    const auto* s = Services();
    return s ? s->menuCount(menu) : -1;
}
UINT GetMenuItemID(HMENU menu, int position)
{
    const auto* s = Services();
    return s ? s->menuId(menu, position) : static_cast<UINT>(-1);
}
BOOL GetMenuItemInfoW(HMENU menu, UINT item, BOOL byPosition, LPMENUITEMINFOW info)
{
    const SalWindowServices* s = Services();
    if (s == nullptr || menu == nullptr || info == nullptr || (info->fMask & ~static_cast<UINT>(MIIM_STATE)) != 0)
        return FALSE;
    const int state = s->menuState(menu, item, byPosition, 0, 0);
    if (state < 0)
        return FALSE;
    info->fState = static_cast<UINT>(state);
    return TRUE;
}
static BOOL WriteMenuItem(HMENU menu, UINT item, BOOL byPosition, LPCMENUITEMINFOW info, BOOL insert)
{
    const SalWindowServices* s = Services();
    if (!s || !info || info->cbSize != sizeof(*info))
        return FALSE;
    SalMenuItem value{};
    value.mask = info->fMask;
    if (value.mask & (MIIM_TYPE | MIIM_FTYPE))
    {
        value.type = info->fType;
        if (value.type & ~static_cast<UINT>(MFT_SEPARATOR))
            return FALSE;
    }
    if (value.mask & MIIM_STATE)
        value.state = info->fState;
    if (value.mask & MIIM_ID)
        value.id = info->wID;
    if (value.mask & MIIM_SUBMENU)
        value.submenu = info->hSubMenu;
    if ((value.mask & (MIIM_STRING | MIIM_TYPE)) && !(value.type & MFT_SEPARATOR))
        value.text = info->dwTypeData;
    return s->writeMenuItem(menu, item, byPosition, insert, &value);
}
BOOL SetMenuItemInfoW(HMENU menu, UINT item, BOOL byPosition, LPCMENUITEMINFOW info)
{
    return WriteMenuItem(menu, item, byPosition, info, FALSE);
}
BOOL InsertMenuItemW(HMENU menu, UINT item, BOOL byPosition, LPCMENUITEMINFOW info)
{
    return WriteMenuItem(menu, item, byPosition, info, TRUE);
}
BOOL InsertMenuW(HMENU menu, UINT position, UINT flags, UINT_PTR id, LPCWSTR text)
{
    if (flags & ~static_cast<UINT>(MF_BYPOSITION | MF_POPUP | MF_SEPARATOR | MFS_DISABLED | MFS_CHECKED))
        return FALSE;
    MENUITEMINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_STRING;
    info.fType = flags & MF_SEPARATOR;
    info.fState = flags & (MFS_DISABLED | MFS_CHECKED);
    info.dwTypeData = const_cast<LPWSTR>(text);
    if (flags & MF_POPUP)
    {
        info.fMask |= MIIM_SUBMENU;
        info.hSubMenu = reinterpret_cast<HMENU>(id);
    }
    else
    {
        info.fMask |= MIIM_ID;
        info.wID = static_cast<UINT>(id);
    }
    return InsertMenuItemW(menu, position, (flags & MF_BYPOSITION) != 0, &info);
}
BOOL AppendMenuW(HMENU menu, UINT flags, UINT_PTR id, LPCWSTR text)
{
    return InsertMenuW(menu, static_cast<UINT>(-1), flags | MF_BYPOSITION, id, text);
}
HRSRC FindResourceW(HMODULE, LPCWSTR, LPCWSTR) { return nullptr; }
HGLOBAL LoadResource(HMODULE, HRSRC) { return nullptr; }
LPVOID LockResource(HGLOBAL) { return nullptr; }
DWORD SizeofResource(HMODULE, HRSRC) { return 0; }
BOOL EnumResourceNamesW(HMODULE, LPCWSTR, ENUMRESNAMEPROCW, LONG_PTR) { return FALSE; }
BOOL EnumResourceTypesW(HMODULE, ENUMRESTYPEPROCW, LONG_PTR) { return FALSE; }

namespace
{
std::map<std::pair<HWND, std::wstring>, HANDLE>& Properties()
{
    static std::map<std::pair<HWND, std::wstring>, HANDLE> properties;
    return properties;
}
std::wstring PropertyName(LPCWSTR name)
{
    const auto atom = reinterpret_cast<ULONG_PTR>(name);
    return atom <= 0xFFFF ? L"#" + std::to_wstring(atom) : std::wstring(name);
}
}
BOOL SetPropW(HWND window, LPCWSTR name, HANDLE data)
{
    if (window == nullptr || !IsWindow(window))
        return FALSE;
    Properties()[{window, PropertyName(name)}] = data;
    return TRUE;
}
HANDLE GetPropW(HWND window, LPCWSTR name)
{
    auto it = Properties().find({window, PropertyName(name)});
    return it != Properties().end() ? it->second : nullptr;
}
HANDLE RemovePropW(HWND window, LPCWSTR name)
{
    auto it = Properties().find({window, PropertyName(name)});
    if (it == Properties().end())
        return nullptr;
    HANDLE data = it->second;
    Properties().erase(it);
    return data;
}
ATOM GlobalAddAtomW(LPCWSTR name) { return name != nullptr ? 1 : 0; }
ATOM GlobalDeleteAtom(ATOM) { return 0; }
BOOL InitCommonControlsEx(const INITCOMMONCONTROLSEX*) { return TRUE; }
