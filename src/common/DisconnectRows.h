// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// The rows of the Disconnect dialog (CDisconnectDialog::EnumConnections, InsertItem): the network connections by name,
// then the open plugin file systems in the order they were opened, each group under its heading.

#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

namespace sally::disconnect
{

enum class RowKind
{
    Group,
    Network,
    Plugin
};

struct Row
{
    RowKind kind = RowKind::Network;
    int icon = 0;
    std::wstring name;
    std::wstring path;
    bool active = false;      // the active panel's: selected when the dialog opens
    bool deviceless = false;  // a connection without a drive letter: disconnected by its path
    std::uintptr_t fs = 0;    // a plugin's file system
};

// _wcsicmp: below 0, 0 or above 0
inline int CompareNoCase(const std::wstring& a, const std::wstring& b)
{
    for (std::size_t i = 0;; i++)
    {
        const std::wint_t x = i < a.size() ? std::towlower(static_cast<std::wint_t>(a[i])) : 0;
        const std::wint_t y = i < b.size() ? std::towlower(static_cast<std::wint_t>(b[i])) : 0;
        if (x != y)
            return x < y ? -1 : 1;
        if (x == 0 && i >= a.size() && i >= b.size())
            return 0;
    }
}

// a network row before the first one of a greater name; 'onlyNew': not when the same connection is listed (the
// remembered ones come after the connected)
inline void InsertNetworkRow(std::vector<Row>& rows, Row row, bool onlyNew)
{
    if (onlyNew)
        for (const Row& listed : rows)
            if (listed.kind == row.kind && CompareNoCase(listed.name, row.name) == 0 && CompareNoCase(listed.path, row.path) == 0)
                return;
    std::size_t at = 0;
    while (at < rows.size() && !(rows[at].kind == row.kind && CompareNoCase(rows[at].name, row.name) > 0))
        at++;
    rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(at), std::move(row));
}

// the path in a plugin's text for the Change Drive menu: between its first and its second tab
inline std::wstring PluginRowPath(const std::wstring& text)
{
    const std::size_t first = text.find(L'\t');
    if (first == std::wstring::npos)
        return std::wstring();
    const std::size_t second = text.find(L'\t', first + 1);
    return text.substr(first + 1, second == std::wstring::npos ? second : second - first - 1);
}

// rows with the same path from 'from' on ('equal') get " [1]", " [2]", ...; 'number' may give a row a higher one than
// the next free (native: the one it had before)
template <typename Equal, typename Number>
void NumberEqualPaths(std::vector<Row>& rows, std::size_t from, Equal equal, Number number)
{
    for (std::size_t i = from; i < rows.size(); i++)
    {
        const std::wstring path = rows[i].path;
        bool numbered = false;
        int next = 1;
        for (std::size_t other = i + 1; other < rows.size(); other++)
            if (equal(path, rows[other].path))
            {
                if (!numbered)
                {
                    next = number(rows[i], next);
                    rows[i].path = path + L" [" + std::to_wstring(next++) + L"]";
                    numbered = true;
                }
                next = number(rows[other], next);
                rows[other].path += L" [" + std::to_wstring(next++) + L"]";
            }
    }
}

inline void NumberEqualPaths(std::vector<Row>& rows, std::size_t from)
{
    NumberEqualPaths(
        rows, from, [](const std::wstring& a, const std::wstring& b) { return CompareNoCase(a, b) == 0; },
        [](const Row&, int next) { return next; });
}

// the row selected at first: the active panel's, else the first under the first heading
inline int FirstSelected(const std::vector<Row>& rows)
{
    for (std::size_t i = 0; i < rows.size(); i++)
        if (rows[i].active)
            return static_cast<int>(i);
    return rows.size() > 1 ? 1 : -1;
}

} // namespace sally::disconnect
