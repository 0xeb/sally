// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ui/HotPathMenu.h"

#include <array>
#include <string>

template <class Assigned>
int HotPathFirstUnassigned(const Assigned& assigned)
{
    for (int index = HotPathsWithKeys; index < HotPathsCount; index++)
        if (!assigned(index))
            return index;
    return -1;
}

inline std::wstring HotPathLiteralExpression(const std::wstring& folder)
{
    std::wstring expression;
    expression.reserve(folder.size());
    for (wchar_t ch : folder)
    {
        if (ch == L'$')
            expression.push_back(L'$');
        expression.push_back(ch);
    }
    return expression;
}

class HotPathState
{
public:
    struct Entry
    {
        std::wstring name;
        std::wstring path;
        bool visible = true;
        std::wstring expression;

        bool Assigned() const { return !name.empty() && !path.empty(); }
    };

    const Entry* Get(int index) const
    {
        return index >= 0 && index < HotPathsCount ? &entries_[static_cast<size_t>(index)] : nullptr;
    }

    bool Define(int index, const std::wstring& folder)
    {
        if (index < 0 || index >= HotPathsCount || folder.empty())
            return false;
        Entry& entry = entries_[static_cast<size_t>(index)];
        entry.name = folder;
        entry.path = folder;
        entry.expression.clear();
        return true;
    }

    bool Set(int index, const Entry& entry)
    {
        if (index < 0 || index >= HotPathsCount)
            return false;
        entries_[static_cast<size_t>(index)] = entry;
        return true;
    }

    int FirstUnassigned() const
    {
        return HotPathFirstUnassigned([this](int index) { return entries_[static_cast<size_t>(index)].Assigned(); });
    }

    static std::wstring LiteralExpression(const std::wstring& folder)
    {
        return HotPathLiteralExpression(folder);
    }

    static int DigitIndex(int digit)
    {
        return digit >= 0 && digit <= 9 ? (digit == 0 ? 9 : digit - 1) : -1;
    }

private:
    std::array<Entry, HotPathsCount> entries_;
};
