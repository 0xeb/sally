// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef __APPLE__

#include "PosixSystemServices.h"
#include "PosixPath.h"

#include <CoreServices/CoreServices.h>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <dispatch/dispatch.h>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <sys/stat.h>

namespace
{
class FSEventsChangeNotifier;

struct StreamInfo
{
    FSEventsChangeNotifier* Notifier;
    std::string Directory;
};

struct Watch
{
    FSEventStreamRef Stream = nullptr;
    StreamInfo* Info = nullptr;
    std::set<ChangeWatchOwner> Owners;
};

bool Concerns(const std::string& directory, const char* path, FSEventStreamEventFlags flags)
{
    std::string event(path);
    while (event.size() > 1 && event.back() == '/')
        event.pop_back();
    if (event == directory)
        return (flags & (kFSEventStreamEventFlagItemRemoved | kFSEventStreamEventFlagItemRenamed)) != 0;
    const size_t slash = event.find_last_of('/');
    if (slash == std::string::npos)
        return false;
    if (directory == "/")
        return slash == 0;
    return slash == directory.size() && event.compare(0, slash, directory) == 0;
}

void FreeInfo(void* info) { delete static_cast<StreamInfo*>(info); }

void Nothing(void*) {}

class FSEventsChangeNotifier : public IChangeNotifier
{
public:
    FSEventsChangeNotifier(SalChangeCallback onChange, void* context) : OnChange(onChange), Context(context)
    {
        Queue = dispatch_queue_create("sally.change-notifier", DISPATCH_QUEUE_SERIAL);
    }

    ~FSEventsChangeNotifier() override
    {
        {
            std::lock_guard<std::mutex> guard(Lock);
            for (auto& [directory, watch] : Watches)
                StopLocked(watch);
            Watches.clear();
            Owners.clear();
        }
        dispatch_sync_f(Queue, nullptr, Nothing);
        dispatch_release(Queue);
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
        if (Queue == nullptr)
            return ChangeNotifierResult::Error(ERROR_NOT_SUPPORTED);
        std::string native;
        if (!SalPosixPathFromWide(path, native))
            return ChangeNotifierResult::Error(ERROR_PATH_NOT_FOUND);
        struct stat info;
        if (stat(native.c_str(), &info) != 0)
            return ChangeNotifierResult::Error(SalWin32ErrorFromErrno(errno));
        if (!S_ISDIR(info.st_mode))
            return ChangeNotifierResult::Error(SalWin32ErrorFromErrno(ENOTDIR));
        char real[PATH_MAX];
        if (realpath(native.c_str(), real) == nullptr)
            return ChangeNotifierResult::Error(SalWin32ErrorFromErrno(errno));
        const std::string directory(real);

        std::lock_guard<std::mutex> guard(Lock);
        RemoveLocked(owner);
        Watch& watch = Watches[directory];
        if (watch.Stream == nullptr && !StartLocked(directory, watch))
        {
            Watches.erase(directory);
            return ChangeNotifierResult::Error(ERROR_NO_MORE_ITEMS);
        }
        watch.Owners.insert(owner);
        Owners[owner] = directory;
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

    void Changed(const std::string& directory, size_t count, char** paths, const FSEventStreamEventFlags* flags)
    {
        bool concerns = false;
        for (size_t i = 0; i < count && !concerns; i++)
            concerns = (flags[i] & (kFSEventStreamEventFlagMustScanSubDirs | kFSEventStreamEventFlagRootChanged)) != 0 ||
                       Concerns(directory, paths[i], flags[i]);
        if (!concerns)
            return;
        std::set<ChangeWatchOwner> owners;
        SalChangeCallback onChange;
        void* context;
        {
            std::lock_guard<std::mutex> guard(Lock);
            auto w = Watches.find(directory);
            if (w == Watches.end())
                return;
            owners = w->second.Owners;
            if (Suspended != 0)
            {
                Pending.insert(owners.begin(), owners.end());
                return;
            }
            onChange = OnChange;
            context = Context;
        }
        Deliver(owners, onChange, context);
    }

private:
    static void Callback(ConstFSEventStreamRef, void* info, size_t count, void* paths,
                         const FSEventStreamEventFlags flags[], const FSEventStreamEventId[])
    {
        StreamInfo* stream = static_cast<StreamInfo*>(info);
        stream->Notifier->Changed(stream->Directory, count, static_cast<char**>(paths), flags);
    }

    bool StartLocked(const std::string& directory, Watch& watch)
    {
        CFStringRef path = CFStringCreateWithFileSystemRepresentation(nullptr, directory.c_str());
        if (path == nullptr)
            return false;
        CFArrayRef paths = CFArrayCreate(nullptr, reinterpret_cast<const void**>(&path), 1, &kCFTypeArrayCallBacks);
        CFRelease(path);
        StreamInfo* info = new StreamInfo{this, directory};
        FSEventStreamContext context = {0, info, nullptr, nullptr, nullptr};
        FSEventStreamRef stream = FSEventStreamCreate(
            nullptr, &FSEventsChangeNotifier::Callback, &context, paths, kFSEventStreamEventIdSinceNow, 0.05,
            kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer | kFSEventStreamCreateFlagWatchRoot);
        CFRelease(paths);
        if (stream == nullptr)
        {
            delete info;
            return false;
        }
        FSEventStreamSetDispatchQueue(stream, Queue);
        if (!FSEventStreamStart(stream))
        {
            FSEventStreamInvalidate(stream);
            FSEventStreamRelease(stream);
            delete info;
            return false;
        }
        watch.Stream = stream;
        watch.Info = info;
        return true;
    }

    void StopLocked(Watch& watch)
    {
        if (watch.Stream == nullptr)
            return;
        FSEventStreamStop(watch.Stream);
        FSEventStreamInvalidate(watch.Stream);
        FSEventStreamRelease(watch.Stream);
        dispatch_async_f(Queue, watch.Info, FreeInfo);
        watch.Stream = nullptr;
        watch.Info = nullptr;
    }

    void RemoveLocked(ChangeWatchOwner owner)
    {
        auto o = Owners.find(owner);
        if (o == Owners.end())
            return;
        const std::string directory = o->second;
        Owners.erase(o);
        Pending.erase(owner);
        auto w = Watches.find(directory);
        if (w != Watches.end())
        {
            w->second.Owners.erase(owner);
            if (w->second.Owners.empty())
            {
                StopLocked(w->second);
                Watches.erase(w);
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

    std::mutex Lock;
    std::recursive_mutex DeliverLock;
    SalChangeCallback OnChange;
    void* Context;
    dispatch_queue_t Queue = nullptr;
    std::map<ChangeWatchOwner, std::string> Owners;
    std::map<std::string, Watch> Watches;
    std::set<ChangeWatchOwner> Pending;
    unsigned Suspended = 0;
};

FSEventsChangeNotifier& Global()
{
    static FSEventsChangeNotifier notifier(nullptr, nullptr);
    return notifier;
}
}

std::unique_ptr<IChangeNotifier> CreatePosixChangeNotifier(SalChangeCallback onChange, void* context)
{
    return std::unique_ptr<IChangeNotifier>(new FSEventsChangeNotifier(onChange, context));
}

IChangeNotifier* GetPosixChangeNotifier() { return &Global(); }

void SalSetPosixChangeCallback(SalChangeCallback onChange, void* context) { Global().SetCallback(onChange, context); }

#endif
