// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>

struct SalLanguageServices
{
    uint32_t Version;
    bool (*Attach)(const wchar_t* path, void* module);
    void (*Detach)(void* module);
    bool (*String)(void* module, uint32_t id, const wchar_t** text, size_t* length);
    bool (*Resource)(void* module, uint32_t type, uint32_t id, const void** data, uint32_t* size);

    void* (*Open)(const wchar_t* path);
    bool (*IsCatalogOnly)(void* module);
};

#define SAL_LANGUAGE_SERVICES_VERSION 2u
#define SAL_LANGUAGE_SERVICES_EXPORT "SalGetLanguageServices"
typedef const SalLanguageServices* (*SalGetLanguageServicesFn)();

#ifdef __cplusplus
#include <memory>
class CLanguageCatalog;
std::shared_ptr<const CLanguageCatalog> SalFindAttachedLanguageCatalog(void* module);
bool SalAttachLanguageCatalog(void* module, const wchar_t* path);
#endif
