// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Options > Export Configuration's file, toolkit-neutral: the configuration's key copied out of a registry
// (CopyRegistryBranchW into the memory registry), the keys and values named "*.hidden" dropped
// (RemoveHiddenKeysAndValues), and written as the memory registry's Dump writes it: UTF-16 with its byte-order
// mark, "Windows Registry Editor Version 5.00", the optional clearing line, then a heading for each key from the
// root's first child down (the root itself is not written: regedit cannot read it), each key's values before its
// subkeys, names and strings escaped (\\ \" \r \n), DWORDs as dword:%08x, every other type as hex wrapped as Dump
// wraps it.

#include "IRegistry.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace sally
{
namespace config_export_detail
{
// UTF-16 little-endian units (wchar_t is UTF-32 on Linux: a character past the BMP as its pair)
inline std::vector<std::uint8_t> ConfigExportUtf16Units(const std::wstring& text)
{
    std::vector<std::uint8_t> bytes;
    bytes.reserve(text.size() * 2);
    auto unit = [&bytes](std::uint32_t u) {
        bytes.push_back(static_cast<std::uint8_t>(u & 0xff));
        bytes.push_back(static_cast<std::uint8_t>(u >> 8));
    };
    for (wchar_t c : text)
    {
        const std::uint32_t code = static_cast<std::uint32_t>(c);
        if (code > 0xFFFF)
        {
            unit(0xD800 + ((code - 0x10000) >> 10));
            unit(0xDC00 + ((code - 0x10000) & 0x3FF));
        }
        else
            unit(code);
    }
    return bytes;
}

inline void AppendEscaped(std::wstring& output, const std::wstring& text)
{
    for (wchar_t c : text)
    {
        switch (c)
        {
        case L'\\': output += L"\\\\"; break;
        case L'\"': output += L"\\\""; break;
        case L'\r': output += L"\\r"; break;
        case L'\n': output += L"\\n"; break;
        default: output += c;
        }
    }
}

inline void AppendHex(std::wstring& output, std::uint32_t value, size_t minimumDigits)
{
    static constexpr wchar_t hex[] = L"0123456789abcdef";
    wchar_t digits[sizeof(value) * 2];
    size_t count = 0;
    do
    {
        digits[count++] = hex[value & 0x0f];
        value >>= 4;
    } while (value != 0);
    while (count < minimumDigits)
        digits[count++] = L'0';
    while (count != 0)
        output += digits[--count];
}

inline bool Hidden(const std::wstring& name)
{
    static const std::wstring suffix = L".hidden";
    return name.size() >= suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// CKey::Dump's value line
inline void AppendValue(std::wstring& out, const std::wstring& name, RegValueType type, const std::vector<std::uint8_t>& data)
{
    if (!name.empty())
    {
        out += L'\"';
        AppendEscaped(out, name);
        out += L'\"';
    }
    else
        out += L'@'; // the key's (Default) value
    out += L'=';
    if (type == RegValueType::DWord && data.size() == 4)
    {
        const std::uint32_t value = static_cast<std::uint32_t>(data[0]) | static_cast<std::uint32_t>(data[1]) << 8 |
                                    static_cast<std::uint32_t>(data[2]) << 16 | static_cast<std::uint32_t>(data[3]) << 24;
        out += L"dword:";
        AppendHex(out, value, 8);
        out += L"\r\n";
        return;
    }
    if (type == RegValueType::String)
    {
        // VT_STRING: the text up to its terminator
        std::wstring text;
        for (size_t i = 0; i + 1 < data.size(); i += 2)
        {
            const wchar_t c = static_cast<wchar_t>(data[i] | data[i + 1] << 8);
            if (c == 0)
                break;
            text += c;
        }
        out += L'\"';
        AppendEscaped(out, text);
        out += L"\"\r\n";
        return;
    }
    std::wstring line;
    if (type == RegValueType::Binary)
        line = L"hex:";
    else
    {
        line = L"hex(";
        AppendHex(line, static_cast<std::uint32_t>(type), 1);
        line += L"):";
    }
    size_t lineBudget = 82;
    const size_t overhead = line.size() + name.size() + 3;
    lineBudget = overhead < lineBudget ? lineBudget - overhead : 6;
    static constexpr wchar_t hex[] = L"0123456789abcdef";
    for (size_t i = 0; i < data.size(); i++)
    {
        line += hex[data[i] >> 4];
        line += hex[data[i] & 0x0f];
        if (i + 1 < data.size())
        {
            line += L',';
            lineBudget -= std::min<size_t>(lineBudget, 3);
            if (lineBudget < 6)
            {
                line += L"\\\r\n";
                out += line;
                line = L"  ";
                lineBudget = 80;
            }
        }
    }
    line += L"\r\n";
    out += line;
}

// CKey::Dump of one copied key: its heading, its values, its subkeys
inline bool AppendKey(std::wstring& out, IRegistry& registry, HKEY key, const std::wstring& keyName)
{
    out += L"\r\n[";
    out += keyName;
    out += L"]\r\n";
    std::vector<std::wstring> values;
    if (!registry.EnumValues(key, values).success)
        values.clear();
    for (const std::wstring& name : values)
    {
        if (Hidden(name))
            continue;
        RegValueType type = RegValueType::None;
        std::vector<std::uint8_t> data;
        if (!registry.GetValue(key, name.c_str(), type, data).success)
            return false; // RPE_VALUE_GET
        if (type == RegValueType::String || type == RegValueType::ExpandString || type == RegValueType::MultiString)
        {
            // the registry's text is wchar_t (UTF-32 on Linux): the file's is UTF-16
            std::wstring wide(data.size() / sizeof(wchar_t), L'\0');
            if (!wide.empty())
                std::memcpy(&wide[0], data.data(), wide.size() * sizeof(wchar_t));
            data = ConfigExportUtf16Units(wide);
        }
        AppendValue(out, name, type, data);
    }
    std::vector<std::wstring> subKeys;
    if (!registry.EnumSubKeys(key, subKeys).success)
        subKeys.clear();
    for (const std::wstring& name : subKeys)
    {
        if (Hidden(name))
            continue;
        HKEY sub = NULL;
        if (!registry.OpenKeyRead(key, name.c_str(), sub).success)
            return false; // RPE_KEY_OPEN
        std::wstring subName = keyName + L'\\';
        AppendEscaped(subName, name);
        const bool ok = AppendKey(out, registry, sub, subName);
        registry.CloseKey(sub);
        if (!ok)
            return false;
    }
    return true;
}
} // namespace config_export_detail

// ExportConfigurationW's text: 'rootName' the root's name as the file names it ("HKEY_CURRENT_USER"), 'root' and
// 'subKey' the configuration's key ("Software\Sally\1.0"); 'clearKey' puts "[-root\subKey]" first. False when the
// key cannot be opened or a value read (IDS_EXPORTCFG_REGERR).
inline bool ConfigExportRegText(IRegistry& registry, const std::wstring& rootName, HKEY root, const std::wstring& subKey,
                                bool clearKey, std::wstring& text)
{
    using namespace config_export_detail;
    HKEY key = NULL;
    if (!registry.OpenKeyRead(root, subKey.c_str(), key).success)
        return false; // RPE_KEY_OPEN
    text = L"\xFEFF"
           L"Windows Registry Editor Version 5.00\r\n";
    if (clearKey)
        text += L"\r\n[-" + rootName + L'\\' + subKey + L"]\r\n";
    // the memory registry's keys along the path (CreateKey(HKEY_CURRENT_USER, "Software\Sally\1.0")): a heading
    // each, without values
    std::wstring name = rootName;
    size_t start = 0;
    bool ok = true;
    while (true)
    {
        const size_t slash = subKey.find(L'\\', start);
        const std::wstring part = subKey.substr(start, slash == std::wstring::npos ? std::wstring::npos : slash - start);
        name += L'\\';
        AppendEscaped(name, part);
        if (slash == std::wstring::npos)
            break;
        text += L"\r\n[" + name + L"]\r\n";
        start = slash + 1;
    }
    ok = AppendKey(text, registry, key, name);
    registry.CloseKey(key);
    return ok;
}

// WriteWide's bytes: the text as UTF-16 little-endian
inline std::vector<std::uint8_t> ConfigExportUtf16Bytes(const std::wstring& text)
{
    return config_export_detail::ConfigExportUtf16Units(text);
}
} // namespace sally
