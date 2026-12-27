// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "common/IModuleLoader.h"
#include "common/SalModuleResources.h"
#include "common/lang/LanguageServices.h"
#include "linux/PosixPath.h"

#include <dlfcn.h>
#include <cstdint>
#include <cwchar>

namespace
{
class PluginModuleLoader final : public IModuleLoader
{
public:
    HMODULE Load(const wchar_t* path, DWORD flags) override { return LoadLibraryExW(path, nullptr, flags); }
    bool Free(HMODULE module) override { return FreeLibrary(module) != FALSE; }
    FARPROC GetSymbol(HMODULE module, const char* name) override { return GetProcAddress(module, name); }
    HMODULE GetLoaded(const wchar_t*) override { return nullptr; }
    bool GetResourceData(HMODULE module, const wchar_t* name, const wchar_t* type, const void*& data, DWORD& size) override
    {
        data = nullptr;
        size = 0;
        Dl_info info{};
        if (module == nullptr || type == nullptr || name == nullptr || dladdr(static_cast<const void*>(module), &info) == 0 ||
            info.dli_fname == nullptr)
            return false;
        void* library = dlopen(info.dli_fname, RTLD_NOW | RTLD_NOLOAD);
        if (library == nullptr)
            return false;
        const auto table_of = reinterpret_cast<SalModuleResourcesFn>(dlsym(library, SAL_MODULE_RESOURCES_SYMBOL));
        const SalResourceTable* table = table_of != nullptr ? table_of() : nullptr;
        dlclose(library);
        if (table == nullptr)
            return false;
        const auto number = [](const wchar_t* text) { return (reinterpret_cast<uintptr_t>(text) >> 16) == 0; };
        const auto id = [](const wchar_t* text) { return static_cast<uint16_t>(reinterpret_cast<uintptr_t>(text)); };
        for (uint32_t i = 0; i < table->Count; i++)
        {
            const SalResourceBlob& b = table->Blobs[i];
            const bool typeMatches = number(type) ? (b.Type == nullptr && b.TypeId == id(type))
                                                  : (b.Type != nullptr && wcscmp(b.Type, type) == 0);
            const bool nameMatches = number(name) ? (b.Name == nullptr && b.Id == id(name))
                                                  : (b.Name != nullptr && wcscmp(b.Name, name) == 0);
            if (typeMatches && nameMatches)
            {
                data = b.Data;
                size = static_cast<DWORD>(b.Size);
                return true;
            }
        }
        return false;
    }
    bool LoadStringResource(HMODULE module, UINT id, std::wstring& text) override
    {
        static const SalLanguageServices* const services = [] {
            const auto get = reinterpret_cast<SalGetLanguageServicesFn>(dlsym(RTLD_DEFAULT, SAL_LANGUAGE_SERVICES_EXPORT));
            return get != nullptr ? get() : nullptr;
        }();
        text.clear();
        const wchar_t* found = nullptr;
        size_t length = 0;
        if (services == nullptr || !services->String(module, id, &found, &length) || found == nullptr)
            return false;
        text.assign(found, length);
        return true;
    }
};
}

IModuleLoader* GetPosixModuleLoader()
{
    static PluginModuleLoader loader;
    return &loader;
}

IModuleLoader* gModuleLoader = GetPosixModuleLoader();

bool SalGetModulePath(HMODULE module, std::wstring& path)
{
    Dl_info info{};
    if (module == nullptr || dladdr(static_cast<const void*>(module), &info) == 0 || info.dli_fname == nullptr)
        return false;
    path = SalWideFromUtf8(info.dli_fname);
    return true;
}
