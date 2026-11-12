// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#pragma push_macro("new")
#undef new
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
#include <memory>
#pragma pop_macro("new")
namespace sally::demo_actions
{
inline constexpr unsigned Palette = 61900, Next = 61801, Previous = 61802,
    OpenProject = 61810, Modify = 61820, MoveUp = 61821, MoveDown = 61822, PaletteLabel = 4090;
plugin_actions::ActionCallGate& Calls();
plugin_actions::ViewerThreadLifetime& Threads();
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
template<class T> bool StartThread(T* thread)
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
    try
    {
        auto work = std::make_unique<Work>(thread);
        if (!work->Admission || !Threads().Start(&Work::Run, work.get())) return false;
        work.release(); return true;
    }
    catch (...) { return false; } // the caller retains thread ownership
}
}
