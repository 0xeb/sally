// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Win32ShellContextMenu.h"

#include "PathDisplayUtils.h"

#include <cwchar>

namespace sally::shell
{
    IShellFolder* BindFolderW(const wchar_t* dir)
    {
        if (dir == nullptr || *dir == 0 || !PathContainsValidComponents(dir))
            return nullptr;
        LPITEMIDLIST pidl = nullptr;
        if (FAILED(SHParseDisplayName(dir, nullptr, &pidl, 0, nullptr)) || pidl == nullptr)
            return nullptr;
        IShellFolder* desktop = nullptr;
        IShellFolder* folder = nullptr;
        if (SUCCEEDED(SHGetDesktopFolder(&desktop)))
        {
            if (FAILED(desktop->BindToObject(pidl, nullptr, IID_IShellFolder, reinterpret_cast<void**>(&folder))))
                folder = nullptr;
            desktop->Release();
        }
        CoTaskMemFree(pidl);
        return folder;
    }

    namespace
    {
        IContextMenu2* AsMenu2(IContextMenu* menu)
        {
            IContextMenu2* menu2 = nullptr;
            if (menu != nullptr)
            {
                if (FAILED(menu->QueryInterface(IID_IContextMenu2, reinterpret_cast<void**>(&menu2))))
                    menu2 = nullptr;
                menu->Release();
            }
            return menu2;
        }
    } // namespace

    IContextMenu2* ItemsContextMenu(HWND owner, const wchar_t* folderPath, const std::vector<std::wstring>& names, int* resolved)
    {
        if (resolved != nullptr)
            *resolved = 0;
        if (folderPath == nullptr || names.empty())
            return nullptr;
        IShellFolder* folder = BindFolderW(folderPath);
        if (folder == nullptr)
            return nullptr;
        std::vector<LPITEMIDLIST> pidls;
        pidls.reserve(names.size());
        for (const std::wstring& name : names)
        {
            LPITEMIDLIST pidl = nullptr;
            ULONG eaten = 0;
            std::wstring mutableName = name; // ParseDisplayName takes a non-const buffer in some SDKs
            if (SUCCEEDED(folder->ParseDisplayName(nullptr, nullptr, mutableName.data(), &eaten, &pidl, nullptr)) && pidl != nullptr)
                pidls.push_back(pidl);
        }
        if (resolved != nullptr)
            *resolved = static_cast<int>(pidls.size());
        IContextMenu* menu = nullptr;
        if (!pidls.empty() &&
            FAILED(folder->GetUIObjectOf(owner, static_cast<UINT>(pidls.size()), const_cast<LPCITEMIDLIST*>(pidls.data()),
                                         IID_IContextMenu, nullptr, reinterpret_cast<void**>(&menu))))
            menu = nullptr;
        for (LPITEMIDLIST pidl : pidls)
            CoTaskMemFree(pidl);
        folder->Release();
        return AsMenu2(menu);
    }

    IContextMenu2* NetworkContextMenu(HWND owner, const std::vector<std::wstring>& places)
    {
        std::vector<LPITEMIDLIST> pidls;
        for (const std::wstring& place : places)
        {
            LPITEMIDLIST pidl = nullptr;
            const HRESULT found = place == L"\\\\" ? SHGetKnownFolderIDList(FOLDERID_NetworkFolder, KF_FLAG_DEFAULT, nullptr, &pidl)
                                                  : SHParseDisplayName(place.c_str(), nullptr, &pidl, 0, nullptr);
            if (SUCCEEDED(found) && pidl != nullptr)
                pidls.push_back(pidl);
        }
        IContextMenu* menu = nullptr;
        IShellFolder* parent = nullptr;
        if (!pidls.empty() && SUCCEEDED(SHBindToParent(pidls.front(), IID_IShellFolder, reinterpret_cast<void**>(&parent), nullptr)) &&
            parent != nullptr)
        {
            std::vector<LPCITEMIDLIST> children;
            for (const LPITEMIDLIST pidl : pidls)
                children.push_back(ILFindLastID(pidl));
            if (FAILED(parent->GetUIObjectOf(owner, static_cast<UINT>(children.size()), children.data(), IID_IContextMenu, nullptr,
                                             reinterpret_cast<void**>(&menu))))
                menu = nullptr;
            parent->Release();
        }
        for (const LPITEMIDLIST pidl : pidls)
            CoTaskMemFree(pidl);
        return AsMenu2(menu);
    }

