// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
#include "../shared/actions/MainTargetOrigin.h"
namespace sally::regedt_actions
{
inline constexpr unsigned Palette = 61900, PaletteLabel = 4090, EditorBase = 61000,
    ArgumentsBase = 61100, DirectoryBase = 61200, FindStart = 61301, FindStop = 61302;
plugin_actions::ActionCallGate& Calls();
plugin_actions::ViewerThreadLifetime& Threads();
template<class T> bool StartThread(T* thread, plugin_actions::ViewerThreadLifetime& threads = Threads())
{
    struct Work
    {
        T* Thread;
        plugin_actions::ActionCallGate::Lease Admission{Calls()};
        explicit Work(T* value) : Thread(value) {}
        static DWORD WINAPI Run(void* value)
        {
            std::unique_ptr<Work> work(static_cast<Work*>(value));
            std::unique_ptr<T> thread(work->Thread);
            try { return thread->Body(); }
            catch (...) { return ERROR_UNHANDLED_EXCEPTION; }
        }
    };
    auto work = std::make_unique<Work>(thread);
    if (!work->Admission) return false;
    if (!threads.Start(&Work::Run, work.get())) return false;
    work.release();
    return true;
}
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
}
