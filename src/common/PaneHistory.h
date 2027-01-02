// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

template <class Item>
class PaneHistory
{
public:
    static constexpr int Cap = 30;
    using Same = std::function<bool(const Item& added, const Item& listed)>;

    explicit PaneHistory(bool pureBackward = false) : pureBackward_(pureBackward) {}

    void Clear()
    {
        paths_.clear();
        parked_.reset();
    }

    int Count() const { return static_cast<int>(paths_.size()); }
    Item& At(int i) { return *paths_[i]; }
    const Item& At(int i) const { return *paths_[i]; }
    int ForwardIndex() const { return forward_; }
    void SetForwardIndex(int index) { forward_ = (index >= 0 && index < Count()) ? index : -1; }

    bool HasForward() const { return forward_ != -1; }
    bool HasBackward() const { return BackCount() > 1; }
    bool HasPaths() const { return !paths_.empty(); }
    bool Locked() const { return lock_; }
    void SetLocked(bool locked) { lock_ = locked; }

    Item* Current()
    {
        if (paths_.empty())
            return nullptr;
        if (forward_ == -1)
            return paths_.back().get();
        return forward_ > 0 ? paths_[forward_ - 1].get() : nullptr;
    }

    void Add(std::unique_ptr<Item> item, const Same& same)
    {
        if (lock_ || !item)
            return;
        if (const Item* current = Current())
            if (same(*item, *current))
                return;
        Append(std::move(item));
    }

    void AddUnique(std::unique_ptr<Item> item, const Same& same,
                   const std::function<void(Item& listed, Item& added)>& merge = {})
    {
        if (!item)
            return;
        if (lock_)
        {
            parked_ = std::move(item);
            return;
        }
        for (std::size_t i = 0; i < paths_.size(); i++)
            if (same(*item, *paths_[i]))
            {
                if (merge)
                    merge(*paths_[i], *item);
                if (i + 1 < paths_.size())
                {
                    std::unique_ptr<Item> listed = std::move(paths_[i]);
                    paths_.erase(paths_.begin() + static_cast<std::ptrdiff_t>(i));
                    paths_.push_back(std::move(listed));
                }
                return;
            }
        Append(std::move(item));
    }

    void RemoveCurrent(const Item& item, const Same& same)
    {
        if (lock_ || paths_.empty() || forward_ != -1)
            return;
        if (same(item, *paths_.back()))
            paths_.pop_back();
    }

    std::vector<int> BackForwardList(bool forward) const
    {
        std::vector<int> list;
        if (forward)
        {
            if (forward_ != -1)
                for (int i = forward_; i < Count(); i++)
                    list.push_back(i);
        }
        else
            for (int i = BackCount() - 2; i >= 0; i--)
                list.push_back(i);
        return list;
    }

    std::vector<int> HistoryList(int maxCount) const
    {
        std::vector<int> list;
        for (int i = BackCount() - 1; i >= 0; i--)
        {
            if (maxCount != -1 && static_cast<int>(list.size()) >= maxCount)
                break;
            list.push_back(i);
        }
        return list;
    }

    Item* Execute(int index, bool forward, const std::function<bool(Item&)>& execute, bool allItems = false)
    {
        if (lock_)
            return nullptr;
        Item* executed = nullptr;
        bool change = true;
        if (forward)
        {
            if (HasForward())
            {
                if (forward_ + index - 1 < Count())
                    executed = Run(*paths_[forward_ + index - 1], execute, change);
                if (change && !pureBackward_)
                    forward_ = forward_ + index;
                if (forward_ >= Count())
                    forward_ = -1;
            }
        }
        else
        {
            index--;
            if (HasBackward() || (allItems && HasPaths()))
            {
                const int count = BackCount() - 1;
                if (count - index >= 0)
                {
                    if (count - index < Count())
                        executed = Run(*paths_[count - index], execute, change);
                    if (change && !pureBackward_)
                        forward_ = count - index + 1;
                }
            }
        }
        return executed;
    }

    std::unique_ptr<Item> TakeParked() { return std::move(parked_); }
    Item* Parked() { return parked_.get(); }

    void Remove(const Item* item)
    {
        for (std::size_t i = 0; i < paths_.size(); i++)
            if (paths_[i].get() == item)
            {
                paths_.erase(paths_.begin() + static_cast<std::ptrdiff_t>(i));
                return;
            }
    }

private:
    int BackCount() const { return forward_ == -1 ? Count() : forward_; }

    void Append(std::unique_ptr<Item> item)
    {
        if (forward_ != -1)
        {
            if (forward_ < Count())
                paths_.erase(paths_.begin() + forward_, paths_.end());
            forward_ = -1;
        }
        while (Count() >= Cap)
            paths_.erase(paths_.begin());
        paths_.push_back(std::move(item));
    }

    Item* Run(Item& item, const std::function<bool(Item&)>& execute, bool& change)
    {
        lock_ = true;
        change = execute(item);
        lock_ = false;
        return change ? &item : nullptr;
    }

    std::vector<std::unique_ptr<Item>> paths_;
    int forward_ = -1;
    bool lock_ = false;
    bool pureBackward_;
    std::unique_ptr<Item> parked_;
};
