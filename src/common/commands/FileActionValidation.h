// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <functional>
#include <type_traits>
#include <utility>

namespace sally::commands
{
// Host-only synchronous continuation. Preparation admits a provider's expected
// catalogue publication without admitting changed source, bindings or file choices.
class FileActionValidation
{
    std::function<bool()> Check;
    std::function<bool(const std::function<bool()>&)> Initialize;
public:
    FileActionValidation() = default;
    template<class Callback, std::enable_if_t<!std::is_same_v<std::decay_t<Callback>, FileActionValidation> &&
        std::is_invocable_r_v<bool, Callback>, int> = 0>
    FileActionValidation(Callback&& check) : Check(std::forward<Callback>(check)) {}
    FileActionValidation(std::function<bool()> check, std::function<bool(const std::function<bool()>&)> initialize)
        : Check(std::move(check)), Initialize(std::move(initialize)) {}
    explicit operator bool() const { return static_cast<bool>(Check); }
    bool operator()() const noexcept
    {
        try { return !Check || Check(); } catch (...) { return false; }
    }
    bool PrepareProvider(const std::function<bool()>& initialize) const noexcept
    {
        try
        {
            if (!(*this)()) return false;
            if (Initialize) return Initialize(initialize);
            return initialize() && (*this)();
        }
        catch (...) { return false; }
    }
};
}
