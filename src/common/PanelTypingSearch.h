// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace sally::input
{
    enum class TreeTypingFollow : unsigned
    {
        OnExit = 0,
        Delayed = 1
    };
    inline TreeTypingFollow NormalizeTreeTypingFollow(unsigned value) noexcept
    {
        return value == 1 ? TreeTypingFollow::Delayed : TreeTypingFollow::OnExit;
    }

    // A synchronous view supplied by either the real Files rows or the Tree's
    // expanded-node projection. No panel storage or filesystem operation is involved.
    struct TypingSearchEntry
    {
        const wchar_t* Name = L"";
        bool HasExtension = false;
        bool Parent = false;
    };

    inline void EraseTypingCharacter(std::wstring& text)
    {
        if (text.empty())
            return;
        const auto last = static_cast<unsigned>(text.back());
        text.pop_back();
        if (last >= 0xdc00 && last <= 0xdfff && !text.empty())
        {
            const auto first = static_cast<unsigned>(text.back());
            if (first >= 0xd800 && first <= 0xdbff)
                text.pop_back();
        }
    }

    inline std::wstring NextTypingCharacter(std::wstring_view name, std::size_t offset)
    {
        if (offset >= name.size())
            return {};
        auto length = std::size_t{1};
        const auto first = static_cast<unsigned>(name[offset]);
        if (first >= 0xd800 && first <= 0xdbff && offset + 1 < name.size())
        {
            const auto next = static_cast<unsigned>(name[offset + 1]);
            if (next >= 0xdc00 && next <= 0xdfff)
                length = 2;
        }
        return std::wstring(name.substr(offset, length));
    }

    // Left shortens the displayed prefix while retaining an earlier wildcard when
    // the mask ends in two literal units, as in the Files panel's original search.
    template <class IsWild>
    void ShortenTypingMatch(std::wstring& query, std::wstring& matched, IsWild wild)
    {
        if (matched.empty())
            return;
        EraseTypingCharacter(matched);
        if (query.size() > 1 && !wild(query.back()) && !wild(query[query.size() - 2]))
            EraseTypingCharacter(query);
        else
            query = matched;
    }

    // The producer prepares the SAME mask with PrepareQSMask and supplies the SAME
    // AgreeQSMask matcher in both presentations. Buffer changes publish only on a
    // successful match; failures, including allocation errors, leave state untouched.
    template <class ReadEntry, class PrepareMask, class Match>
    bool FindTypingMatch(std::size_t count, int current, bool next, bool skip, bool whole,
                         const std::wstring& added, std::wstring& query, std::wstring& matched,
                         int& found, ReadEntry read, PrepareMask prepare, Match match)
    {
        auto proposed = query + added;
        const auto prepared = prepare(proposed);
        const int delta = next ? 1 : -1;
        const auto begin = static_cast<std::int64_t>(current) + (skip ? delta : 0);
        for (auto index = begin; index >= 0 && static_cast<std::uint64_t>(index) < count; index += delta)
        {
            const auto entry = read(static_cast<std::size_t>(index));
            int offset = 0;
            if (entry.Parent ? proposed.empty() : match(entry.Name, entry.HasExtension, prepared, whole, offset))
            {
                auto prefix = entry.Parent ? std::wstring{} : std::wstring(entry.Name, static_cast<std::size_t>(offset));
                query.swap(proposed);
                matched.swap(prefix);
                found = static_cast<int>(index);
                return true;
            }
        }
        return false;
    }

    // Search preview is deliberately not an accepted navigation location. Its owner
    // resolves the cursor against a live expanded projection and commits on Finish.
    struct TreeTypingCursor
    {
        bool Active = false;
        TreeTypingFollow Follow = TreeTypingFollow::OnExit;
        std::uint64_t Node = 0, Epoch = 0;
        std::wstring Query, Matched;

        void Start(std::uint64_t selected, unsigned policy)
        {
            if (Active)
                return;
            Query.clear();
            Matched.clear();
            Node = selected;
            Follow = NormalizeTreeTypingFollow(policy);
            Active = true;
            ++Epoch;
        }
        void Move(std::uint64_t node) noexcept
        {
            if (Node != node)
            {
                Node = node;
                ++Epoch;
            }
        }
        void End() noexcept
        {
            Active = false;
            Node = 0;
            Query.clear();
            Matched.clear();
            ++Epoch;
        }
    };
} // namespace sally::input
