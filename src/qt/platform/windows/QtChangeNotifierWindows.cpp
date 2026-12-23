// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtChangeNotifierWindows.h"
#include "../../app/QtPerfMarks.h"

#include <windows.h>

#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace
{
const DWORD NotifyFilter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_ATTRIBUTES |
                           FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE;

class WindowsChangeNotifier : public IChangeNotifier
{
public:
    typedef void (*Callback)(void* context, ChangeWatchOwner owner);

    WindowsChangeNotifier(Callback onChange, void* context) : OnChange(onChange), Context(context)
    {
        Wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (Wake != nullptr)
            Thread = std::thread(&WindowsChangeNotifier::Run, this);
    }

    ~WindowsChangeNotifier() override
    {
        if (Thread.joinable())
        {
            {
                std::lock_guard<std::mutex> guard(Lock);
                Stopping = true;
            }
            SetEvent(Wake);
            Thread.join();
        }
        for (auto& o : Owners)
            FindCloseChangeNotification(o.second);
        for (HANDLE h : Retired)
            FindCloseChangeNotification(h);
        if (Wake != nullptr)
            CloseHandle(Wake);
    }

    ChangeNotifierResult AddWatch(ChangeWatchOwner owner, const wchar_t* path, bool registerDeviceNotification) override
    {
        (void)registerDeviceNotification;
        if (owner == nullptr || path == nullptr || path[0] == L'\0')
            return ChangeNotifierResult::Error(ERROR_INVALID_PARAMETER);
        if (!Thread.joinable())
            return ChangeNotifierResult::Error(ERROR_NOT_SUPPORTED);
        std::lock_guard<std::mutex> guard(Lock);
        RemoveLocked(owner);
        if (Owners.size() + 1 >= MAXIMUM_WAIT_OBJECTS)
            return ChangeNotifierResult::Error(ERROR_NO_MORE_ITEMS);
        const HANDLE h = FindFirstChangeNotificationW(path, FALSE, NotifyFilter);
        if (h == INVALID_HANDLE_VALUE)
            return ChangeNotifierResult::Error(GetLastError());
        Owners[owner] = h;
        SetEvent(Wake);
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
        {
            std::lock_guard<std::recursive_mutex> delivering(DeliverLock);
            std::lock_guard<std::mutex> guard(Lock);
            RemoveLocked(owner);
        }
        if (Thread.joinable() && std::this_thread::get_id() != Thread.get_id())
        {
            std::unique_lock<std::mutex> guard(Lock);
            Closed.wait_for(guard, std::chrono::milliseconds(200), [this] { return (Retired.empty() && !Closing) || Ended; });
        }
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
        {
            std::lock_guard<std::mutex> guard(Lock);
            if (Suspended == 0 || --Suspended != 0)
                return;
            pending.swap(Pending);
        }
        Deliver(pending);
    }

private:
    void RemoveLocked(ChangeWatchOwner owner)
    {
        auto o = Owners.find(owner);
        if (o == Owners.end())
            return;
        Retired.push_back(o->second);
        Owners.erase(o);
        Pending.erase(owner);
        SetEvent(Wake);
    }

    void Deliver(const std::set<ChangeWatchOwner>& owners)
    {
        if (OnChange == nullptr)
            return;
        std::lock_guard<std::recursive_mutex> delivering(DeliverLock);
        for (ChangeWatchOwner owner : owners)
        {
            {
                std::lock_guard<std::mutex> guard(Lock);
                if (Owners.find(owner) == Owners.end())
                    continue;
            }
            OnChange(Context, owner);
        }
    }

    void Run()
    {
        std::vector<HANDLE> handles;
        std::vector<HANDLE> retired;
        std::vector<ChangeWatchOwner> owners;
        for (;;)
        {
            {
                std::lock_guard<std::mutex> guard(Lock);
                if (Stopping)
                    return;
                retired.swap(Retired);
                Closing = !retired.empty();
                handles.assign(1, Wake);
                owners.assign(1, nullptr);
                for (auto& o : Owners)
                {
                    handles.push_back(o.second);
                    owners.push_back(o.first);
                }
            }
            if (!retired.empty())
            {
                for (HANDLE h : retired)
                    FindCloseChangeNotification(h);
                retired.clear();
                std::lock_guard<std::mutex> guard(Lock);
                Closing = false;
                Closed.notify_all();
            }
            const DWORD r = WaitForMultipleObjects(DWORD(handles.size()), handles.data(), FALSE, INFINITE);
            if (r == WAIT_FAILED)
            {
                std::lock_guard<std::mutex> guard(Lock);
                Ended = true;
                Closed.notify_all();
                return;
            }
            if (r == WAIT_OBJECT_0 || r < WAIT_OBJECT_0 || r >= WAIT_OBJECT_0 + handles.size())
                continue;
            sally::qt::PerfMark("notify.signalled");
            std::set<ChangeWatchOwner> changed;
            for (size_t i = r - WAIT_OBJECT_0; i < handles.size(); i++)
                if (i == r - WAIT_OBJECT_0 || WaitForSingleObject(handles[i], 0) == WAIT_OBJECT_0)
                {
                    std::lock_guard<std::mutex> guard(Lock);
                    auto o = Owners.find(owners[i]);
                    if (o == Owners.end() || o->second != handles[i])
                        continue;
                    FindNextChangeNotification(handles[i]);
                    changed.insert(owners[i]);
                }
            {
                std::lock_guard<std::mutex> guard(Lock);
                if (Suspended != 0)
                {
                    Pending.insert(changed.begin(), changed.end());
                    continue;
                }
            }
            Deliver(changed);
        }
    }

    std::mutex Lock;
    std::recursive_mutex DeliverLock;
    const Callback OnChange;
    void* const Context;
    HANDLE Wake = nullptr;
    bool Stopping = false;
    bool Closing = false;
    bool Ended = false;
    std::condition_variable Closed;
    std::map<ChangeWatchOwner, HANDLE> Owners;
    std::vector<HANDLE> Retired;
    std::set<ChangeWatchOwner> Pending;
    unsigned Suspended = 0;
    std::thread Thread;
};
}

namespace sally::qt
{
std::unique_ptr<IChangeNotifier> QtCreateWindowsChangeNotifier(void (*onChange)(void* context, ChangeWatchOwner owner),
                                                              void* context)
{
    return std::unique_ptr<IChangeNotifier>(new WindowsChangeNotifier(onChange, context));
}
}
