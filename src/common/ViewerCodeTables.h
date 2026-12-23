// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cwctype>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace sally::viewer
{

using ByteTable = std::array<std::uint8_t, 256>;

inline ByteTable IdentityByteTable()
{
    ByteTable table{};
    for (int i = 0; i < 256; i++)
        table[static_cast<size_t>(i)] = static_cast<std::uint8_t>(i);
    return table;
}

inline void ChainByteTable(ByteTable& table, const ByteTable& map)
{
    for (std::uint8_t& b : table)
        b = map[b];
}

struct CodeTableRow
{
    bool separator = false;
    std::wstring name;
    ByteTable table{};
};

inline bool SameConversionName(const std::wstring& a, const std::wstring& b)
{
    const auto plain = [](const std::wstring& name) {
        std::wstring out;
        for (const wchar_t c : name)
            if (c > L' ' && c != L'-' && c != L'&')
                out += static_cast<wchar_t>(std::towlower(c));
        return out;
    };
    return plain(a) == plain(b);
}

struct CodeTableSet
{
    std::wstring winCodePage;
    std::uint32_t winCodePageId = 0xFFFFFFFF;
    std::wstring description;
    bool fromFile = false;
    std::vector<CodeTableRow> rows;
    std::vector<std::wstring> errors;

    int Count() const { return static_cast<int>(rows.size()); }

    bool Valid(int codeType) const
    {
        return codeType >= 0 && codeType < Count() + 1 && (codeType == 0 || !rows[static_cast<size_t>(codeType - 1)].separator);
    }
    void Next(int& codeType) const
    {
        for (int i = codeType + 1; i < Count() + 1; i++)
            if (!rows[static_cast<size_t>(i - 1)].separator)
            {
                codeType = i;
                return;
            }
        codeType = 0;
    }
    void Previous(int& codeType) const
    {
        if (codeType > Count())
            codeType = Count();
        if (codeType == 0)
            codeType = Count() + 1;
        for (int i = codeType - 1; i > 0; i--)
            if (!rows[static_cast<size_t>(i - 1)].separator)
            {
                codeType = i;
                return;
            }
        codeType = 0;
    }
    const ByteTable* Table(int codeType) const
    {
        return Valid(codeType) && codeType > 0 ? &rows[static_cast<size_t>(codeType - 1)].table : nullptr;
    }
    bool CodeName(int codeType, const std::wstring& none, std::wstring& name) const
    {
        name.clear();
        if (!Valid(codeType))
            return false;
        name = codeType == 0 ? none : rows[static_cast<size_t>(codeType - 1)].name;
        return true;
    }
    bool CodeType(const std::wstring& coding, int& codeType) const
    {
        for (int i = 0; i < Count(); i++)
        {
            const CodeTableRow& row = rows[static_cast<size_t>(i)];
            if (row.separator)
                continue;
            size_t n = 0, c = 0;
            const std::wstring& name = row.name;
            auto skip = [](const std::wstring& s, size_t& at) {
                while (at < s.size() && (s[at] <= L' ' || s[at] == L'-' || s[at] == L'&'))
                    at++;
            };
            for (;;)
            {
                skip(name, n);
                skip(coding, c);
                if (n >= name.size() || c >= coding.size() || std::towlower(name[n]) != std::towlower(coding[c]))
                    break;
                n++;
                c++;
            }
            if (n >= name.size() && c >= coding.size())
            {
                codeType = i + 1;
                return true;
            }
        }
        codeType = 0;
        return false;
    }
};

inline std::wstring ConversionCaptionName(const std::wstring& name)
{
    std::wstring out;
    for (size_t i = 0; i < name.size(); i++)
    {
        if (name[i] == L'&')
        {
            if (i + 1 < name.size() && name[i + 1] == L'&')
                out.push_back(L'&'), i++;
            continue;
        }
        out.push_back(name[i]);
    }
    while (!out.empty() && out.back() == L' ')
        out.pop_back();
    return out;
}

using CodeTableFileReader = std::function<bool(const std::wstring& fileName, ByteTable& table)>;

inline void ParseConvertCfg(const std::string& cfg, const CodeTableFileReader& readFile, const ByteTable& oemToAnsi,
                            const ByteTable& ansiToOem, CodeTableSet& set)
{
    set.rows.clear();
    set.errors.clear();
    auto text = [](const std::string& s, size_t from, size_t to) {
        std::wstring w;
        for (size_t i = from; i < to; i++)
            w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(s[i])));
        return w;
    };
    auto startsWith = [&](size_t at, size_t end, const char* key) {
        size_t i = 0;
        for (; key[i] != 0; i++)
            if (at + i >= end || std::towupper(static_cast<unsigned char>(cfg[at + i])) != static_cast<wint_t>(key[i]))
                return false;
        return true;
    };
    size_t at = 0;
    while (at < cfg.size())
    {
        size_t end = at;
        while (end < cfg.size() && cfg[end] != '\r' && cfg[end] != '\n')
            end++;
        size_t next = end;
        if (next < cfg.size())
            next += cfg[next] == '\r' && next + 1 < cfg.size() && cfg[next + 1] == '\n' ? 2 : 1;
        auto trimmed = [&](size_t from, size_t max) {
            size_t to = (std::min)(end, from + max);
            while (to > from && (cfg[to - 1] == ' ' || cfg[to - 1] == '\t'))
                to--;
            return text(cfg, from, to);
        };
        if (startsWith(at, end, "WINDOWS_CODE_PAGE_IDENTIFIER="))
        {
            std::uint32_t id = 0;
            bool digits = false;
            for (size_t i = at + 29; i < end && cfg[i] >= '0' && cfg[i] <= '9'; i++)
                id = id * 10 + static_cast<std::uint32_t>(cfg[i] - '0'), digits = true;
            if (digits)
                set.winCodePageId = id;
            else
                set.errors.push_back(text(cfg, at, end));
        }
        else if (startsWith(at, end, "WINDOWS_CODE_PAGE_DESCRIPTION="))
            set.description = trimmed(at + 30, 100);
        else if (startsWith(at, end, "WINDOWS_CODE_PAGE="))
            set.winCodePage = trimmed(at + 18, 100);
        else if (end - at >= 2 && cfg[at] == '=' && cfg[at + 1] == '=')
        {
            CodeTableRow row;
            row.separator = true;
            set.rows.push_back(row);
        }
        else if (at < end && cfg[at] != '#')
        {
            size_t eq = at;
            bool white = true;
            while (eq < end && cfg[eq] != '=')
            {
                if (cfg[eq] != ' ' && cfg[eq] != '\t')
                    white = false;
                eq++;
            }
            if (eq < end && eq > at)
            {
                CodeTableRow row;
                row.name = text(cfg, at, (std::min)(eq, at + 199));
                row.table = IdentityByteTable();
                bool good = true;
                size_t from = eq + 1;
                while (good)
                {
                    size_t to = from;
                    while (to < end && cfg[to] != '|')
                        to++;
                    if (to > from)
                    {
                        const std::wstring file = text(cfg, from, to);
                        if (file[0] == L':')
                        {
                            std::wstring name;
                            for (size_t i = 1; i < file.size(); i++)
                                name.push_back(static_cast<wchar_t>(std::towlower(file[i])));
                            if (name == L"ansi->oem")
                                ChainByteTable(row.table, ansiToOem);
                            else if (name == L"oem->ansi")
                                ChainByteTable(row.table, oemToAnsi);
                            else
                                good = false;
                        }
                        else
                        {
                            ByteTable map{};
                            if (readFile && readFile(file, map))
                                ChainByteTable(row.table, map);
                            else
                                good = false;
                        }
                    }
                    if (to >= end)
                        break;
                    from = to + 1;
                }
                if (good)
                    set.rows.push_back(row);
                else
                    set.errors.push_back(text(cfg, at, end));
            }
            else if (!white || (eq < end && cfg[eq] == '='))
                set.errors.push_back(text(cfg, at, end));
        }
        at = next;
    }
    set.fromFile = true;
}

