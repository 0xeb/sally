// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
namespace sally::commands
{
// UI-free epochs: viewer readers never touch a panel/list or borrow a callback.
// Busy mutations return UINT64_MAX; completion publishes a fresh epoch. A scope
// pins the original window record across source replacement and HWND reuse.
class ViewerEnumerationSources
{
    struct Source;
public:
    class Mutation
    {
    public:
        Mutation() = default;
        Mutation(Mutation&& other) noexcept;
        Mutation(const Mutation&) = delete;
        Mutation& operator=(const Mutation&) = delete;
        ~Mutation();
    private:
        ViewerEnumerationSources* Owner = nullptr;
        std::shared_ptr<Source> Target;
        Mutation(ViewerEnumerationSources* owner, std::shared_ptr<Source> target);
        friend class ViewerEnumerationSources;
    };
    bool Register(std::uintptr_t window, int source) noexcept;
    void Remove(std::uintptr_t window) noexcept;
    void Invalidate(std::uintptr_t window) noexcept;
    Mutation Begin(std::uintptr_t window) noexcept;
    std::uint64_t Read(int source) const noexcept;
private:
    struct Source { int Id; std::uint64_t Generation; unsigned Active = 0; bool Alive = true; };
    mutable std::mutex Mutex;
    std::map<int, std::shared_ptr<Source>> Sources;
    std::map<std::uintptr_t, std::shared_ptr<Source>> Windows;
    std::uint64_t NextGeneration = 1;
    void RemoveLocked(std::uintptr_t window);
    void End(const std::shared_ptr<Source>& source) noexcept;
    std::uint64_t Next();
};
ViewerEnumerationSources& ViewerSources();
}
