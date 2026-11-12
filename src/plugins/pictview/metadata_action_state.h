// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace pictview
{
enum class MetadataActionKind { Highlight, Copy, Group };

// A dialog owns immutable entries; focus is their original entry index, never
// the mutable sorted list row or a possibly repeated EXIF tag. Every relevant
// mutation advances the generation, including focus A -> B -> A.
class MetadataActionState
{
public:
    MetadataActionState(std::size_t count, bool group, std::vector<std::uint16_t> highlights)
        : Count(count), Group(group), Highlights(std::move(highlights)) {}
    MetadataActionState(const MetadataActionState&) = delete;
    MetadataActionState& operator=(const MetadataActionState&) = delete;

    using Token = std::array<std::uint64_t, 8>;
    Token Capture() const { return {Generation, static_cast<std::uint64_t>(static_cast<std::int64_t>(Focused) + 1), Group, Count, 0, 0, 0, 0}; }
    bool Live() const { return Generation != (std::numeric_limits<std::uint64_t>::max)(); }
    bool Matches(const Token& token) const { return Live() && token == Capture(); }
    bool CanExecute(MetadataActionKind kind) const { return Live() && (kind == MetadataActionKind::Group || Focused >= 0); }
    int Focus() const { return Focused; }
    bool Grouped() const { return Group; }
    const std::vector<std::uint16_t>& HighlightedTags() const { return Highlights; }
    bool Highlighted(std::uint16_t tag) const { return std::find(Highlights.begin(), Highlights.end(), tag) != Highlights.end(); }

    bool SetFocus(int entry)
    {
        if (!Live()) return false;
        if (entry < 0 || static_cast<std::size_t>(entry) >= Count) entry = -1;
        if (entry == Focused) return false;
        Focused = entry;
        ++Generation;
        return true;
    }
    bool ToggleGroup()
    {
        if (!CanExecute(MetadataActionKind::Group)) return false;
        Group = !Group;
        ++Generation;
        return true;
    }
    bool ToggleHighlight(std::uint16_t tag)
    {
        if (!CanExecute(MetadataActionKind::Highlight)) return false;
        const auto found = std::find(Highlights.begin(), Highlights.end(), tag);
        if (found == Highlights.end()) Highlights.push_back(tag);
        else Highlights.erase(found);
        ++Generation;
        return true;
    }
    void Close() { Generation = (std::numeric_limits<std::uint64_t>::max)(); }
    void Invalidate() noexcept { if (Live()) ++Generation; }

private:
    const std::size_t Count;
    bool Group;
    std::vector<std::uint16_t> Highlights;
    int Focused = -1;
    std::uint64_t Generation = 1;
};
}