inline CodeTableSet DefaultCodeTables(const std::wstring& ansi, const std::wstring& oemToAnsiName,
                                      const std::wstring& ansiToOemName, const ByteTable& oemToAnsi,
                                      const ByteTable& ansiToOem)
{
    CodeTableSet set;
    set.winCodePage = ansi;
    CodeTableRow row;
    row.name = oemToAnsiName;
    row.table = oemToAnsi;
    set.rows.push_back(row);
    row.name = ansiToOemName;
    row.table = ansiToOem;
    set.rows.push_back(row);
    return set;
}

inline std::wstring BestConversionDirectory(const std::wstring& configured, std::uint32_t codePage,
                                            const std::vector<std::pair<std::wstring, std::uint32_t>>& loaded)
{
    auto same = [](const std::wstring& a, const std::wstring& b) {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); i++)
            if (std::towlower(a[i]) != std::towlower(b[i]))
                return false;
        return true;
    };
    if (configured.empty() || configured[0] != L'*')
        for (const auto& dir : loaded)
            if (same(dir.first, configured))
                return dir.first;
    for (const auto& dir : loaded)
        if (dir.second == codePage)
            return dir.first;
    for (const auto& dir : loaded)
        if (same(dir.first, L"westeuro"))
            return dir.first;
    return loaded.empty() ? std::wstring() : loaded.front().first;
}

}
