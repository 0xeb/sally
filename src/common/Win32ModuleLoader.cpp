// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "IModuleLoader.h"
#include "lang/LanguageServices.h"
#include <commctrl.h>
#include "handles.h"

namespace
{
const SalLanguageServices* LanguageServices()
{
    static const SalLanguageServices* services = []() -> const SalLanguageServices* {
        auto get = reinterpret_cast<SalGetLanguageServicesFn>(
            ::GetProcAddress(::GetModuleHandleW(NULL), SAL_LANGUAGE_SERVICES_EXPORT));
        const SalLanguageServices* s = get != nullptr ? get() : nullptr;
        return s != nullptr && s->Version >= SAL_LANGUAGE_SERVICES_VERSION ? s : nullptr;
    }();
    return services;
}

bool EndsWith(const wchar_t* path, const wchar_t* suffix)
{
    const size_t n = path != nullptr ? wcslen(path) : 0, s = wcslen(suffix);
    return n > s && _wcsicmp(path + n - s, suffix) == 0;
}

bool IsLanguageModulePath(const wchar_t* path)
{
    return EndsWith(path, L".slg");
}

bool IsCatalogOnly(HMODULE module)
{
    const SalLanguageServices* services = LanguageServices();
    return services != nullptr && services->IsCatalogOnly(module);
}

BOOL CALLBACK CollectResourceName(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR param)
{
    auto* out = reinterpret_cast<std::pair<std::vector<WORD>*, std::vector<std::wstring>*>*>(param);
    try
    {
        if (IS_INTRESOURCE(name))
            out->first->push_back(static_cast<WORD>(reinterpret_cast<ULONG_PTR>(name)));
        else
            out->second->emplace_back(name);
    }
    catch (...)
    {
        return FALSE;
    }
    return TRUE;
}
}

class Win32ModuleLoader : public IModuleLoader
{
public:
    HMODULE Load(const wchar_t* path, DWORD flags) override
    {
        if (EndsWith(path, L".json"))
        {
            const SalLanguageServices* services = LanguageServices();
            HMODULE catalog = services != nullptr ? static_cast<HMODULE>(services->Open(path)) : NULL;
            if (catalog == NULL)
                SetLastError(ERROR_FILE_NOT_FOUND);
            return catalog;
        }
        HMODULE module = HANDLES_Q(LoadLibraryExW(path, NULL, flags));
        if (module != NULL)
        {
            if (const SalLanguageServices* services = LanguageServices())
            {
                const DWORD error = GetLastError();
                const wchar_t* text = nullptr;
                size_t length = 0;
                if (IsLanguageModulePath(path) || services->String(module, 0, &text, &length))
                    services->Attach(path, module);
                SetLastError(error);
            }
        }
        return module;
    }

    bool Free(HMODULE module) override
    {
        if (module == NULL)
            return false;
        if (const SalLanguageServices* services = LanguageServices())
        {
            if (services->IsCatalogOnly(module))
            {
                services->Detach(module);
                return true;
            }
            services->Detach(module);
        }
        return HANDLES(FreeLibrary(module)) != FALSE;
    }

    FARPROC GetSymbol(HMODULE module, const char* name) override
    {
        if (IsCatalogOnly(module))
            return nullptr;
        return ::GetProcAddress(module, name);
    }

    HMODULE GetLoaded(const wchar_t* name) override
    {
        return ::GetModuleHandleW(name);
    }

    bool GetResourceData(HMODULE module, const wchar_t* name, const wchar_t* type,
                         const void*& data, DWORD& size) override
    {
        data = nullptr;
        size = 0;
        if (IS_INTRESOURCE(name) && (type == RT_DIALOG || type == RT_MENU || type == RT_ACCELERATOR))
        {
            const SalLanguageServices* services = LanguageServices();
            const void* bytes = nullptr;
            uint32_t length = 0;
            if (services != nullptr &&
                services->Resource(module, static_cast<uint32_t>(reinterpret_cast<ULONG_PTR>(type)),
                                   static_cast<uint32_t>(reinterpret_cast<ULONG_PTR>(name)), &bytes, &length))
            {
                if (bytes != nullptr || type != RT_ACCELERATOR)
                {
                    data = bytes;
                    size = length;
                    return bytes != nullptr;
                }
            }
        }
        if (IsCatalogOnly(module))
            return false;
        HRSRC resource = ::FindResourceW(module, name, type);
        if (resource == NULL)
            return false;
        HGLOBAL loaded = ::LoadResource(module, resource);
        if (loaded == NULL)
            return false;
        data = ::LockResource(loaded);
        size = ::SizeofResource(module, resource);
        return data != nullptr;
    }

    bool LoadStringResource(HMODULE module, UINT id, std::wstring& text) override
    {
        text.clear();
        if (const SalLanguageServices* services = LanguageServices())
        {
            const wchar_t* catalogText = nullptr;
            size_t length = 0;
            if (services->String(module, id, &catalogText, &length))
            {
                if (catalogText == nullptr)
                    return false;
                try
                {
                    text.assign(catalogText, length);
                }
                catch (...)
                {
                    return false;
                }
                return true;
            }
        }
        const wchar_t* direct = nullptr;
        const int length = ::LoadStringW(module, id, reinterpret_cast<LPWSTR>(&direct), 0);
        if (length <= 0 || direct == nullptr)
            return false;
        try
        {
            text.assign(direct, static_cast<size_t>(length));
        }
        catch (...)
        {
            return false;
        }
        return true;
    }

    HINSTANCE ResourceInstance(HMODULE module) override
    {
        return IsCatalogOnly(module) ? ::GetModuleHandleW(NULL) : module;
    }

    bool ListResourceNames(HMODULE module, const wchar_t* type,
                           std::vector<WORD>& ids, std::vector<std::wstring>& names) override
    {
        if (IsCatalogOnly(module))
        {
            ids.clear();
            names.clear();
            return false;
        }
        ids.clear();
        names.clear();
        std::pair<std::vector<WORD>*, std::vector<std::wstring>*> out(&ids, &names);
        return ::EnumResourceNamesW(module, type, CollectResourceName,
                                    reinterpret_cast<LONG_PTR>(&out)) != FALSE;
    }
};

static Win32ModuleLoader g_win32ModuleLoader;

IModuleLoader* gModuleLoader = &g_win32ModuleLoader;

IModuleLoader* GetWin32ModuleLoader()
{
    return &g_win32ModuleLoader;
}
