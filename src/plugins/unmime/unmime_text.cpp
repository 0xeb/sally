// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "unmime_text.h"

#include "common/Win32TextCodec.h"

bool DecodeUnmimeNameBytes(const std::string& bytes, std::wstring& name)
{
    return Win32DecodeAcpPermissive(bytes.data(), bytes.size(), name).Succeeded();
}

bool EqualUnmimeNameBytesAndWide(const std::string& bytes, const wchar_t* name)
{
    std::wstring decoded;
    return name != nullptr && DecodeUnmimeNameBytes(bytes, decoded) &&
           SalCompareStringOrdinal(decoded.c_str(), -1, name, -1, TRUE) == CSTR_EQUAL;
}

bool DecodeUnmimeAsciiToken(const std::string& bytes, std::wstring& token)
{
    std::wstring decoded;
    decoded.reserve(bytes.size());
    for (const unsigned char value : bytes)
    {
        if (value > 0x7f)
            return false;
        decoded.push_back(static_cast<wchar_t>(value));
    }
    token.swap(decoded);
    return true;
}

bool EncodeUnmimeAsciiToken(const std::wstring& token, std::string& bytes)
{
    std::string encoded;
    encoded.reserve(token.size());
    for (const wchar_t value : token)
    {
        if (value > 0x7f)
            return false;
        encoded.push_back(static_cast<char>(value));
    }
    bytes.swap(encoded);
    return true;
}

std::vector<std::wstring> SplitUnmimeMasks(const wchar_t* masks)
{
    std::vector<std::wstring> result;
    if (masks == nullptr)
        return result;

    std::wstring current;
    for (const wchar_t* cursor = masks;; ++cursor)
    {
        if (*cursor == L';' && cursor[1] == L';')
        {
            current.push_back(L';');
            ++cursor;
            continue;
        }
        if (*cursor == L';' || *cursor == L'\0')
        {
            const size_t first = current.find_first_not_of(L" \t\r\n");
            if (first != std::wstring::npos)
            {
                const size_t last = current.find_last_not_of(L" \t\r\n");
                result.emplace_back(current.substr(first, last - first + 1));
            }
            current.clear();
            if (*cursor == L'\0')
                break;
        }
        else
            current.push_back(*cursor);
    }
    return result;
}
