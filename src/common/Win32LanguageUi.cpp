// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalLanguageUi.h"
#include "IModuleLoader.h"
#include "lang/DialogTemplateMenu.h"

#include <vector>

namespace
{
const void* Resource(HINSTANCE module, int resID, LPCWSTR type, DWORD* size = nullptr)
{
    const void* data = nullptr;
    DWORD length = 0;
    if (!gModuleLoader->GetResourceData(module, MAKEINTRESOURCEW(resID), type, data, length) || data == nullptr)
    {
        SetLastError(ERROR_RESOURCE_NAME_NOT_FOUND);
        return nullptr;
    }
    if (size != nullptr)
        *size = length;
    return data;
}

class MenuDialog
{
public:
    MenuDialog(HINSTANCE module, int resID, DLGPROC proc, LPARAM param) : Proc(proc), Param(param)
    {
        DWORD size = 0;
        const void* t = Resource(module, resID, RT_DIALOG, &size);
        WORD id = 0;
        if (t == nullptr || !sally::lang::DetachDialogMenu(t, size, Bytes, id) ||
            FindResourceW(gModuleLoader->ResourceInstance(module), MAKEINTRESOURCEW(id), RT_MENU) != NULL)
            return;
        Menu = SalLoadMenu(module, id);
    }
    ~MenuDialog()
    {
        if (Creating == this)
            Creating = Previous;
        if (Menu != NULL)
            DestroyMenu(Menu);
    }
    MenuDialog(const MenuDialog&) = delete;
    MenuDialog& operator=(const MenuDialog&) = delete;

    bool Needed() const { return Menu != NULL; }
    const DLGTEMPLATE* Template()
    {
        Previous = Creating;
        Creating = this;
        return reinterpret_cast<const DLGTEMPLATE*>(Bytes.data());
    }
    static INT_PTR CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
    {
        MenuDialog* self = message == WM_INITDIALOG ? reinterpret_cast<MenuDialog*>(lParam) : Creating;
        if (self == nullptr)
            return FALSE;
        if (message != WM_INITDIALOG)
            return self->Proc(dialog, message, wParam, lParam);
        Creating = self->Previous;
        RECT without, with, window;
        GetClientRect(dialog, &without);
        if (SetMenu(dialog, self->Menu))
        {
            self->Menu = NULL;
            GetClientRect(dialog, &with);
            GetWindowRect(dialog, &window);
            SetWindowPos(dialog, NULL, 0, 0, window.right - window.left,
                         window.bottom - window.top + without.bottom - with.bottom, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        const DLGPROC proc = self->Proc;
        const LPARAM param = self->Param;
        SetWindowLongPtrW(dialog, DWLP_DLGPROC, reinterpret_cast<LONG_PTR>(proc));
        return proc(dialog, message, wParam, param);
    }

private:
    static thread_local MenuDialog* Creating;
    MenuDialog* Previous = nullptr;
    std::vector<std::uint8_t> Bytes;
    DLGPROC Proc;
    LPARAM Param;
    HMENU Menu = NULL;
};
thread_local MenuDialog* MenuDialog::Creating = nullptr;
}

const DLGTEMPLATE* SalDialogTemplate(HINSTANCE module, int resID)
{
    return static_cast<const DLGTEMPLATE*>(Resource(module, resID, RT_DIALOG));
}

INT_PTR SalDialogBoxParam(HINSTANCE module, int resID, HWND parent, DLGPROC proc, LPARAM param)
{
    MenuDialog menu(module, resID, proc, param);
    if (menu.Needed())
        return DialogBoxIndirectParamW(gModuleLoader->ResourceInstance(module), menu.Template(), parent, MenuDialog::DialogProc,
                                       reinterpret_cast<LPARAM>(&menu));
    const DLGTEMPLATE* t = SalDialogTemplate(module, resID);
    return t != nullptr ? DialogBoxIndirectParamW(gModuleLoader->ResourceInstance(module), t, parent, proc, param) : -1;
}

HWND SalCreateDialogParam(HINSTANCE module, int resID, HWND parent, DLGPROC proc, LPARAM param)
{
    MenuDialog menu(module, resID, proc, param);
    if (menu.Needed())
        return CreateDialogIndirectParamW(gModuleLoader->ResourceInstance(module), menu.Template(), parent, MenuDialog::DialogProc,
                                          reinterpret_cast<LPARAM>(&menu));
    const DLGTEMPLATE* t = SalDialogTemplate(module, resID);
    return t != nullptr ? CreateDialogIndirectParamW(gModuleLoader->ResourceInstance(module), t, parent, proc, param) : NULL;
}

HMENU SalLoadMenu(HINSTANCE module, int resID)
{
    const void* t = Resource(module, resID, RT_MENU);
    return t != nullptr ? LoadMenuIndirectW(t) : NULL;
}

HACCEL SalLoadAccelerators(HINSTANCE module, int resID)
{
    DWORD size = 0;
    const BYTE* t = static_cast<const BYTE*>(Resource(module, resID, RT_ACCELERATOR, &size));
    if (t == nullptr)
        return NULL;
    std::vector<ACCEL> table;
    for (DWORD pos = 0; pos + 8 <= size; pos += 8)
    {
        const WORD* e = reinterpret_cast<const WORD*>(t + pos);
        ACCEL a;
        a.fVirt = static_cast<BYTE>(e[0] & 0x7F);
        a.key = e[1];
        a.cmd = e[2];
        table.push_back(a);
        if (e[0] & 0x80)
            break;
    }
    return table.empty() ? NULL : CreateAcceleratorTableW(table.data(), static_cast<int>(table.size()));
}