    IContextMenu2* FolderContextMenu(HWND owner, const wchar_t* dir)
    {
        if (dir == nullptr || *dir == 0)
            return nullptr;
        LPITEMIDLIST pidl = nullptr;
        if (FAILED(SHParseDisplayName(dir, nullptr, &pidl, 0, nullptr)) || pidl == nullptr)
            return nullptr;
        IContextMenu* menu = nullptr;
        IShellFolder* parent = nullptr;
        LPCITEMIDLIST child = nullptr; // points into 'pidl'
        if (SUCCEEDED(SHBindToParent(pidl, IID_IShellFolder, reinterpret_cast<void**>(&parent), &child)) && parent != nullptr &&
            child != nullptr)
        {
            if (FAILED(parent->GetUIObjectOf(owner, 1, &child, IID_IContextMenu, nullptr, reinterpret_cast<void**>(&menu))))
                menu = nullptr;
            parent->Release();
        }
        CoTaskMemFree(pidl);
        return AsMenu2(menu);
    }

    HRESULT GuardedCommandString(IContextMenu2* menu, UINT_PTR command, wchar_t* buffer, UINT capacity)
    {
        HRESULT result = E_UNEXPECTED;
        __try
        {
            // pszName is declared LPSTR whatever the encoding; GCS_VERBW writes WCHARs (the shell's convention)
            result = menu->GetCommandString(command, GCS_VERBW, nullptr, reinterpret_cast<LPSTR>(buffer), capacity);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            result = E_UNEXPECTED;
        }
        return result;
    }

    HRESULT GuardedQueryContextMenu(IContextMenu2* menu, HMENU into, UINT first, UINT last, UINT flags)
    {
        HRESULT result = E_UNEXPECTED;
        __try
        {
            result = menu->QueryContextMenu(into, 0, first, last, flags);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            result = E_UNEXPECTED;
        }
        return result;
    }

    namespace
    {
        HRESULT MenuMessage3(IContextMenu3* menu, UINT message, WPARAM wParam, LPARAM lParam, LRESULT* result)
        {
            HRESULT status = E_UNEXPECTED;
            __try
            {
                status = menu->HandleMenuMsg2(message, wParam, lParam, result);
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                status = E_UNEXPECTED;
            }
            return status;
        }

        HRESULT MenuMessage2(IContextMenu2* menu, UINT message, WPARAM wParam, LPARAM lParam)
        {
            HRESULT status = E_UNEXPECTED;
            __try
            {
                status = menu->HandleMenuMsg(message, wParam, lParam);
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                status = E_UNEXPECTED;
            }
            return status;
        }
    } // namespace

    HRESULT GuardedMenuMessage(IContextMenu2* menu, UINT message, WPARAM wParam, LPARAM lParam, LRESULT* result)
    {
        if (result != nullptr)
            *result = 0;
        IContextMenu3* menu3 = nullptr;
        if (SUCCEEDED(menu->QueryInterface(IID_IContextMenu3, reinterpret_cast<void**>(&menu3))) && menu3 != nullptr)
        {
            LRESULT reply = 0;
            const HRESULT status = MenuMessage3(menu3, message, wParam, lParam, &reply);
            menu3->Release();
            if (result != nullptr)
                *result = reply;
            return status;
        }
        return MenuMessage2(menu, message, wParam, lParam);
    }

    HRESULT ContextMenuVerb(IContextMenu2* menu, UINT_PTR command, std::wstring& verb, CommandStringCall call)
    {
        // the contract declares 200 characters; some historic extensions counted them as bytes and wrote twice as
        // many: the padding stays in here instead of every caller owning a larger array
        constexpr UINT declared = 200;
        std::vector<wchar_t> buffer(declared * 2, L'\0');
        const HRESULT result = call(menu, command, buffer.data(), declared);
        if (result == NOERROR)
            verb.assign(buffer.data(), wcsnlen(buffer.data(), buffer.size()));
        else
            verb.clear();
        return result;
    }

    void RemoveUselessSeparators(HMENU menu)
    {
        int lastSeparator = -1;
        for (int i = GetMenuItemCount(menu) - 1; i >= 0; i--)
        {
            MENUITEMINFOW info{};
            info.cbSize = sizeof(info);
            info.fMask = MIIM_TYPE;
            if (GetMenuItemInfoW(menu, i, TRUE, &info) && (info.fType & MFT_SEPARATOR))
            {
                if (lastSeparator != -1 && lastSeparator == i + 1) // two in a row: one goes
                    DeleteMenu(menu, i, MF_BYPOSITION);
                lastSeparator = i;
            }
        }
    }
} // namespace sally::shell
