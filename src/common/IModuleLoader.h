// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>
#include "SalWinTypes.h"

class IModuleLoader
{
public:
    virtual ~IModuleLoader() = default;

    virtual HMODULE Load(const wchar_t* path, DWORD flags = 0) = 0;
    virtual bool Free(HMODULE module) = 0;
    virtual FARPROC GetSymbol(HMODULE module, const char* name) = 0;
    virtual HMODULE GetLoaded(const wchar_t* name) = 0;

    virtual bool GetResourceData(HMODULE module, const wchar_t* name, const wchar_t* type,
                                 const void*& data, DWORD& size) = 0;
    virtual bool LoadStringResource(HMODULE module, UINT id, std::wstring& text)
    { (void)module; (void)id; text.clear(); return false; }
    virtual HINSTANCE ResourceInstance(HMODULE module) { return module; }
    virtual bool ListResourceNames(HMODULE module, const wchar_t* type,
                                   std::vector<WORD>& ids, std::vector<std::wstring>& names)
    { (void)module; (void)type; ids.clear(); names.clear(); return false; }
};

extern IModuleLoader* gModuleLoader;

IModuleLoader* GetWin32ModuleLoader();

#ifndef _WIN32
IModuleLoader* GetPosixModuleLoader();
struct SalModuleVersionInfo;
const SalModuleVersionInfo* SalGetModuleVersion(HMODULE module);
bool SalGetModulePath(HMODULE module, std::wstring& path);
std::vector<std::wstring> SalListCatalogLanguages(const wchar_t* directory);
#endif

inline int LoadStringResourceTo(HMODULE module, UINT id, wchar_t* buffer, int capacity)
{
    if (buffer == nullptr || capacity <= 0)
        return 0;
    buffer[0] = L'\0';
    std::wstring text;
    if (capacity < 2 || !gModuleLoader->LoadStringResource(module, id, text))
        return 0;
    const size_t length = text.size() < static_cast<size_t>(capacity - 1) ? text.size()
                                                                          : static_cast<size_t>(capacity - 1);
    text.copy(buffer, length);
    buffer[length] = L'\0';
    return static_cast<int>(length);
}
