// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "AccessibleWin32.h"

#include <oleacc.h>

#include <map>
#include <mutex>
#include <vector>

namespace
{
std::mutex& RegistryLock()
{
    static std::mutex lock;
    return lock;
}

std::map<HWND, SalAccessibleProvider*>& Registry()
{
    static std::map<HWND, SalAccessibleProvider*> registry;
    return registry;
}

SalAccessibleProvider* ProviderOf(HWND hwnd)
{
    std::lock_guard<std::mutex> guard(RegistryLock());
    auto found = Registry().find(hwnd);
    return found == Registry().end() ? nullptr : found->second;
}

std::vector<HWND> ChildWindows(HWND hwnd)
{
    std::vector<HWND> children;
    for (HWND child = GetWindow(hwnd, GW_CHILD); child != NULL; child = GetWindow(child, GW_HWNDNEXT))
        children.push_back(child);
    return children;
}

BSTR Bstr(const std::wstring& text)
{
    return text.empty() ? NULL : SysAllocStringLen(text.data(), static_cast<UINT>(text.size()));
}

class CSalAccessible final : public IAccessible
{
public:
    CSalAccessible(HWND hwnd, IAccessible* standard)
        : HWindow(hwnd), Standard(standard)
    {
    }

    STDMETHODIMP QueryInterface(REFIID riid, void** out) override
    {
        if (out == NULL)
            return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDispatch || riid == IID_IAccessible)
        {
            *out = static_cast<IAccessible*>(this);
            AddRef();
            return S_OK;
        }
        *out = NULL;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&References);
    }
    STDMETHODIMP_(ULONG) Release() override
    {
        const ULONG left = InterlockedDecrement(&References);
        if (left == 0)
        {
            if (Standard != NULL)
                Standard->Release();
            delete this;
        }
        return left;
    }

    STDMETHODIMP GetTypeInfoCount(UINT* count) override
    {
        *count = 0;
        return S_OK;
    }
    STDMETHODIMP GetTypeInfo(UINT, LCID, ITypeInfo**) override
    {
        return E_NOTIMPL;
    }
    STDMETHODIMP GetIDsOfNames(REFIID, LPOLESTR*, UINT, LCID, DISPID*) override
    {
        return E_NOTIMPL;
    }
    STDMETHODIMP Invoke(DISPID, REFIID, LCID, WORD, DISPPARAMS*, VARIANT*, EXCEPINFO*, UINT*) override
    {
        return E_NOTIMPL;
    }

    STDMETHODIMP get_accParent(IDispatch** parent) override
    {
        return Alive() ? Standard->get_accParent(parent) : E_FAIL;
    }
    STDMETHODIMP get_accChildCount(long* count) override
    {
        SalAccessibleProvider* provider = Alive();
        if (provider == nullptr)
            return E_FAIL;
        *count = static_cast<long>(ChildWindows(HWindow).size()) + provider->AccessibleChildCount();
        return S_OK;
    }
    STDMETHODIMP get_accChild(VARIANT child, IDispatch** out) override
    {
        *out = NULL;
        if (Alive() == nullptr || child.vt != VT_I4)
            return E_INVALIDARG;
        const std::vector<HWND> windows = ChildWindows(HWindow);
        if (child.lVal >= 1 && child.lVal <= static_cast<long>(windows.size()))
            return AccessibleObjectFromWindow(windows[child.lVal - 1], static_cast<DWORD>(OBJID_WINDOW), IID_IDispatch,
                                              reinterpret_cast<void**>(out));
        return SimpleIndex(child) >= 0 ? S_FALSE : E_INVALIDARG;
    }
    STDMETHODIMP get_accName(VARIANT child, BSTR* name) override
    {
        return Text(child, name, &SalAccessibleNode::name, &IAccessible::get_accName);
    }
    STDMETHODIMP get_accValue(VARIANT child, BSTR* value) override
    {
        return Text(child, value, &SalAccessibleNode::value, &IAccessible::get_accValue);
    }
    STDMETHODIMP get_accDescription(VARIANT child, BSTR* description) override
    {
        return Text(child, description, &SalAccessibleNode::description, &IAccessible::get_accDescription);
    }
    STDMETHODIMP get_accRole(VARIANT child, VARIANT* role) override
    {
        VariantInit(role);
        SalAccessibleNode node;
        if (!Node(child, node))
            return E_INVALIDARG;
        role->vt = VT_I4;
        role->lVal = static_cast<long>(node.role);
        return S_OK;
    }
    STDMETHODIMP get_accState(VARIANT child, VARIANT* state) override
    {
        VariantInit(state);
        SalAccessibleNode node;
        if (!Node(child, node))
            return E_INVALIDARG;
        long bits = 0;
        if (IsSelf(child))
        {
            VARIANT standard;
            VariantInit(&standard);
            if (SUCCEEDED(Standard->get_accState(child, &standard)) && standard.vt == VT_I4)
                bits = standard.lVal;
        }
        if (node.state.hotTracked)
            bits |= STATE_SYSTEM_HOTTRACKED;
        if (node.state.pressed)
            bits |= STATE_SYSTEM_PRESSED;
        if (node.state.focused)
            bits |= STATE_SYSTEM_FOCUSED;
        if (node.state.selected)
            bits |= STATE_SYSTEM_SELECTED;
        if (node.state.unavailable)
            bits |= STATE_SYSTEM_UNAVAILABLE;
        if (node.state.checked)
            bits |= STATE_SYSTEM_CHECKED;
        if (node.state.defaultButton)
            bits |= STATE_SYSTEM_DEFAULT;
        if (node.state.invisible)
            bits |= STATE_SYSTEM_INVISIBLE;
        if (node.state.expandable)
            bits |= node.state.expanded ? STATE_SYSTEM_EXPANDED : STATE_SYSTEM_COLLAPSED;
        if (node.state.mixed)
            bits |= STATE_SYSTEM_MIXED;
        if (node.state.focusable)
            bits |= STATE_SYSTEM_FOCUSABLE;
        state->vt = VT_I4;
        state->lVal = bits;
        return S_OK;
    }
    STDMETHODIMP get_accHelp(VARIANT, BSTR* help) override
    {
        *help = NULL;
        return S_FALSE;
    }
    STDMETHODIMP get_accHelpTopic(BSTR* file, VARIANT, long* topic) override
    {
        *file = NULL;
        *topic = 0;
        return S_FALSE;
    }
    STDMETHODIMP get_accKeyboardShortcut(VARIANT child, BSTR* shortcut) override
    {
        return Text(child, shortcut, &SalAccessibleNode::keyboardShortcut, &IAccessible::get_accKeyboardShortcut);
    }
    STDMETHODIMP get_accFocus(VARIANT* focus) override
    {
        return Alive() ? Standard->get_accFocus(focus) : E_FAIL;
    }
    STDMETHODIMP get_accSelection(VARIANT* selection) override
    {
        return Alive() ? Standard->get_accSelection(selection) : E_FAIL;
    }
    STDMETHODIMP get_accDefaultAction(VARIANT child, BSTR* action) override
    {
        return Text(child, action, &SalAccessibleNode::defaultAction, &IAccessible::get_accDefaultAction);
    }
    STDMETHODIMP accSelect(long flags, VARIANT child) override
    {
        return IsSelf(child) && Alive() ? Standard->accSelect(flags, child) : S_FALSE;
    }
    STDMETHODIMP accLocation(long* left, long* top, long* width, long* height, VARIANT child) override
    {
        SalAccessibleNode node;
        if (!Node(child, node))
            return E_INVALIDARG;
        POINT origin = {0, 0};
        ClientToScreen(HWindow, &origin);
        *left = origin.x + node.rect.left;
        *top = origin.y + node.rect.top;
        *width = node.rect.right - node.rect.left;
        *height = node.rect.bottom - node.rect.top;
        return S_OK;
    }
    STDMETHODIMP accNavigate(long direction, VARIANT start, VARIANT* end) override
    {
        VariantInit(end);
        return IsSelf(start) && Alive() ? Standard->accNavigate(direction, start, end) : S_FALSE;
    }
    STDMETHODIMP accHitTest(long x, long y, VARIANT* hit) override
    {
        VariantInit(hit);
        SalAccessibleProvider* provider = Alive();
        if (provider == nullptr)
            return E_FAIL;
        POINT p = {x, y};
        ScreenToClient(HWindow, &p);
        const long windows = static_cast<long>(ChildWindows(HWindow).size());
        for (int i = 0; i < provider->AccessibleChildCount(); i++)
        {
            const SalAccessibleRect r = provider->AccessibleChild(i).rect;
            if (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom)
            {
                hit->vt = VT_I4;
                hit->lVal = windows + 1 + i;
                return S_OK;
            }
        }
        return Standard->accHitTest(x, y, hit);
    }
    STDMETHODIMP accDoDefaultAction(VARIANT child) override
    {
        SalAccessibleProvider* provider = Alive();
        if (provider == nullptr)
            return E_FAIL;
        const int index = SimpleIndex(child);
        if (index < 0)
            return IsSelf(child) ? Standard->accDoDefaultAction(child) : E_INVALIDARG;
        return provider->AccessibleDoDefaultAction(index) ? S_OK : DISP_E_MEMBERNOTFOUND;
    }
    STDMETHODIMP put_accName(VARIANT, BSTR) override
    {
        return E_NOTIMPL;
    }
    STDMETHODIMP put_accValue(VARIANT, BSTR) override
    {
        return E_NOTIMPL;
    }

