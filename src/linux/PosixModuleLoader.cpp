// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef _WIN32

#include "../common/IModuleLoader.h"
#include "../common/SalModuleResources.h"
#include "../common/SalStringSource.h"
#include "../common/lang/LanguageCatalog.h"
#include "PosixPath.h"

#include <dirent.h>
#include <cstdlib>
#include <dlfcn.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#else
#include <link.h>
#endif
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace
{
bool IsIntResource(const wchar_t* name) { return (reinterpret_cast<uintptr_t>(name) >> 16) == 0; }
uint16_t IntResource(const wchar_t* name) { return uint16_t(reinterpret_cast<uintptr_t>(name)); }

std::string NativePath(const wchar_t* path)
{
    std::string native;
    if (!SalPosixPathFromWide(path, native))
        native = SalUtf8FromWide(path);
    return native;
}

bool EndsWith(const std::wstring& text, const wchar_t* suffix)
{
    const std::wstring s(suffix);
    return text.size() >= s.size() && text.compare(text.size() - s.size(), s.size(), s) == 0;
}

SalLanguageCatalogProvider g_languageCatalogProvider = nullptr;

struct ModuleRecord
{
    std::wstring Path;
    void* Library = nullptr;
    std::shared_ptr<const ISalStringSource> Strings;
    const SalResourceTable* Blobs = nullptr;
    unsigned References = 1;
};

class PosixModuleLoader : public IModuleLoader
{
public:
    HMODULE Load(const wchar_t* path, DWORD flags) override
    {
        (void)flags;
        if (path == nullptr)
            return nullptr;
        std::lock_guard<std::mutex> guard(Lock);
        for (ModuleRecord* m : Modules)
            if (m->Path == path)
            {
                m->References++;
                return Handle(m);
            }
        std::unique_ptr<ModuleRecord> record(new ModuleRecord);
        record->Path = path;
        if (EndsWith(record->Path, L".json"))
        {
            const std::wstring native = SalWideFromUtf8(NativePath(path));
            if (g_languageCatalogProvider != nullptr)
                record->Strings = g_languageCatalogProvider(native.c_str());
            if (record->Strings == nullptr)
            {
                SalSetLastError(ERROR_FILE_NOT_FOUND);
                return nullptr;
            }
        }
        else
        {
            static const bool keepCode = getenv("SALLY_KEEP_PLUGIN_CODE") != nullptr;
            record->Library = dlopen(NativePath(path).c_str(), RTLD_NOW | RTLD_LOCAL | (keepCode ? RTLD_NODELETE : 0));
            if (record->Library == nullptr)
            {
                SalSetLastError(ERROR_FILE_NOT_FOUND);
                return nullptr;
            }
            record->Blobs = TableOf(record->Library);
        }
        Modules.push_back(record.get());
        return Handle(record.release());
    }

    bool Free(HMODULE module) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        ModuleRecord* m = Find(module);
        if (m == nullptr)
            return false;
        if (--m->References != 0)
            return true;
        for (size_t i = 0; i < Modules.size(); i++)
            if (Modules[i] == m)
                Modules.erase(Modules.begin() + long(i));
        if (m->Library != nullptr)
            dlclose(m->Library);
        delete m;
        return true;
    }

    FARPROC GetSymbol(HMODULE module, const char* name) override
    {
        void* library = LibraryOf(module);
        return library != nullptr ? reinterpret_cast<FARPROC>(dlsym(library, name)) : nullptr;
    }

    HMODULE GetLoaded(const wchar_t* name) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        if (name == nullptr)
        {
            if (Main == nullptr)
            {
                Main = new ModuleRecord;
                Main->Library = dlopen(nullptr, RTLD_NOW);
                Main->Blobs = TableOf(Main->Library);
            }
            return Handle(Main);
        }
        const std::wstring wanted(name);
        for (ModuleRecord* m : Modules)
        {
            const size_t slash = m->Path.find_last_of(L"/\\\\");
            const std::wstring file = slash == std::wstring::npos ? m->Path : m->Path.substr(slash + 1);
            if (m->Path == wanted || file == wanted)
                return Handle(m);
        }
        return nullptr;
    }

    bool GetResourceData(HMODULE module, const wchar_t* name, const wchar_t* type, const void*& data,
                         DWORD& size) override
    {
        data = nullptr;
        size = 0;
        const SalResourceTable* table = BlobsOf(module);
        if (table == nullptr)
            return false;
        for (uint32_t i = 0; i < table->Count; i++)
        {
            const SalResourceBlob& b = table->Blobs[i];
            const bool typeMatches = IsIntResource(type) ? (b.Type == nullptr && b.TypeId == IntResource(type))
                                                         : (b.Type != nullptr && std::wstring(b.Type) == type);
            const bool nameMatches = IsIntResource(name) ? (b.Name == nullptr && b.Id == IntResource(name))
                                                         : (b.Name != nullptr && std::wstring(b.Name) == name);
            if (typeMatches && nameMatches)
            {
                data = b.Data;
                size = b.Size;
                return true;
            }
        }
        return false;
    }

    bool LoadStringResource(HMODULE module, UINT id, std::wstring& text) override
    {
        text.clear();
        std::lock_guard<std::mutex> guard(Lock);
        ModuleRecord* m = Find(module);
        if (m == nullptr || m->Strings == nullptr)
            return false;
        return m->Strings->FindString(id, text);
    }

    bool ListResourceNames(HMODULE module, const wchar_t* type, std::vector<WORD>& ids,
                           std::vector<std::wstring>& names) override
    {
        ids.clear();
        names.clear();
        const SalResourceTable* table = BlobsOf(module);
        if (table == nullptr)
            return false;
        for (uint32_t i = 0; i < table->Count; i++)
        {
            const SalResourceBlob& b = table->Blobs[i];
            const bool typeMatches = IsIntResource(type) ? (b.Type == nullptr && b.TypeId == IntResource(type))
                                                         : (b.Type != nullptr && std::wstring(b.Type) == type);
            if (!typeMatches)
                continue;
            if (b.Name == nullptr)
                ids.push_back(b.Id);
            else
                names.push_back(b.Name);
        }
        return !ids.empty() || !names.empty();
    }

    bool PathOf(HMODULE module, std::wstring& path)
    {
        std::lock_guard<std::mutex> guard(Lock);
        ModuleRecord* m = Find(module);
        if (m == nullptr || m == Main)
            return false;
#ifdef __APPLE__
        const char* loaded = nullptr;
        for (uint32_t i = 0; m->Library != nullptr && loaded == nullptr && i < _dyld_image_count(); i++)
        {
            const char* name = _dyld_get_image_name(i);
            if (void* handle = name != nullptr ? dlopen(name, RTLD_LAZY | RTLD_NOLOAD) : nullptr)
            {
                if (handle == m->Library)
                    loaded = name;
                dlclose(handle);
            }
        }
        if (loaded != nullptr)
            path = SalWidePathFromPosix(loaded);
        else
            path = m->Path;
#else
        link_map* map = nullptr;
        if (m->Library != nullptr && dlinfo(m->Library, RTLD_DI_LINKMAP, &map) == 0 && map != nullptr &&
            map->l_name != nullptr && map->l_name[0] != 0)
            path = SalWidePathFromPosix(map->l_name);
        else
            path = m->Path;
#endif
        return true;
    }

