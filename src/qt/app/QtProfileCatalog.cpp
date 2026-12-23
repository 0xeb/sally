// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtProfileCatalog.h"
#include "common/SalSync.h"
#include "registry_names.h"
#ifdef _WIN32
#include "common/IProcess.h"
#else
#include "linux/PosixPath.h"
#include "linux/PosixSettingsServices.h"
#include <QFile>
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace sally::qt
{
    QtProfileCatalog::QtProfileCatalog(IRegistry& registry, std::wstring storeFile)
        : registry_(registry), storeFile_(std::move(storeFile)) {}

    struct QtProfileCatalog::Usage
    {
#ifdef _WIN32
        HANDLE handle = nullptr;
        ~Usage()
        {
            if (handle)
                SalCloseMutex(handle);
        }
#else
        int handle = -1;
        ~Usage()
        {
            if (handle >= 0)
                close(handle);
        }
#endif
    };

    QtProfileCatalog::~QtProfileCatalog() = default;

    RegistryResult QtProfileCatalog::Access(bool write, const Operation& operation)
    {
        const auto apply = [&](IRegistry& registry)
        {
            profile::Store store(registry, SAL_REG_ROOT_SALLY_CURRENT_W);
            return operation(store);
        };
#ifdef _WIN32
        (void)write;
        HANDLE mutex = SalOpenNamedMutexForWait((prefix_ + L".Catalog").c_str());
        if (!mutex)
            return RegistryResult::Error(GetLastError());
        const DWORD wait = SalWaitForSingleObject(mutex, 5000);
        const bool held = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
        struct Release
        {
            HANDLE mutex;
            bool held;
            ~Release()
            {
                if (held)
                    SalReleaseMutex(mutex);
                SalCloseMutex(mutex);
            }
        } release{mutex, held};
        if (!held)
            return RegistryResult::Error(wait == WAIT_TIMEOUT ? ERROR_BUSY : GetLastError());
        return apply(registry_);
#else
        return write ? UpdatePosixRegistry(registry_, apply) : InspectPosixRegistry(registry_, apply);
#endif
    }

    RegistryResult QtProfileCatalog::AcquireUsage(const std::wstring& name, std::shared_ptr<Usage>& lease)
    {
        auto hold = std::make_shared<Usage>();
#ifdef _WIN32
        hold->handle = SalOpenNamedMutexForWait(profile::ProfileUsageName(prefix_, name).c_str());
        if (!hold->handle)
            return RegistryResult::Error(GetLastError());
#else
        if (!name.empty())
        {
            const auto path = QFile::encodeName(QString::fromStdWString(profile::ProfileUsageName(storeFile_, name)));
            hold->handle = open(path.constData(), O_CREAT | O_RDONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
            if (hold->handle < 0)
                return RegistryResult::Error(SalWin32ErrorFromErrno(errno));
            if (flock(hold->handle, LOCK_SH | LOCK_NB) != 0)
                return RegistryResult::Error(errno == EWOULDBLOCK ? ERROR_BUSY : SalWin32ErrorFromErrno(errno));
        }
#endif
        lease = std::move(hold);
        return RegistryResult::Ok();
    }

    RegistryResult QtProfileCatalog::Start(const std::wstring& requested, bool specified)
    {
#ifdef _WIN32
        std::wstring sid;
        std::vector<uint8_t> binary;
        auto user = GetWin32Process()->GetCurrentUserId(binary, sid);
        if (!user.success)
            return RegistryResult::Error(user.errorCode);
        prefix_ = profile::ProfileObjectPrefix(sid, SAL_REG_ROOT_SALLY_CURRENT_W);
#else
        if (specified && requested.empty())
            return RegistryResult::Ok();
        if (!specified)
        {
            std::wstring remembered;
            auto result = Access(false, [&](profile::Store& store)
                                 { return store.ReadStartup(remembered); });
            if (!result.success || remembered.empty())
                return result;
        }
#endif
        return Access(true, [&](profile::Store& store)
                      {
        std::wstring remembered;
        if (!specified)
        {
            auto result = store.ReadStartup(remembered);
            if (!result.success) return result;
        }
        auto name = profile::ResolveStartup(requested, specified, remembered, true);
        auto result = AcquireUsage(name, usage_);
        if (result.success) active_ = std::move(name);
        return result; });
    }

    RegistryResult QtProfileCatalog::List(std::vector<std::wstring>& names, std::wstring& startup)
    {
        return Access(false, [&](profile::Store& store)
                      {
        auto result = store.List(names);
        if (!result.success) return result;
        if (!pending_) return store.ReadStartup(startup);
        startup = *pending_;
        return RegistryResult::Ok(); });
    }

    RegistryResult QtProfileCatalog::SaveChoice()
    {
        if (!pending_)
            return RegistryResult::Ok();
        auto result = Access(true, [&](profile::Store& store)
                             {
#ifndef _WIN32
        if (!unknownPeer || unknownPeer()) return RegistryResult::Error(ERROR_BUSY);
#endif
        return store.WriteStartup(*pending_); });
        if (result.success)
            pending_.reset();
        return result;
    }

    RegistryResult QtProfileCatalog::ApplyChoice(const std::wstring& choice)
    {
        const auto result = Access(false, [&](profile::Store& store)
                                   {
        std::vector<std::wstring> names;
        const auto status = store.List(names);
        if (!status.success) return status;
        if (!choice.empty() && std::none_of(names.begin(), names.end(), [&](const auto& name) { return profile::SameProfile(choice, name); }))
            return RegistryResult::Error(ERROR_FILE_NOT_FOUND);
        return RegistryResult::Ok(); });
        if (result.success)
            pending_ = choice;
        return result;
    }

    RegistryResult QtProfileCatalog::Create(const std::wstring& name)
    {
        return Access(true, [&](profile::Store& store)
                      {
#ifndef _WIN32
        if (!unknownPeer || unknownPeer()) return RegistryResult::Error(ERROR_BUSY);
#endif
        return store.Create(name); });
    }

    RegistryResult QtProfileCatalog::CheckRemove(profile::Store& store, const std::wstring& name, const std::wstring& draft)
    {
        if (!profile::IsValidProfileName(name))
            return RegistryResult::Error(ERROR_INVALID_NAME);
        std::wstring startup;
        auto result = store.ReadStartup(startup);
        if (!result.success)
            return result;
        if (profile::SameProfile(name, active_) || profile::SameProfile(name, draft) || profile::SameProfile(name, startup) ||
            (pending_ && profile::SameProfile(name, *pending_)) || !unknownPeer || unknownPeer())
            return RegistryResult::Error(ERROR_BUSY);
#ifdef _WIN32
        DWORD error = ERROR_SUCCESS;
        if (SalNamedMutexExists(profile::ProfileUsageName(prefix_, name).c_str(), error))
            return RegistryResult::Error(ERROR_BUSY);
        if (error != ERROR_FILE_NOT_FOUND)
            return RegistryResult::Error(error);
#else
        const auto path = QFile::encodeName(QString::fromStdWString(profile::ProfileUsageName(storeFile_, name)));
        const int fd = open(path.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0 && errno != ENOENT)
            return RegistryResult::Error(SalWin32ErrorFromErrno(errno));
        if (fd >= 0)
        {
            const int error = flock(fd, LOCK_EX | LOCK_NB) == 0 ? 0 : errno;
            close(fd);
            if (error)
                return RegistryResult::Error(error == EWOULDBLOCK ? ERROR_BUSY : SalWin32ErrorFromErrno(error));
        }
#endif
        return RegistryResult::Ok();
    }

    RegistryResult QtProfileCatalog::CanRemove(const std::wstring& name, const std::wstring& draft, bool& removable)
    {
        const auto result = Access(false, [&](profile::Store& store)
                                   { return CheckRemove(store, name, draft); });
        removable = result.success;
        return result.errorCode == ERROR_BUSY ? RegistryResult::Ok() : result;
    }

    RegistryResult QtProfileCatalog::ConfirmRemoval(const std::wstring& name, const std::wstring& draft, std::function<RegistryResult()>& confirm)
    {
        confirm = {};
        return Access(true, [&](profile::Store& store)
                      {
        auto status = CheckRemove(store, name, draft);
        if (!status.success) return status;
        if (!store.Exists(name)) return RegistryResult::Error(ERROR_FILE_NOT_FOUND);
        auto claim = std::make_shared<std::shared_ptr<Usage>>();
        status = AcquireUsage(name, *claim);
        if (status.success)
            confirm = [this, claim, name, draft] {
                return Access(true, [&](profile::Store& latest) {
                    if (!*claim) return RegistryResult::Error(ERROR_INVALID_HANDLE);
                    claim->reset();
                    auto allowed = CheckRemove(latest, name, draft);
                    return allowed.success ? latest.Remove(name, active_) : allowed;
                });
            };
        return status; });
    }
}
