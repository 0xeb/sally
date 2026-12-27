// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalWin32Posix.h"
#include "common/IFileSystem.h"
#include "common/SalSync.h"
#include "linux/PosixFileServices.h"
#include "linux/PosixPath.h"

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <copyfile.h>
#else
#include <sys/xattr.h>
#include <vector>
#endif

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
std::mutex& modulesLock()
{
    static sal_sync_detail::Undestroyed<std::mutex> lock;
    return lock.Value;
}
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
BOOL CopyFileW(LPCWSTR source, LPCWSTR target, BOOL failIfExists)
{
    return Result(Fs().CopyFile(Native(source).c_str(), Native(target).c_str(), failIfExists != FALSE));
}
BOOL MoveFileExW(LPCWSTR source, LPCWSTR target, DWORD flags)
{
    MoveFlags how = MoveFlags::None;
    if ((flags & MOVEFILE_REPLACE_EXISTING) != 0)
        how = how | MoveFlags::ReplaceExisting;
    if ((flags & MOVEFILE_COPY_ALLOWED) != 0)
        how = how | MoveFlags::CopyAllowed;
    if ((flags & MOVEFILE_WRITE_THROUGH) != 0)
        how = how | MoveFlags::WriteThrough;
    return Result(Fs().MoveFileWithFlags(Native(source).c_str(), Native(target).c_str(), how));
}
BOOL FlushFileBuffers(HANDLE file) { return Result(Fs().FlushHandle(file)); }
BOOL ReplaceFileW(LPCWSTR replaced, LPCWSTR replacement, LPCWSTR backup, DWORD, LPVOID, LPVOID)
{
    std::string to, from;
    if (backup != nullptr || !SalPosixPathFromWide(Native(replaced).c_str(), to) ||
        !SalPosixPathFromWide(Native(replacement).c_str(), from))
    {
        SetLastError(backup != nullptr ? ERROR_NOT_SUPPORTED : ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    char resolved[PATH_MAX];
    if (realpath(to.c_str(), resolved) != nullptr)
        to = resolved;
    struct stat old{};
    if (stat(to.c_str(), &old) != 0)
    {
        SetLastError(ERROR_FILE_NOT_FOUND);
        return FALSE;
    }
    if ((GetFileAttributesW(replaced) & FILE_ATTRIBUTE_READONLY) != 0)
    {
        SetLastError(ERROR_ACCESS_DENIED);
        return FALSE;
    }
    const std::string given = from;
    if (struct stat fresh{}; stat(from.c_str(), &fresh) == 0 && fresh.st_dev != old.st_dev)
    {
        from = to + ".sal" + std::to_string(getpid()) + ".tmp";
        if (!CopyFileW(replacement, SalWidePathFromPosix(from).c_str(), TRUE))
            return FALSE;
    }
#ifdef __APPLE__
    copyfile(to.c_str(), from.c_str(), nullptr, COPYFILE_ACL | COPYFILE_XATTR);
#else
    if (const ssize_t size = listxattr(to.c_str(), nullptr, 0); size > 0)
    {
        std::vector<char> names(static_cast<size_t>(size));
        const ssize_t got = listxattr(to.c_str(), names.data(), names.size());
        for (ssize_t at = 0; at < got; at += static_cast<ssize_t>(strlen(&names[static_cast<size_t>(at)])) + 1)
        {
            const char* name = &names[static_cast<size_t>(at)];
            const ssize_t length = getxattr(to.c_str(), name, nullptr, 0);
            std::vector<char> value(static_cast<size_t>(length > 0 ? length : 0));
            if (length >= 0 && getxattr(to.c_str(), name, value.data(), value.size()) == length)
                (void)!setxattr(from.c_str(), name, value.data(), value.size(), 0);
        }
    }
#endif
    (void)!chown(from.c_str(), old.st_uid, old.st_gid);
    chmod(from.c_str(), old.st_mode & 07777);
    if (rename(from.c_str(), to.c_str()) != 0)
    {
        const DWORD error = errno == EACCES || errno == EPERM ? ERROR_ACCESS_DENIED : ERROR_UNABLE_TO_MOVE_REPLACEMENT;
        if (from != given)
            unlink(from.c_str());
        SetLastError(error);
        return FALSE;
    }
    if (from != given)
        unlink(given.c_str());
    return TRUE;
}
BOOL GetFileAttributesExW(LPCWSTR path, GET_FILEEX_INFO_LEVELS, LPVOID data)
{
    if (path == nullptr || data == nullptr)
    {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    FileInfo info{};
    if (!Result(Fs().GetFileInfo(Native(path).c_str(), info)))
        return FALSE;
    auto* out = static_cast<WIN32_FILE_ATTRIBUTE_DATA*>(data);
    *out = {};
    out->dwFileAttributes = info.attributes;
    auto time = [](std::uint64_t ticks) { return FILETIME{static_cast<DWORD>(ticks), static_cast<DWORD>(ticks >> 32)}; };
    out->ftCreationTime = time(info.creationTime);
    out->ftLastAccessTime = out->ftLastWriteTime = time(info.lastWriteTime);
    out->nFileSizeHigh = static_cast<DWORD>(info.size >> 32);
    out->nFileSizeLow = static_cast<DWORD>(info.size);
    return TRUE;
}
HANDLE FindFirstFileW(LPCWSTR pattern, LPWIN32_FIND_DATAW data) { return Fs().FindFirstFile(Native(pattern).c_str(), data); }
BOOL FindNextFileW(HANDLE find, LPWIN32_FIND_DATAW data) { return Fs().FindNextFile(find, data); }
BOOL FindClose(HANDLE find) { return Result(Fs().CloseFind(find)); }
namespace
{
std::mutex& eventsLock()
{
    static sal_sync_detail::Undestroyed<std::mutex> lock;
    return lock.Value;
}
std::set<HANDLE>& Events()
{
    static sal_sync_detail::Undestroyed<std::set<HANDLE>> events;
    return events.Value;
}
}
HANDLE CreateEventW(LPSECURITY_ATTRIBUTES, BOOL manualReset, BOOL initialState, LPCWSTR name)
{
    if (name != nullptr)
    {
        SetLastError(ERROR_NOT_SUPPORTED);
        return nullptr;
    }
    HANDLE event = SalCreateEvent(manualReset != FALSE, initialState != FALSE);
    std::lock_guard<std::mutex> lock(eventsLock());
    Events().insert(event);
    return event;
}
BOOL SetEvent(HANDLE event) { return SalSetEvent(event) ? TRUE : FALSE; }
BOOL ResetEvent(HANDLE event) { return SalResetEvent(event) ? TRUE : FALSE; }
BOOL CloseHandle(HANDLE handle)
{
    {
        std::unique_lock<std::mutex> lock(eventsLock());
        if (Events().erase(handle) != 0)
        {
            lock.unlock();
            return SalCloseEvent(handle) ? TRUE : FALSE;
        }
    }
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
    std::lock_guard<std::mutex> lock(modulesLock());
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
        std::lock_guard<std::mutex> lock(modulesLock());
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
    if (auto unloading = reinterpret_cast<void (*)()>(dlsym(library, "SalPosixModuleUnloading")))
        unloading();
    return dlclose(library) == 0 ? TRUE : FALSE;
}
FARPROC GetProcAddress(HMODULE module, LPCSTR name)
{
    void* library = RTLD_DEFAULT;
    if (module != nullptr)
    {
        std::lock_guard<std::mutex> lock(modulesLock());
        auto found = Modules().find(module);
        library = found != Modules().end() ? found->second.library : static_cast<void*>(module);
    }
    return reinterpret_cast<FARPROC>(dlsym(library, name));
}
