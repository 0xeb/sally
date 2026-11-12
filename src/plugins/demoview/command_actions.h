// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#pragma push_macro("new")
#undef new
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/ActionCallGate.h"
#include <memory>
#pragma pop_macro("new")
namespace sally::demo_view_actions
{
inline constexpr unsigned Palette = 61900, Next = 61801, Previous = 61802,
    PaletteLabel = 4090;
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
            try
            {
                if (SalamanderDebug)
                {
                    SalamanderDebug->TraceAttachThread(GetCurrentThread(), GetCurrentThreadId());
                    return SalamanderDebug->CallWithCallStack(&Body, thread.get());
                }
                return Body(thread.get());
            }
            catch (...) { return ERROR_UNHANDLED_EXCEPTION; }
        }
        static unsigned WINAPI Body(void* value)
        {
            auto& thread = *static_cast<T*>(value);
            if (SalamanderDebug) SalamanderDebug->SetThreadNameInVCAndTrace(thread.GetName());
            CALL_STACK_MESSAGE2("DemoView worker(name = %ls)", thread.GetName());
            return thread.Body();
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
