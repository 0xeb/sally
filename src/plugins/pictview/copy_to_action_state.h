// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace pictview
{
// Native controls synchronize their exact text/selection into this UI-free
// model. A folder picker owns one slot and may never commit into a later one.
class CopyToActionState
{
public:
    static constexpr std::size_t SlotCount = 5;
    using Targets = std::array<std::wstring, SlotCount>;
    using Token = std::array<std::uint64_t, 8>;
    struct Browse
    {
        Token State;
        std::size_t Slot;
        std::uint64_t Identity;
    };
    CopyToActionState(int selected, Targets targets) : Selection(Valid(selected) ? selected : -1), Paths(std::move(targets)) {}
    bool Live() const { return Generation != (std::numeric_limits<std::uint64_t>::max)(); }
    bool Browsing() const { return ActiveBrowse != 0; }
    int Selected() const { return Selection; }
    const std::wstring& Target(std::size_t slot) const { return Paths.at(slot); }
    Token Capture() const { return {Generation, static_cast<std::uint64_t>(Selection + 1), ActiveBrowse, 0, 0, 0, 0, 0}; }
    bool Matches(const Token& token) const { return Live() && token == Capture(); }
    bool Select(int selected)
    {
        if (!Live()) return false;
        const int next = Valid(selected) ? selected : -1;
        if (next == Selection) return false;
        Selection = next;
        ++Generation;
        return true;
    }
    bool Edit(std::size_t slot, std::wstring value)
    {
        if (!Live() || slot >= SlotCount || Paths[slot] == value) return false;
        Paths[slot] = std::move(value);
        ++Generation;
        return true;
    }
    bool CanBrowse(std::size_t slot) const { return Live() && !Browsing() && slot < SlotCount && Selection == static_cast<int>(slot); }
    std::optional<Browse> Begin(std::size_t slot)
    {
        if (!CanBrowse(slot)) return {};
        ActiveBrowse = ++Generation;
        if (!Live()) { ActiveBrowse = 0; return {}; }
        return Browse{Capture(), slot, ActiveBrowse};
    }
    bool Finish(const Browse& browse, std::optional<std::wstring> chosen) noexcept
    {
        if (!Live() || !Browsing() || browse.Identity != ActiveBrowse) return false;
        const bool apply = Matches(browse.State) && browse.Slot < SlotCount &&
            Selection == static_cast<int>(browse.Slot) && chosen.has_value();
        ActiveBrowse = 0;
        ++Generation;
        if (apply) Paths[browse.Slot] = std::move(*chosen);
        return apply;
    }
    void Invalidate() noexcept { if (Live()) ++Generation; }
    void Close() noexcept { Generation = (std::numeric_limits<std::uint64_t>::max)(); ActiveBrowse = 0; }

private:
    static bool Valid(int selected) { return selected >= 0 && selected < static_cast<int>(SlotCount); }
    int Selection;
    Targets Paths;
    std::uint64_t Generation = 1, ActiveBrowse = 0;
};
}
