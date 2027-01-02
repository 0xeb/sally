// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

class StoredSelectionNames
{
public:
    using Compare = std::function<int(const std::wstring&, const std::wstring&)>;

    void Clear()
    {
        dirs_.clear();
        files_.clear();
        sorted_ = true;
    }
    void Add(bool directory, std::wstring name)
    {
        (directory ? dirs_ : files_).push_back(std::move(name));
        sorted_ = false;
    }
    size_t Count() const { return dirs_.size() + files_.size(); }
    bool Contains(bool directory, const std::wstring& name, const Compare& compare)
    {
        if (!sorted_)
        {
            const auto less = [&compare](const std::wstring& a, const std::wstring& b) { return compare(a, b) < 0; };
            std::sort(dirs_.begin(), dirs_.end(), less);
            std::sort(files_.begin(), files_.end(), less);
            sorted_ = true;
        }
        const std::vector<std::wstring>& names = directory ? dirs_ : files_;
        const auto at = std::lower_bound(names.begin(), names.end(), name,
                                         [&compare](const std::wstring& a, const std::wstring& b) { return compare(a, b) < 0; });
        return at != names.end() && compare(*at, name) == 0;
    }

private:
    std::vector<std::wstring> dirs_;
    std::vector<std::wstring> files_;
    bool sorted_ = true;
};

enum class StoredSelectionOperation
{
    Replace,
    Add,
    Remove,
    Intersect,
};

inline bool StoredSelectionApply(StoredSelectionOperation operation, bool selected, bool stored)
{
    switch (operation)
    {
    case StoredSelectionOperation::Replace:
        return stored;
    case StoredSelectionOperation::Add:
        return selected || stored;
    case StoredSelectionOperation::Remove:
        return selected && !stored;
    case StoredSelectionOperation::Intersect:
        return selected && stored;
    }
    return selected;
}

inline std::vector<std::wstring> StoredSelectionNamesFromText(const std::wstring& text, bool slashToo = false)
{
    std::vector<std::wstring> names;
    size_t begin = 0;
    for (size_t s = 0; s <= text.size(); s++)
    {
        if (s < text.size() && text[s] != L'\r' && text[s] != L'\n' && text[s] != 0)
            continue;
        if (s > begin)
        {
            std::wstring name = text.substr(begin, s - begin);
            if (!name.empty() && (name.back() == L'\\' || (slashToo && name.back() == L'/')))
                name.pop_back();
            while (!name.empty() && name.back() <= L' ')
                name.pop_back();
            const size_t separator = slashToo ? name.find_last_of(L"\\/") : name.find_last_of(L'\\');
            if (separator != std::wstring::npos)
                name.erase(0, separator + 1);
            size_t first = 0;
            while (first < name.size() && name[first] <= L' ')
                ++first;
            name.erase(0, first);
            if (!name.empty() && name != L"." && name != L"..")
                names.push_back(std::move(name));
        }
        begin = s + 1;
    }
    return names;
}

inline std::wstring StoredSelectionClipboardText(const std::vector<std::wstring>& names)
{
    std::wstring text;
    for (const std::wstring& name : names)
    {
        text += name;
        text += L"\r\n";
    }
    return text;
}
