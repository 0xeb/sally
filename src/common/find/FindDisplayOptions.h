// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <limits>

namespace sally::find
{
struct DisplayOptionsSnapshot
{
    bool ShowErrors = false, FullRowSelect = false;
    std::uint64_t Revision = 0;
};
// Find windows have independent UI threads. Publish both options and their
// revision together; a toggle must never be a separate shared read/write.
class FindDisplayOptions
{
    std::atomic<std::uint64_t> State{4};
    static DisplayOptionsSnapshot Decode(std::uint64_t value)
    { return {(value & 1) != 0, (value & 2) != 0, value >> 2}; }
    DisplayOptionsSnapshot Change(unsigned flags, unsigned toggle)
    {
        auto before = State.load();
        for (;;)
        {
            const auto nextFlags = toggle ? (before ^ toggle) & 3 : flags;
            if ((before & 3) == nextFlags || (before >> 2) == (std::numeric_limits<std::uint64_t>::max)() >> 2)
                return Decode(before);
            const auto after = ((before & ~std::uint64_t{3}) + 4) | nextFlags;
            if (State.compare_exchange_weak(before, after)) return Decode(after);
        }
    }
public:
    FindDisplayOptions() = default;
    FindDisplayOptions(const FindDisplayOptions& other) : State(other.State.load()) {}
    FindDisplayOptions& operator=(const FindDisplayOptions& other)
    { const auto value = other.Read(); Set(value.ShowErrors, value.FullRowSelect); return *this; }
    DisplayOptionsSnapshot Read() const { return Decode(State.load()); }
    DisplayOptionsSnapshot Set(bool errors, bool fullRow) { return Change((errors ? 1 : 0) | (fullRow ? 2 : 0), 0); }
    DisplayOptionsSnapshot ToggleErrors() { return Change(0, 1); }
    DisplayOptionsSnapshot ToggleFullRow() { return Change(0, 2); }
};
}