private:
    SalAccessibleProvider* Alive() const
    {
        return IsWindow(HWindow) ? ProviderOf(HWindow) : nullptr;
    }
    static bool IsSelf(const VARIANT& child)
    {
        return child.vt == VT_I4 && child.lVal == CHILDID_SELF;
    }
    int SimpleIndex(const VARIANT& child) const
    {
        SalAccessibleProvider* provider = Alive();
        if (provider == nullptr || child.vt != VT_I4)
            return -1;
        const long index = child.lVal - static_cast<long>(ChildWindows(HWindow).size()) - 1;
        return index >= 0 && index < provider->AccessibleChildCount() ? static_cast<int>(index) : -1;
    }
    bool Node(const VARIANT& child, SalAccessibleNode& node) const
    {
        SalAccessibleProvider* provider = Alive();
        if (provider == nullptr)
            return false;
        if (IsSelf(child))
        {
            node = provider->AccessibleSelf();
            return true;
        }
        const int index = SimpleIndex(child);
        if (index < 0)
            return false;
        node = provider->AccessibleChild(index);
        return true;
    }
    HRESULT Text(const VARIANT& child, BSTR* out, std::wstring SalAccessibleNode::*field,
                 HRESULT (STDMETHODCALLTYPE IAccessible::*standard)(VARIANT, BSTR*))
    {
        *out = NULL;
        SalAccessibleNode node;
        if (!Node(child, node))
            return E_INVALIDARG;
        if (!(node.*field).empty())
        {
            *out = Bstr(node.*field);
            return S_OK;
        }
        return IsSelf(child) ? (Standard->*standard)(child, out) : S_FALSE;
    }

    HWND HWindow;
    IAccessible* Standard;
    LONG References = 1;
};
}

