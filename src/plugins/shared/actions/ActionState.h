// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sally::plugin_actions
{
struct ActionField
{
    unsigned Control = 0;
    std::uint64_t Value = 0;
    std::wstring Text;
    bool operator==(const ActionField& other) const { return Control == other.Control && Value == other.Value && Text == other.Text; }
};
// Exact owned observations, not hashes. Every observed edit/change advances the
// generation, including A -> B -> A during a nested native picker.
class ActionState
{
public:
    using Fields = std::vector<ActionField>;
    using Token = std::array<std::uint64_t, 8>;
    bool Observe(Fields fields)
    {
        if (!Live()) return false;
        if (fields != Values) { Values = std::move(fields); Advance(); }
        return Live();
    }
    void Invalidate() { Advance(); }
    bool Live() const { return Generation != (std::numeric_limits<std::uint64_t>::max)(); }
    bool Busy() const { return Active != 0; }
    Token Capture() const { return {Generation, Active, 0, 0, 0, 0, 0, 0}; }
    bool Matches(const Token& token) const { return Live() && token == Capture(); }
    std::optional<std::uint64_t> BeginModal()
    {
        if (!Live() || Busy()) return std::nullopt;
        Advance();
        if (!Live()) return std::nullopt;
        Active = Generation;
        return Active;
    }
    bool EndModal(std::uint64_t ticket)
    {
        if (!Live() || !ticket || Active != ticket) return false;
        const bool current = Generation == ticket;
        Active = 0;
        Advance();
        return current && Live();
    }
    void Close() { Generation = (std::numeric_limits<std::uint64_t>::max)(); Active = 0; }
private:
    void Advance() { if (Live()) ++Generation; }
    Fields Values;
    std::uint64_t Generation = 1, Active = 0;
};

}
