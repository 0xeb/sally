// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CommandSearch.h"
#include "../text/CaseFolding.h"
#include <algorithm>
#include <cwctype>
#include <limits>

namespace sally::commands
{
std::wstring DisplayActionText(const std::wstring& menuText)
{
    std::wstring result;
    for (std::size_t i = 0; i < menuText.size() && menuText[i] != L'\t'; ++i)
    {
        const auto ch = menuText[i];
        const bool suffix = (ch == L'(' || ch == L'\uff08') && i + 3 < menuText.size() &&
            menuText[i + 1] == L'&' && menuText[i + 2] != L'&' && !iswspace(menuText[i + 2]) &&
            menuText[i + 3] == (ch == L'(' ? L')' : L'\uff09');
        if (suffix)
        {
            while (!result.empty() && iswspace(result.back())) result.pop_back();
            i += 3;
        }
        else if (ch != L'&') result += ch;
        else if (i + 1 < menuText.size() && menuText[i + 1] == L'&') { result += L'&'; ++i; }
    }
    return result;
}
namespace
{
std::wstring Normalize(const std::wstring& text, bool menuMarkup)
{
    const auto input = menuMarkup ? DisplayActionText(text) : text;
    std::wstring result;
    for (const auto ch : input)
        if (iswspace(ch))
        {
            if (!result.empty() && result.back() != L' ') result += L' ';
        }
        else result += ch;
    if (!result.empty() && result.back() == L' ') result.pop_back();
    return sally::text::Fold(result);
}
}

std::wstring SearchText(const std::wstring& text) { return Normalize(text, true); }

namespace
{
int Match(const std::wstring& name, const std::wstring& query)
{
    if (name.compare(0, query.size(), query) == 0)
        return 0;
    const auto position = name.find(query);
    if (position != std::wstring::npos)
        return position > 0 && name[position - 1] == L' ' ? 1 : 2;
    return -1;
}
bool Subsequence(const std::wstring& name, const std::wstring& query)
{
    auto pos = name.begin();
    for (wchar_t ch : query)
    {
        pos = std::find(pos, name.end(), ch);
        if (pos == name.end())
            return false;
        ++pos;
    }
    return true;
}
}

static std::vector<SearchHit> SearchImpl(const std::vector<SearchRecord>& records, const std::wstring& query,
    bool availableOnly, const std::vector<std::wstring>& recents, bool literalNames)
{
    const auto needle = Normalize(query, false); // user input has no mnemonic markup
    std::vector<SearchHit> result;
    for (std::size_t i = 0; i < records.size(); ++i)
    {
        const auto& record = records[i];
        if (availableOnly && !record.Available)
            continue;
        int rank = -1;
        if (needle.empty())
        {
            const auto recent = std::find(recents.begin(), recents.end(), record.Id);
            rank = recent == recents.end() ? std::numeric_limits<int>::max() : static_cast<int>(recent - recents.begin());
        }
        else
        {
            const auto name = Normalize(record.Name, !literalNames);
            rank = Match(name, needle);
            if (rank < 0)
            {
                for (const auto& alias : record.Aliases)
                    if (Match(SearchText(alias), needle) >= 0)
                    {
                        rank = 3;
                        break;
                    }
            }
            // Provider and subsystem matches share the alias tier. Existing
            // name ranks and identity tie-breaking remain deterministic.
            const auto provider = Normalize(record.Provider, false);
            const auto category = record.Category == record.Provider ? std::wstring{} : Normalize(record.Category, true);
            const auto qualified = provider + L" " + category + L" " + name;
            if (rank < 0 && ((!provider.empty() && Match(provider, needle) >= 0) ||
                (!category.empty() && Match(category, needle) >= 0) || Match(qualified, needle) >= 0)) rank = 3;
            if (rank < 0 && (Subsequence(name, needle) || Subsequence(qualified, needle))) rank = 4;
        }
        if (rank >= 0)
            result.push_back({i, rank});
    }
    std::sort(result.begin(), result.end(), [&](const SearchHit& a, const SearchHit& b)
    {
        return a.Rank != b.Rank ? a.Rank < b.Rank : records[a.Index].Id < records[b.Index].Id;
    });
    return result;
}

std::vector<SearchHit> Search(const std::vector<SearchRecord>& records, const std::wstring& query,
    bool availableOnly, const std::vector<std::wstring>& recents)
{
    return SearchImpl(records, query, availableOnly, recents, false);
}
std::vector<SearchHit> SearchLiteralNames(const std::vector<SearchRecord>& records, const std::wstring& query,
    bool availableOnly, const std::vector<std::wstring>& recents)
{
    return SearchImpl(records, query, availableOnly, recents, true);
}
}
