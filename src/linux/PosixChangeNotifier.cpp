// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#if !defined(_WIN32) && !defined(__APPLE__)

#include "PosixSystemServices.h"
#include "PosixPath.h"

#include <cerrno>
#include <map>
#include <mutex>
#include <poll.h>
#include <set>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace
{
const uint32_t WatchMask = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_MODIFY | IN_ATTRIB |
                           IN_CLOSE_WRITE | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR;

class PosixChangeNotifier : public IChangeNotifier
{
public:
    PosixChangeNotifier(SalChangeCallback onChange, void* context) : OnChange(onChange), Context(context)
    {
        Inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        Wake = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (Inotify >= 0 && Wake >= 0)
            Thread = std::thread(&PosixChangeNotifier::Run, this);
    }

    ~PosixChangeNotifier() override
    {
        if (Thread.joinable())
        {
            const uint64_t one = 1;
            (void)!write(Wake, &one, sizeof(one));
            Thread.join();
        }
        if (Inotify >= 0)
            close(Inotify);
        if (Wake >= 0)
            close(Wake);
    }

    void SetCallback(SalChangeCallback onChange, void* context)
    {
        std::lock_guard<std::mutex> guard(Lock);
        OnChange = onChange;
        Context = context;
    }

    ChangeNotifierResult AddWatch(ChangeWatchOwner owner, const wchar_t* path, bool registerDeviceNotification) override
    {
        (void)registerDeviceNotification;
        if (owner == nullptr || path == nullptr || path[0] == L'\0')
            return ChangeNotifierResult::Error(ERROR_INVALID_PARAMETER);
        if (Inotify < 0 || !Thread.joinable())
            return ChangeNotifierResult::Error(ERROR_NOT_SUPPORTED);
        std::string native;
        if (!SalPosixPathFromWide(path, native))
            return ChangeNotifierResult::Error(ERROR_PATH_NOT_FOUND);
        std::lock_guard<std::mutex> guard(Lock);
        RemoveLocked(owner);
        const int wd = inotify_add_watch(Inotify, native.c_str(), WatchMask);
        if (wd < 0)
            return ChangeNotifierResult::Error(errno == ENOSPC ? ERROR_NO_MORE_ITEMS : SalWin32ErrorFromErrno(errno));
        Owners[owner] = wd;
        Watches[wd].insert(owner);
        return ChangeNotifierResult::Ok();
    }

    ChangeNotifierResult ChangeWatch(ChangeWatchOwner owner, const wchar_t* path, bool registerDeviceNotification) override
    {
        return AddWatch(owner, path, registerDeviceNotification);
    }

    ChangeNotifierResult RemoveWatch(ChangeWatchOwner owner) override
    {
        if (owner == nullptr)
            return ChangeNotifierResult::Error(ERROR_INVALID_PARAMETER);
        std::lock_guard<std::recursive_mutex> delivering(DeliverLock);
        std::lock_guard<std::mutex> guard(Lock);
        RemoveLocked(owner);
        return ChangeNotifierResult::Ok();
    }

    void SuspendNotifications() override
    {
        std::lock_guard<std::mutex> guard(Lock);
        Suspended++;
    }

    void ResumeNotifications() override
    {
        std::set<ChangeWatchOwner> pending;
        SalChangeCallback onChange;
        void* context;
        {
            std::lock_guard<std::mutex> guard(Lock);
            if (Suspended == 0 || --Suspended != 0)
                return;
            pending.swap(Pending);
            onChange = OnChange;
            context = Context;
        }
        Deliver(pending, onChange, context);
    }

private:
    void RemoveLocked(ChangeWatchOwner owner)
    {
        auto o = Owners.find(owner);
        if (o == Owners.end())
            return;
        const int wd = o->second;
        Owners.erase(o);
        Pending.erase(owner);
        auto w = Watches.find(wd);
        if (w != Watches.end())
        {
            w->second.erase(owner);
            if (w->second.empty())
            {
                Watches.erase(w);
                inotify_rm_watch(Inotify, wd);
            }
        }
    }

    void Deliver(const std::set<ChangeWatchOwner>& owners, SalChangeCallback onChange, void* context)
    {
        if (onChange == nullptr)
            return;
        std::lock_guard<std::recursive_mutex> delivering(DeliverLock);
        for (ChangeWatchOwner owner : owners)
        {
            {
                std::lock_guard<std::mutex> guard(Lock);
                if (Owners.find(owner) == Owners.end())
                    continue;
            }
            onChange(context, owner);
        }
    }

    void Run()
    {
        alignas(inotify_event) char buffer[16384];
        for (;;)
        {
            pollfd fds[2] = {{Inotify, POLLIN, 0}, {Wake, POLLIN, 0}};
            if (poll(fds, 2, -1) < 0)
            {
                if (errno == EINTR)
                    continue;
                return;
            }
            if (fds[1].revents != 0)
                return;
            std::set<int> changed;
            for (;;)
            {
                const ssize_t n = read(Inotify, buffer, sizeof(buffer));
                if (n <= 0)
                    break;
                for (ssize_t at = 0; at < n;)
                {
                    const inotify_event* e = reinterpret_cast<const inotify_event*>(buffer + at);
                    if ((e->mask & IN_IGNORED) == 0)
                        changed.insert(e->wd);
                    at += ssize_t(sizeof(inotify_event) + e->len);
                }
            }
            std::set<ChangeWatchOwner> owners;
            SalChangeCallback onChange;
            void* context;
            {
                std::lock_guard<std::mutex> guard(Lock);
                for (int wd : changed)
                {
                    auto w = Watches.find(wd);
                    if (w != Watches.end())
                        owners.insert(w->second.begin(), w->second.end());
                }
                if (Suspended != 0)
                {
                    Pending.insert(owners.begin(), owners.end());
                    continue;
                }
                onChange = OnChange;
                context = Context;
            }
            Deliver(owners, onChange, context);
        }
    }

    std::mutex Lock;
    std::recursive_mutex DeliverLock;
    SalChangeCallback OnChange;
    void* Context;
    int Inotify = -1;
    int Wake = -1;
    std::map<ChangeWatchOwner, int> Owners;
    std::map<int, std::set<ChangeWatchOwner>> Watches;
    std::set<ChangeWatchOwner> Pending;
    unsigned Suspended = 0;
    std::thread Thread;
};

PosixChangeNotifier& Global()
{
    static PosixChangeNotifier notifier(nullptr, nullptr);
    return notifier;
}
}

std::unique_ptr<IChangeNotifier> CreatePosixChangeNotifier(SalChangeCallback onChange, void* context)
{
    return std::unique_ptr<IChangeNotifier>(new PosixChangeNotifier(onChange, context));
}

IChangeNotifier* GetPosixChangeNotifier() { return &Global(); }

void SalSetPosixChangeCallback(SalChangeCallback onChange, void* context) { Global().SetCallback(onChange, context); }

#endif