private:
    static HMODULE Handle(ModuleRecord* m) { return reinterpret_cast<HMODULE>(m); }
    static const SalResourceTable* TableOf(void* library)
    {
        auto fn = reinterpret_cast<SalModuleResourcesFn>(dlsym(library, SAL_MODULE_RESOURCES_SYMBOL));
        return fn != nullptr ? fn() : nullptr;
    }
    ModuleRecord* Find(HMODULE module)
    {
        ModuleRecord* wanted = reinterpret_cast<ModuleRecord*>(module);
        if (wanted != nullptr && wanted == Main)
            return Main;
        for (ModuleRecord* m : Modules)
            if (m == wanted)
                return m;
        return nullptr;
    }
    void* LibraryOf(HMODULE module)
    {
        std::lock_guard<std::mutex> guard(Lock);
        ModuleRecord* m = Find(module);
        return m != nullptr ? m->Library : nullptr;
    }
    const SalResourceTable* BlobsOf(HMODULE module)
    {
        {
            std::lock_guard<std::mutex> guard(Lock);
            if (ModuleRecord* m = Find(module))
                return m->Blobs;
        }
        Dl_info info{};
        if (module == nullptr || dladdr(reinterpret_cast<void*>(module), &info) == 0 || info.dli_fbase != reinterpret_cast<void*>(module) ||
            info.dli_fname == nullptr)
            return nullptr;
        void* library = dlopen(info.dli_fname, RTLD_NOW | RTLD_NOLOAD);
        if (library == nullptr)
            return nullptr;
        const SalResourceTable* table = TableOf(library);
        dlclose(library);
        return table;
    }

    std::mutex Lock;
    std::vector<ModuleRecord*> Modules;
    ModuleRecord* Main = nullptr;
};

PosixModuleLoader g_posixModuleLoader;
}

IModuleLoader* GetPosixModuleLoader() { return &g_posixModuleLoader; }

void SalSetLanguageCatalogProvider(SalLanguageCatalogProvider provider)
{
    g_languageCatalogProvider = provider;
}

const SalModuleVersionInfo* SalGetModuleVersion(HMODULE module)
{
    void* symbol = reinterpret_cast<void*>(g_posixModuleLoader.GetSymbol(module, SAL_MODULE_VERSION_SYMBOL));
    auto fn = reinterpret_cast<SalModuleVersionFn>(symbol);
    return fn != nullptr ? fn() : nullptr;
}

bool SalGetModulePath(HMODULE module, std::wstring& path)
{
    return g_posixModuleLoader.PathOf(module, path);
}

std::vector<std::wstring> SalListCatalogLanguages(const wchar_t* directory)
{
    std::vector<std::wstring> files;
    if (DIR* dir = opendir(NativePath(directory).c_str()))
    {
        while (dirent* entry = readdir(dir))
            files.push_back(SalWideFromUtf8(entry->d_name));
        closedir(dir);
    }
    return SalCatalogLanguages(files);
}

#endif
