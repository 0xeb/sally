// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>

struct SalResourceBlob
{
    const wchar_t* Type;
    uint16_t TypeId;
    const wchar_t* Name;
    uint16_t Id;
    const unsigned char* Data;
    uint32_t Size;
};

struct SalResourceTable
{
    uint32_t Count;
    const SalResourceBlob* Blobs;
};

struct SalModuleVersionInfo
{
    uint16_t Major;
    uint16_t Minor;
    uint16_t Patch;
    uint16_t Build;
    const wchar_t* Text;
};

typedef const SalResourceTable* (*SalModuleResourcesFn)();
typedef const SalModuleVersionInfo* (*SalModuleVersionFn)();

#define SAL_MODULE_RESOURCES_SYMBOL "SalModuleResources"
#define SAL_MODULE_VERSION_SYMBOL "SalModuleVersion"

#if defined(_WIN32)
#define SAL_MODULE_EXPORT extern "C" __declspec(dllexport)
#else
#define SAL_MODULE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

#define SAL_DEFINE_MODULE_VERSION(major, minor, patch, build, text)                           \
    SAL_MODULE_EXPORT const SalModuleVersionInfo* SalModuleVersion()                          \
    {                                                                                         \
        static const SalModuleVersionInfo version = {(major), (minor), (patch), (build), (text)}; \
        return &version;                                                                      \
    }