bool SalAccessibleGetObject(HWND hwnd, WPARAM wParam, LPARAM lParam, SalAccessibleProvider* provider,
                            LRESULT& result)
{
    if (static_cast<LONG>(lParam) != static_cast<LONG>(OBJID_CLIENT) || provider == nullptr)
        return false;
    {
        std::lock_guard<std::mutex> guard(RegistryLock());
        Registry()[hwnd] = provider;
    }
    IAccessible* standard = NULL;
    if (FAILED(CreateStdAccessibleObject(hwnd, OBJID_CLIENT, IID_IAccessible, reinterpret_cast<void**>(&standard))))
        return false;
    CSalAccessible* accessible = new CSalAccessible(hwnd, standard);
    result = LresultFromObject(IID_IAccessible, wParam, static_cast<IAccessible*>(accessible));
    accessible->Release();
    return true;
}

void SalAccessibleWindowGone(HWND hwnd)
{
    std::lock_guard<std::mutex> guard(RegistryLock());
    Registry().erase(hwnd);
}

void SalAccessibleNotifyChanged(HWND hwnd, int childIndex)
{
    long id = CHILDID_SELF;
    if (childIndex >= 0)
        id = static_cast<long>(ChildWindows(hwnd).size()) + 1 + childIndex;
    NotifyWinEvent(EVENT_OBJECT_STATECHANGE, hwnd, OBJID_CLIENT, id);
}
