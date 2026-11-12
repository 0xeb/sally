// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>

namespace diskmap
{
struct IconTarget
{
    std::atomic<HWND> Window{nullptr};
    bool Alive = true; // Mailbox mutex protects every access after publication.
};

// Only never-reused tickets cross the window queue. The mailbox owns HICONs
// until the exact target takes them; destroying a target also retires its icons.
class IconMailbox
{
    struct Slot { std::weak_ptr<IconTarget> Target; HICON Icon = nullptr; };
    inline static std::mutex Mutex;
    inline static std::map<UINT_PTR, Slot> Slots;
    inline static UINT_PTR Next = 1;
public:
    static UINT_PTR Begin(const std::shared_ptr<IconTarget>& target)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!target || !target->Alive || Next == UINTPTR_MAX) return 0;
        const auto ticket = Next++;
        Slots.emplace(ticket, Slot{target});
        return ticket;
    }
    static HICON Take(const std::shared_ptr<IconTarget>& target, UINT_PTR ticket)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Slots.find(ticket);
        if (found == Slots.end() || found->second.Target.lock() != target) return nullptr;
        const auto icon = found->second.Icon;
        Slots.erase(found);
        return icon;
    }
    static void Publish(const std::shared_ptr<IconTarget>& target, UINT_PTR ticket, UINT message, HICON icon)
    {
        HWND destination = nullptr;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            const auto found = Slots.find(ticket);
            if (target && target->Alive && found != Slots.end() && found->second.Target.lock() == target)
            {
                destination = target->Window.load();
                if (destination) found->second.Icon = icon;
                else Slots.erase(found);
            }
        }
        if (!destination) { if (icon) DestroyIcon(icon); return; }
        if (!PostMessageW(destination, message, ticket, 0))
        {
            const auto retired = Take(target, ticket);
            if (retired) DestroyIcon(retired);
        }
    }
    static void Close(const std::shared_ptr<IconTarget>& target)
    {
        std::map<UINT_PTR, Slot> retired;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            if (!target) return;
            target->Alive = false;
            for (auto found = Slots.begin(); found != Slots.end();)
            {
                if (found->second.Target.lock() == target)
                {
                    auto node = Slots.extract(found++);
                    retired.insert(std::move(node));
                }
                else ++found;
            }
        }
        for (const auto& item : retired) if (item.second.Icon) DestroyIcon(item.second.Icon);
    }
};
}
