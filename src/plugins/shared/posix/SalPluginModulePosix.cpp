// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "SalWin32PosixGdi.h"
#include "common/IEnvironment.h"
#include "common/IFileEnumerator.h"
#include "common/IFileSystem.h"
#include "common/IPathService.h"
#include "linux/PosixFileServices.h"
#include "linux/PosixSettingsServices.h"
#include "plugins/shared/spl_base.h"

#include <dlfcn.h>

CPluginInterfaceAbstract* WINAPI SalamanderPluginEntry(CSalamanderPluginEntryAbstract* salamander);
int WINAPI SalamanderPluginGetReqVer();
#ifdef __APPLE__
__attribute__((weak)) int WINAPI SalamanderPluginGetSDKVer() { return SalamanderPluginGetReqVer(); }
__attribute__((weak)) BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }
#define SAL_PLUGIN_ASM(name) __asm__("_" name)
#else
int WINAPI SalamanderPluginGetSDKVer() __attribute__((weak));
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) __attribute__((weak));
#define SAL_PLUGIN_ASM(name) __asm__(name)
#endif

#define SAL_PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))

SAL_PLUGIN_EXPORT CPluginInterfaceAbstract* SalPluginExportEntry(CSalamanderPluginEntryAbstract* salamander) SAL_PLUGIN_ASM("SalamanderPluginEntry");
SAL_PLUGIN_EXPORT int SalPluginExportGetReqVer() SAL_PLUGIN_ASM("SalamanderPluginGetReqVer");
SAL_PLUGIN_EXPORT int SalPluginExportGetSDKVer() SAL_PLUGIN_ASM("SalamanderPluginGetSDKVer");

SAL_PLUGIN_EXPORT void* SalPluginBitmapSurface(HBITMAP bitmap);
void* SalPluginBitmapSurface(HBITMAP bitmap) { return SalPosixBitmapSurface(bitmap); }

CPluginInterfaceAbstract* SalPluginExportEntry(CSalamanderPluginEntryAbstract* salamander) { return SalamanderPluginEntry(salamander); }
int SalPluginExportGetReqVer() { return SalamanderPluginGetReqVer(); }
int SalPluginExportGetSDKVer() { return SalamanderPluginGetSDKVer != nullptr ? SalamanderPluginGetSDKVer() : SalamanderPluginGetReqVer(); }

IFileSystem* gFileSystem = GetPosixFileSystem();
IFileEnumerator* gFileEnumerator = GetPosixFileEnumerator();
IPathService* gPathService = GetPosixPathService();
IEnvironment* gEnvironment = GetPosixEnvironment();

namespace
{
HINSTANCE Self()
{
    Dl_info info{};
    return dladdr(reinterpret_cast<void*>(&SalPluginExportEntry), &info) != 0 ? static_cast<HINSTANCE>(info.dli_fbase) : nullptr;
}

__attribute__((constructor)) void Attach()
{
    if (DllMain != nullptr)
        DllMain(Self(), DLL_PROCESS_ATTACH, nullptr);
}

__attribute__((destructor)) void Detach()
{
    if (DllMain != nullptr)
        DllMain(Self(), DLL_PROCESS_DETACH, nullptr);
}
}
