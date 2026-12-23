// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A pane's path history, toolkit-neutral (CPathHistory's rules): the folders a panel has shown, in
// order, with a forward part once the user went back; the entries themselves (a path, the first row
// shown and the name the caret was on when the folder was left, plus whatever a frontend keeps:
// native's icons and plugin file systems) are the caller's 'Item'. Two uses, as native's:
//
// - back and forward, per panel: every folder shown is added (Add: not twice in a row, the forward
//   part dropped, the oldest trimmed), the current entry updated on leaving (Current), Back and
//   Forward pick an entry (Execute) and the forward part moves with them;
// - working directories (Alt+F12), "pure backward": a folder already listed moves to the end
//   (AddUnique), the forward part never starts, an entry may be removed once executed.
//
// While an entry is executing the history is locked: the change of path it causes adds nothing
// (that is the entry going back or forward), and an AddUnique is parked until it ends (TakeParked).

#include <cstddef>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

template <class Item>
class PaneHistory
{
public:
    // PATH_HISTORY_SIZE includes the newly appended entry.
    static constexpr int Cap = 30;
    using Same = std::function<bool(const Item& added, const Item& listed)>;

    explicit PaneHistory(bool pureBackward = false) : pureBackward_(pureBackward) {}

    // ClearHistory: the entries and the parked one go; the forward index stays as it was (native's:
    // the next Add resets it, a Forward on the empty history moves nothing)
    void Clear()
    {
        paths_.clear();
        parked_.reset();
    }

    int Count() const { return static_cast<int>(paths_.size()); }
    Item& At(int i) { return *paths_[i]; }
    const Item& At(int i) const { return *paths_[i]; }
    int ForwardIndex() const { return forward_; } // -1: none; else entries from here on are forward
    void SetForwardIndex(int index) { forward_ = (index >= 0 && index < Count()) ? index : -1; }

    bool HasForward() const { return forward_ != -1; }
    bool HasBackward() const { return BackCount() > 1; }
    bool HasPaths() const { return !paths_.empty(); }
    bool Locked() const { return lock_; }
    void SetLocked(bool locked) { lock_ = locked; }

    // The current entry (the last one before the forward part), or null (an empty history, or a
    // forward index of 0, which native reports as unexpected)
    Item* Current()
    {
        if (paths_.empty())
            return nullptr;
        if (forward_ == -1)
            return paths_.back().get();
        return forward_ > 0 ? paths_[forward_ - 1].get() : nullptr;
    }

    // AddPath: 'item' after the current entry, unless it is the current entry already ('same'); the
    // forward part is dropped. Ignored while locked (an entry executing).
    void Add(std::unique_ptr<Item> item, const Same& same)
    {
        if (lock_ || !item)
            return;
        if (const Item* current = Current())
            if (same(*item, *current))
                return;
        Append(std::move(item));
    }

    // AddPathUnique: an entry equal to 'item' anywhere moves to the end ('merge' updates it from
    // 'item' first); else 'item' is appended as Add does. Parked while locked.
    void AddUnique(std::unique_ptr<Item> item, const Same& same,
                   const std::function<void(Item& listed, Item& added)>& merge = {})
    {
        if (!item)
            return;
        if (lock_)
        {
            parked_ = std::move(item); // native reports a second one as unexpected and keeps the last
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

    // RemoveActualPath: the last entry goes when it is 'item' (only without a forward part). Ignored
    // while locked.
    void RemoveCurrent(const Item& item, const Same& same)
    {
        if (lock_ || paths_.empty() || forward_ != -1)
            return;
        if (same(item, *paths_.back()))
            paths_.pop_back();
    }

    // The entries a Back or Forward drop-down lists, as indexes into the history, in its order:
    // forward the oldest first (menu ids from 1), back the most recent first (menu ids from 2)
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

    // FillHistoryPopupMenu's entries: up to the current one, the newest first, at most 'maxCount'
    // (-1: all)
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

    // Execute: the 'index'-th entry forward (from 1) or back (from 2: 2 is the previous folder), as
    // the drop-downs number them; 'allItems' lets back reach the current entry too (Alt+F12).
    // 'execute' changes the panel's path, locked; false means the panel stayed where it was (the
    // path could not be closed), and the forward index does not move. Returns the entry executed when
    // the panel moved, else null. The caller then applies TakeParked() and, for a pure-backward
    // history, may Remove the entry returned.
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
            index--; // the back list is numbered from 2
            if (HasBackward() || (allItems && HasPaths()))
            {
                const int count = BackCount() - 1;
                if (count - index >= 0) // somewhere to go (not past the oldest)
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

    // The AddUnique parked while an entry executed (null when none): the caller adds it again
    std::unique_ptr<Item> TakeParked() { return std::move(parked_); }
    Item* Parked() { return parked_.get(); }

    // Removes 'item' (an entry executed from a pure-backward history: Alt+F12 with removal)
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
