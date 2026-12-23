// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "common/IFileSystem.h"
#include "linux/PosixFileServices.h"
#include "linux/PosixPath.h"

#include <dlfcn.h>
#include <map>
#include <mutex>
#include <string>

namespace
{
IFileSystem& Fs()
{
    static IFileSystem* fs = GetPosixFileSystem();
    return *fs;
}

std::wstring Native(LPCWSTR path)
{
    std::wstring p = path != nullptr ? path : L"";
    for (wchar_t& c : p)
        if (c == L'\\')
            c = L'/';
    return p;
}

BOOL Result(const FileResult& r)
{
    if (!r.success)
        SetLastError(r.errorCode);
    return r.success ? TRUE : FALSE;
}

struct LoadedModule
{
    void* library = nullptr;
    unsigned loads = 0;
};
std::mutex modulesLock;
std::map<HMODULE, LoadedModule>& Modules()
{
    static std::map<HMODULE, LoadedModule> modules;
    return modules;
}
}

DWORD GetFileAttributesW(LPCWSTR path) { return Fs().GetFileAttributes(Native(path).c_str()); }
BOOL SetFileAttributesW(LPCWSTR path, DWORD attributes) { return Result(Fs().SetFileAttributes(Native(path).c_str(), attributes)); }
HANDLE CreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags,
                   HANDLE templateFile)
{
    return Fs().CreateFile(Native(path).c_str(), access, share, security, disposition, flags, templateFile);
}
BOOL CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES) { return Result(Fs().CreateDirectory(Native(path).c_str())); }
BOOL RemoveDirectoryW(LPCWSTR path) { return Result(Fs().RemoveDirectory(Native(path).c_str())); }
BOOL DeleteFileW(LPCWSTR path) { return Result(Fs().DeleteFile(Native(path).c_str())); }
BOOL MoveFileW(LPCWSTR source, LPCWSTR target) { return Result(Fs().MoveFile(Native(source).c_str(), Native(target).c_str())); }
HANDLE FindFirstFileW(LPCWSTR pattern, LPWIN32_FIND_DATAW data) { return Fs().FindFirstFile(Native(pattern).c_str(), data); }
BOOL FindNextFileW(HANDLE find, LPWIN32_FIND_DATAW data) { return Fs().FindNextFile(find, data); }
BOOL FindClose(HANDLE find) { return Result(Fs().CloseFind(find)); }
BOOL CloseHandle(HANDLE handle)
{
    if (handle == nullptr || handle == INVALID_HANDLE_VALUE)
    {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    if (handle == GetCurrentProcess() || handle == GetCurrentThread())
        return TRUE;
    return Result(Fs().CloseFileHandle(handle));
}
BOOL GetFileSizeEx(HANDLE file, LARGE_INTEGER* size)
{
    uint64_t value = 0;
    if (!Result(Fs().GetHandleFileSize(file, &value)))
        return FALSE;
    size->QuadPart = static_cast<LONGLONG>(value);
    return TRUE;
}
DWORD GetFileSize(HANDLE file, LPDWORD high)
{
    uint64_t value = 0;
    if (!Result(Fs().GetHandleFileSize(file, &value)))
        return INVALID_FILE_SIZE;
    if (high != nullptr)
        *high = static_cast<DWORD>(value >> 32);
    return static_cast<DWORD>(value);
}
BOOL SetFilePointerEx(HANDLE file, LARGE_INTEGER distance, LARGE_INTEGER* position, DWORD method)
{
    uint64_t at = 0;
    if (!Result(Fs().SeekHandle(file, distance.QuadPart, method, &at)))
        return FALSE;
    if (position != nullptr)
        position->QuadPart = static_cast<LONGLONG>(at);
    return TRUE;
}
BOOL ReadFile(HANDLE file, LPVOID buffer, DWORD count, LPDWORD read, LPOVERLAPPED)
{
    DWORD done = 0;
    const BOOL ok = Result(Fs().ReadFromHandle(file, buffer, count, &done));
    if (read != nullptr)
        *read = done;
    return ok;
}
BOOL WriteFile(HANDLE file, LPCVOID buffer, DWORD count, LPDWORD written, LPOVERLAPPED)
{
    DWORD done = 0;
    const BOOL ok = Result(Fs().WriteToHandle(file, buffer, count, &done));
    if (written != nullptr)
        *written = done;
    return ok;
}
BOOL GetDiskFreeSpaceExW(LPCWSTR path, ULARGE_INTEGER* available, ULARGE_INTEGER* total, ULARGE_INTEGER* totalFree)
{
    uint64_t freeBytes = 0, all = 0;
    if (!Result(Fs().GetDiskFree(Native(path).c_str(), &freeBytes, &all)))
        return FALSE;
    if (available != nullptr)
        available->QuadPart = freeBytes;
    if (total != nullptr)
        total->QuadPart = all;
    if (totalFree != nullptr)
        totalFree->QuadPart = freeBytes;
    return TRUE;
}

bool SalPosixSystemPath(LPCWSTR path, std::string& systemPath)
{
    systemPath.clear();
    return SalPosixPathFromWide(Native(path).c_str(), systemPath);
}

HMODULE LoadLibraryExW(LPCWSTR path, HANDLE, DWORD)
{
    std::string file;
    if (!SalPosixPathFromWide(Native(path).c_str(), file))
    {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return nullptr;
    }
    static const bool keepCode = getenv("SALLY_KEEP_PLUGIN_CODE") != nullptr;
    void* library = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL | (keepCode ? RTLD_NODELETE : 0));
    if (library == nullptr)
    {
        SetLastError(Fs().GetFileAttributes(Native(path).c_str()) == INVALID_FILE_ATTRIBUTES ? ERROR_MOD_NOT_FOUND : ERROR_BAD_FORMAT);
        return nullptr;
    }
    void* probe = dlsym(library, "SalamanderPluginEntry");
    Dl_info info{};
    HMODULE module = probe != nullptr && dladdr(probe, &info) != 0 ? static_cast<HMODULE>(info.dli_fbase)
                                                                    : static_cast<HMODULE>(library);
    std::lock_guard<std::mutex> lock(modulesLock);
    LoadedModule& loaded = Modules()[module];
    if (loaded.library != nullptr)
        dlclose(library);
    else
        loaded.library = library;
    ++loaded.loads;
    return module;
}
HMODULE LoadLibraryW(LPCWSTR path) { return LoadLibraryExW(path, nullptr, 0); }
BOOL FreeLibrary(HMODULE module)
{
    void* library = nullptr;
    {
        std::lock_guard<std::mutex> lock(modulesLock);
        auto found = Modules().find(module);
        if (found == Modules().end())
        {
            SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
        if (--found->second.loads != 0)
            return TRUE;
        library = found->second.library;
        Modules().erase(found);
    }
    return dlclose(library) == 0 ? TRUE : FALSE;
}
FARPROC GetProcAddress(HMODULE module, LPCSTR name)
{
    void* library = RTLD_DEFAULT;
    if (module != nullptr)
    {
        std::lock_guard<std::mutex> lock(modulesLock);
        auto found = Modules().find(module);
        library = found != Modules().end() ? found->second.library : static_cast<void*>(module);
    }
    return reinterpret_cast<FARPROC>(dlsym(library, name));
}
