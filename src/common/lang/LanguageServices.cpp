// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LanguageServices.h"
#include "LanguageCatalog.h"
#include "LanguageResources.h"

#include <map>
#include <memory>
#include <mutex>
#include <vector>
#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

namespace
{
struct AttachedModule
{
    std::shared_ptr<const CLanguageCatalog> Catalog;
    bool CatalogOnly = false;
    unsigned References = 0;
    std::map<std::pair<uint32_t, uint32_t>, std::vector<uint8_t>> Resources;
};

struct Registry
{
    std::mutex Lock;
    std::map<void*, AttachedModule> Modules;

    static Registry* CreateImmortal()
    {
#if defined(_MSC_VER) && defined(_DEBUG)
        const int savedFlag = _CrtSetDbgFlag(_CRTDBG_REPORT_FLAG);
        _CrtSetDbgFlag(savedFlag & ~_CRTDBG_ALLOC_MEM_DF);
        Registry* registry = new Registry;
        _CrtSetDbgFlag(savedFlag);
        return registry;
#else
        return new Registry;
#endif
    }

    static Registry& Get()
    {
        static Registry* registry = CreateImmortal();
        return *registry;
    }
};

bool Attach(const wchar_t* path, void* module)
{
    if (path == nullptr || module == nullptr)
        return false;
    Registry& r = Registry::Get();
    {
        std::lock_guard<std::mutex> guard(r.Lock);
        auto it = r.Modules.find(module);
        if (it != r.Modules.end())
        {
            it->second.References++;
            return true;
        }
    }
    std::shared_ptr<const CLanguageCatalog> catalog = SalLoadLanguageCatalogForModule(path);
    if (catalog == nullptr)
        return false;
    std::lock_guard<std::mutex> guard(r.Lock);
    AttachedModule& m = r.Modules[module];
    if (m.Catalog == nullptr)
        m.Catalog = std::move(catalog);
    m.References++;
    return true;
}

void Detach(void* module)
{
    Registry& r = Registry::Get();
    std::lock_guard<std::mutex> guard(r.Lock);
    auto it = r.Modules.find(module);
    if (it != r.Modules.end() && --it->second.References == 0)
    {
        const bool token = it->second.CatalogOnly;
        r.Modules.erase(it);
        if (token)
            delete static_cast<char*>(module);
    }
}

void* Open(const wchar_t* path)
{
    std::shared_ptr<const CLanguageCatalog> catalog = SalLoadLanguageCatalogForModule(path);
    if (catalog == nullptr)
        return nullptr;
    char* token = new char(0);
    Registry& r = Registry::Get();
    std::lock_guard<std::mutex> guard(r.Lock);
    AttachedModule& m = r.Modules[token];
    m.Catalog = std::move(catalog);
    m.CatalogOnly = true;
    m.References = 1;
    return token;
}

bool IsCatalogOnly(void* module)
{
    Registry& r = Registry::Get();
    std::lock_guard<std::mutex> guard(r.Lock);
    auto it = r.Modules.find(module);
    return it != r.Modules.end() && it->second.CatalogOnly;
}

bool String(void* module, uint32_t id, const wchar_t** text, size_t* length)
{
    Registry& r = Registry::Get();
    std::lock_guard<std::mutex> guard(r.Lock);
    auto it = r.Modules.find(module);
    if (it == r.Modules.end())
        return false;
    const std::wstring* s = it->second.Catalog->FindStringPointer(id);
    if (s == nullptr)
    {
        *text = nullptr;
        *length = 0;
        return true;
    }
    *text = s->c_str();
    *length = s->size();
    return true;
}

bool Resource(void* module, uint32_t type, uint32_t id, const void** data, uint32_t* size)
{
    Registry& r = Registry::Get();
    std::lock_guard<std::mutex> guard(r.Lock);
    auto it = r.Modules.find(module);
    if (it == r.Modules.end())
        return false;
    AttachedModule& m = it->second;
    auto cached = m.Resources.find({type, id});
    if (cached == m.Resources.end())
    {
        std::vector<uint8_t> bytes;
        bool built = false;
        if (type == 5)
        {
            if (const SalLangDialog* d = m.Catalog->FindDialog(id))
                built = SalBuildDialogTemplate(*m.Catalog, *d, bytes);
        }
        else if (type == 4)
        {
            if (const SalLangMenu* menu = m.Catalog->FindMenu(id))
                built = SalBuildMenuTemplate(*menu, bytes);
        }
        else if (type == 9)
        {
            if (const SalLangAcceleratorTable* t = m.Catalog->FindAccelerators(id))
                built = SalBuildAcceleratorTable(*t, bytes);
        }
        if (!built)
        {
            *data = nullptr;
            *size = 0;
            return true;
        }
        cached = m.Resources.emplace(std::make_pair(type, id), std::move(bytes)).first;
    }
    *data = cached->second.data();
    *size = static_cast<uint32_t>(cached->second.size());
    return true;
}

const SalLanguageServices Services = {SAL_LANGUAGE_SERVICES_VERSION, Attach, Detach, String, Resource, Open,
                                      IsCatalogOnly};
}

std::shared_ptr<const CLanguageCatalog> SalFindAttachedLanguageCatalog(void* module)
{
    Registry& r = Registry::Get();
    std::lock_guard<std::mutex> guard(r.Lock);
    auto it = r.Modules.find(module);
    return it != r.Modules.end() ? it->second.Catalog : nullptr;
}

bool SalAttachLanguageCatalog(void* module, const wchar_t* path)
{
    return Attach(path, module);
}

#ifdef _WIN32
extern "C" __declspec(dllexport) const SalLanguageServices* SalGetLanguageServices()
#else
extern "C" __attribute__((visibility("default"))) const SalLanguageServices* SalGetLanguageServices()
#endif
{
    return &Services;
}
