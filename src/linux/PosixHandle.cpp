// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PosixHandle.h"
#include "common/SalSync.h"

#include <dlfcn.h>
#include <sys/stat.h>
#include <mutex>
#include <unistd.h>
#include <unordered_set>

struct SalPosixHandleTable
{
    std::mutex lock;
    std::unordered_set<CSalPosixFdHandle*> handles;
};

#ifdef SAL_POSIX_PLUGIN
SalPosixHandleTable* SalPosixLocalHandleTable()
{
    static sal_sync_detail::Undestroyed<SalPosixHandleTable> table;
    return &table.Value;
}
#else
extern "C" __attribute__((visibility("default"))) SalPosixHandleTable* SalPosixProcessHandleTable()
{
    static sal_sync_detail::Undestroyed<SalPosixHandleTable> table;
    return &table.Value;
}
#endif

namespace
{
SalPosixHandleTable& Table()
{
#ifdef SAL_POSIX_PLUGIN
    static SalPosixHandleTable* table = [] {
        using Fn = SalPosixHandleTable* (*)();
        auto program = reinterpret_cast<Fn>(dlsym(RTLD_DEFAULT, "SalPosixProcessHandleTable"));
        return program != nullptr ? program() : SalPosixLocalHandleTable();
    }();
    return *table;
#else
    return *SalPosixProcessHandleTable();
#endif
}
std::mutex& Lock() { return Table().lock; }
std::unordered_set<CSalPosixFdHandle*>& Handles() { return Table().handles; }
}

HANDLE SalPosixWrapFd(int fd, const std::string& path, bool deleteOnClose)
{
    if (fd < 0)
        return nullptr;
    CSalPosixFdHandle* handle = new CSalPosixFdHandle;
    handle->Fd = fd;
    handle->Path = path;
    handle->DeleteOnClose = deleteOnClose;
    std::lock_guard<std::mutex> guard(Lock());
    Handles().insert(handle);
    return reinterpret_cast<HANDLE>(handle);
}

CSalPosixFdHandle* SalPosixFdHandleOf(HANDLE handle)
{
    std::lock_guard<std::mutex> guard(Lock());
    CSalPosixFdHandle* h = reinterpret_cast<CSalPosixFdHandle*>(handle);
    return Handles().count(h) != 0 ? h : nullptr;
}

int SalPosixFdOf(HANDLE handle)
{
    const CSalPosixFdHandle* h = SalPosixFdHandleOf(handle);
    return h != nullptr ? h->Fd : -1;
}

bool SalPosixCloseFdHandle(HANDLE handle)
{
    CSalPosixFdHandle* h = reinterpret_cast<CSalPosixFdHandle*>(handle);
    {
        std::lock_guard<std::mutex> guard(Lock());
        if (Handles().erase(h) == 0)
            return false;
    }
    static_assert(UTIME_OMIT == UTIME_OMIT_VALUE, "UTIME_OMIT");
    if (h->TimesSet)
        futimens(h->Fd, h->Times);
    const bool closed = close(h->Fd) == 0;
    if (h->DeleteOnClose)
        unlink(h->Path.c_str());
    delete h;
    return closed;
}
