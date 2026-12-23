// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

struct PaneId
{
    std::uint32_t value = 0;

    friend bool operator==(PaneId a, PaneId b) { return a.value == b.value; }
    friend bool operator!=(PaneId a, PaneId b) { return a.value != b.value; }
};

enum class PanelRef
{
    Source,
    Target,
    Left,
    Right,
};

class PaneArrangement
{
public:
    static PaneArrangement Initial(std::size_t count)
    {
        PaneArrangement a;
        for (std::size_t i = 0; i < (count == 0 ? 1 : count); i++)
            a.order_.push_back(PaneId{static_cast<std::uint32_t>(i)});
        a.active_ = a.order_.front();
        a.target_ = a.order_.size() > 1 ? a.order_[1] : a.order_.front();
        return a;
    }

    std::size_t Count() const { return order_.size(); }
    const std::vector<PaneId>& Order() const { return order_; }
    bool Contains(PaneId id) const { return Position(id).has_value(); }

    std::optional<std::size_t> Position(PaneId id) const
    {
        for (std::size_t i = 0; i < order_.size(); i++)
            if (order_[i] == id)
                return i;
        return std::nullopt;
    }
    PaneId At(std::size_t position) const { return order_[position < order_.size() ? position : order_.size() - 1]; }
    PaneId First() const { return order_.front(); }
    PaneId Last() const { return order_.back(); }

    PaneId Active() const { return active_; }
    std::optional<PaneId> Target() const
    {
        if (order_.size() < 2)
            return std::nullopt;
        return target_;
    }
    std::optional<PaneId> OtherThan(PaneId id) const
    {
        if (!Contains(id) || order_.size() < 2)
            return std::nullopt;
        return id == active_ ? Target() : std::optional<PaneId>(active_);
    }

    PaneId Next(PaneId id) const
    {
        const std::size_t p = Position(id).value_or(0);
        return order_[(p + 1) % order_.size()];
    }
    PaneId Previous(PaneId id) const
    {
        const std::size_t p = Position(id).value_or(0);
        return order_[(p + order_.size() - 1) % order_.size()];
    }

    std::optional<PaneId> Resolve(PanelRef ref) const
    {
        switch (ref)
        {
        case PanelRef::Source:
            return active_;
        case PanelRef::Target:
            return Target();
        case PanelRef::Left:
            return First();
        case PanelRef::Right:
            return Last();
        }
        return std::nullopt;
    }

    PaneArrangement Activated(PaneId id) const
    {
        if (!Contains(id) || id == active_)
            return *this;
        PaneArrangement a = *this;
        a.target_ = active_;
        a.active_ = id;
        return a;
    }

    PaneArrangement Moved(PaneId id, std::size_t position) const
    {
        const std::optional<std::size_t> from = Position(id);
        if (!from)
            return *this;
        PaneArrangement a = *this;
        a.order_.erase(a.order_.begin() + static_cast<std::ptrdiff_t>(*from));
        const std::size_t to = position < a.order_.size() ? position : a.order_.size();
        a.order_.insert(a.order_.begin() + static_cast<std::ptrdiff_t>(to), id);
        return a;
    }

    PaneArrangement Swapped() const
    {
        PaneArrangement a = *this;
        a.order_.assign(order_.rbegin(), order_.rend());
        return a;
    }

private:
    std::vector<PaneId> order_;
    PaneId active_;
    PaneId target_;
};
