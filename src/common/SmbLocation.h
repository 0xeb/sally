// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cwctype>
#include <string>
#include <vector>

struct SmbLocation
{
    std::wstring domain, user, password;
    bool hasPassword = false;
    std::wstring host;
    unsigned port = 0;
    std::wstring share;
    std::vector<std::wstring> folders;
};

enum class SmbParse
{
    NotSmb,
    Ok,
    Invalid,
};

namespace smb_detail
{
constexpr unsigned DefaultPort = 445;

inline int Hex(wchar_t c)
{
    return c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1;
}

inline void AppendCodePoint(std::wstring& out, unsigned long c)
{
    if (sizeof(wchar_t) == 2 && c > 0xFFFF)
    {
        out += static_cast<wchar_t>(0xD800 + ((c - 0x10000) >> 10));
        out += static_cast<wchar_t>(0xDC00 + ((c - 0x10000) & 0x3FF));
    }
    else
        out += static_cast<wchar_t>(c);
}

inline bool Decode(const std::wstring& text, std::wstring& out)
{
    out.clear();
    for (size_t i = 0; i < text.size();)
    {
        auto byteAt = [&text](size_t at) {
            return at + 2 < text.size() && text[at] == L'%' && Hex(text[at + 1]) >= 0 && Hex(text[at + 2]) >= 0
                       ? Hex(text[at + 1]) * 16 + Hex(text[at + 2])
                       : -1;
        };
        const int first = byteAt(i);
        if (first < 0)
        {
            if (text[i] < L' ')
                return false;
            out += text[i++];
            continue;
        }
        i += 3;
        const int more = first < 0x80 ? 0 : first >= 0xC2 && first < 0xE0 ? 1 : first >= 0xE0 && first < 0xF0 ? 2 : first >= 0xF0 && first < 0xF5 ? 3 : -1;
        if (more < 0 || first < 0x20)
            return false;
        unsigned long c = more == 0 ? first : first & (0x3F >> more);
        for (int k = 0; k < more; k++, i += 3)
        {
            const int next = byteAt(i);
            if (next < 0x80 || next > 0xBF)
                return false;
            c = (c << 6) | (next & 0x3F);
        }
        if ((more == 2 && (c < 0x800 || (c >= 0xD800 && c < 0xE000))) || (more == 3 && (c < 0x10000 || c > 0x10FFFF)))
            return false;
        AppendCodePoint(out, c);
    }
    return true;
}

inline std::wstring Encode(const std::wstring& text)
{
    std::wstring out;
    for (size_t i = 0; i < text.size(); i++)
    {
        unsigned long c = static_cast<unsigned long>(text[i]);
        if (sizeof(wchar_t) == 2 && c >= 0xD800 && c < 0xDC00 && i + 1 < text.size())
            c = 0x10000 + ((c - 0xD800) << 10) + (static_cast<unsigned long>(text[++i]) - 0xDC00);
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '.' || c == '_' || c == '~' ||
            c == '$')
        {
            out += static_cast<wchar_t>(c);
            continue;
        }
        unsigned char bytes[4];
        int n = 0;
        if (c < 0x80)
            bytes[n++] = static_cast<unsigned char>(c);
        else if (c < 0x800)
        {
            bytes[n++] = static_cast<unsigned char>(0xC0 | (c >> 6));
            bytes[n++] = static_cast<unsigned char>(0x80 | (c & 0x3F));
        }
        else if (c < 0x10000)
        {
            bytes[n++] = static_cast<unsigned char>(0xE0 | (c >> 12));
            bytes[n++] = static_cast<unsigned char>(0x80 | ((c >> 6) & 0x3F));
            bytes[n++] = static_cast<unsigned char>(0x80 | (c & 0x3F));
        }
        else
        {
            bytes[n++] = static_cast<unsigned char>(0xF0 | (c >> 18));
            bytes[n++] = static_cast<unsigned char>(0x80 | ((c >> 12) & 0x3F));
            bytes[n++] = static_cast<unsigned char>(0x80 | ((c >> 6) & 0x3F));
            bytes[n++] = static_cast<unsigned char>(0x80 | (c & 0x3F));
        }
        const wchar_t* digits = L"0123456789ABCDEF";
        for (int k = 0; k < n; k++)
        {
            out += L'%';
            out += digits[bytes[k] >> 4];
            out += digits[bytes[k] & 15];
        }
    }
    return out;
}

inline bool IsSeparator(wchar_t c) { return c == L'/' || c == L'\\'; }

inline bool ParseNames(const std::wstring& text, size_t at, bool encoded, SmbLocation& location)
{
    while (at < text.size())
    {
        size_t end = at;
        while (end < text.size() && !IsSeparator(text[end]))
            end++;
        std::wstring name = text.substr(at, end - at);
        at = end + 1;
        if (encoded)
        {
            std::wstring decoded;
            if (!Decode(name, decoded) || decoded.find_first_of(L"/\\") != std::wstring::npos)
                return false;
            name.swap(decoded);
        }
        if (name.empty() || name == L".")
            continue;
        if (name == L"..")
        {
            if (location.folders.empty())
                return false;
            location.folders.pop_back();
        }
        else if (location.share.empty())
            location.share = name;
        else
            location.folders.push_back(name);
    }
    return true;
}

inline bool EqualNoCase(const std::wstring& a, const std::wstring& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (a[i] != b[i] && std::towlower(a[i]) != std::towlower(b[i]))
            return false;
    return true;
}

inline size_t Start(const std::wstring& text)
{
    size_t at = 0;
    while (at < text.size() && (text[at] <= L' ' || text[at] == L'"'))
        at++;
    return at;
}

struct PasswordSpan
{
    size_t colon = std::wstring::npos;
    size_t end = std::wstring::npos;
};

inline PasswordSpan FindPassword(const std::wstring& text, size_t authority)
{
    size_t end = authority;
    while (end < text.size() && !IsSeparator(text[end]))
        end++;
    size_t colon = text.find(L':', authority);
    for (size_t open = authority; open < end; open++)
        if (text[open] == L'[' && (open == authority || text[open - 1] == L'@') && colon > open)
        {
            const size_t close = text.find(L']', open);
            if (close < end)
                colon = text.find(L':', close);
            break;
        }
    PasswordSpan span;
    const size_t at = text.rfind(L'@');
    if (colon < end && at != std::wstring::npos && at > colon)
    {
        span.colon = colon;
        span.end = at;
    }
    return span;
}

inline bool ValidHost(const std::wstring& host, bool address)
{
    return host.find_first_not_of(L'.') != std::wstring::npos && host.find_first_of(L"/\\ \"?*<>|") == std::wstring::npos &&
           (host.find(L':') != std::wstring::npos) == address;
}

inline bool UrlAt(const std::wstring& text, size_t at) { return text.size() - at >= 6 && EqualNoCase(text.substr(at, 6), L"smb://"); }
}

inline bool SmbIsUrl(const std::wstring& text) { return smb_detail::UrlAt(text, smb_detail::Start(text)); }

inline bool SmbIsUnc(const std::wstring& text)
{
    return text.size() > 2 && text[0] == L'\\' && text[1] == L'\\' && !smb_detail::IsSeparator(text[2]) &&
           !((text[2] == L'?' || text[2] == L'.') && (text.size() == 3 || smb_detail::IsSeparator(text[3])));
}

inline std::wstring SmbTrimUrl(const std::wstring& text)
{
    size_t end = text.size();
    const size_t start = smb_detail::Start(text);
    while (end > start && (text[end - 1] <= L' ' || text[end - 1] == L'"'))
        end--;
    return text.substr(start, end - start);
}

inline SmbParse SmbParseUrl(const std::wstring& text, SmbLocation& location)
{
    using namespace smb_detail;
    location = SmbLocation();
    if (!UrlAt(text, 0))
        return SmbParse::NotSmb;
    size_t end = 6;
    while (end < text.size() && !IsSeparator(text[end]))
        end++;
    const PasswordSpan password = FindPassword(text, 6);
    if (password.colon != std::wstring::npos && password.end > end)
        return SmbParse::Invalid;
    std::wstring host = text.substr(6, end - 6);
    const size_t at = host.rfind(L'@');
    if (at != std::wstring::npos)
    {
        std::wstring user = host.substr(0, at);
        host.erase(0, at + 1);
        const size_t colon = user.find(L':');
        if (colon != std::wstring::npos)
        {
            location.hasPassword = true;
            if (!Decode(user.substr(colon + 1), location.password))
                return SmbParse::Invalid;
            user.resize(colon);
        }
        const size_t semicolon = user.find(L';');
        if (semicolon != std::wstring::npos)
        {
            if (!Decode(user.substr(0, semicolon), location.domain))
                return SmbParse::Invalid;
            user.erase(0, semicolon + 1);
        }
        if (!Decode(user, location.user))
            return SmbParse::Invalid;
    }
    std::wstring port;
    const bool address = !host.empty() && host[0] == L'[';
    if (address)
    {
        const size_t close = host.find(L']');
        if (close == std::wstring::npos || (close + 1 < host.size() && host[close + 1] != L':'))
            return SmbParse::Invalid;
        if (close + 1 < host.size())
            port = host.substr(close + 2);
        host = host.substr(1, close - 1);
    }
    else if (const size_t colon = host.find(L':'); colon != std::wstring::npos)
    {
        port = host.substr(colon + 1);
        host.resize(colon);
        if (port.empty())
            return SmbParse::Invalid;
    }
    for (wchar_t c : port)
    {
        if (c < L'0' || c > L'9' || (location.port = location.port * 10 + (c - L'0')) > 65535)
            return SmbParse::Invalid;
    }
    if (!port.empty() && location.port == 0)
        return SmbParse::Invalid;
    if (location.port == DefaultPort)
        location.port = 0;
    if (!Decode(host, location.host) || !ValidHost(location.host, address))
        return SmbParse::Invalid;
    return ParseNames(text, end, true, location) ? SmbParse::Ok : SmbParse::Invalid;
}

inline SmbParse SmbParseUnc(const std::wstring& text, SmbLocation& location)
{
    using namespace smb_detail;
    location = SmbLocation();
    if (!SmbIsUnc(text))
        return SmbParse::NotSmb;
    size_t end = 2;
    while (end < text.size() && !IsSeparator(text[end]))
        end++;
    location.host = text.substr(2, end - 2);
    if (!ValidHost(location.host, false))
        return SmbParse::Invalid;
    return ParseNames(text, end, false, location) ? SmbParse::Ok : SmbParse::Invalid;
}

inline std::wstring SmbUncPath(const SmbLocation& location)
{
    if (location.port != 0 || location.host.empty())
        return std::wstring();
    std::wstring host = location.host;
    if (host.find(L':') != std::wstring::npos)
    {
        for (wchar_t& c : host)
            c = c == L':' ? L'-' : c == L'%' ? L's' : c;
        host += L".ipv6-literal.net";
    }
    std::wstring path = L"\\\\" + host;
    if (!location.share.empty())
        path += L"\\" + location.share;
    for (const std::wstring& folder : location.folders)
        path += L"\\" + folder;
    return path;
}

inline std::wstring SmbShareUrl(const SmbLocation& location, bool withUser)
{
    std::wstring url = L"smb://";
    if (withUser && !location.user.empty())
    {
        if (!location.domain.empty())
            url += smb_detail::Encode(location.domain) + L";";
        url += smb_detail::Encode(location.user) + L"@";
    }
    if (location.host.find(L':') != std::wstring::npos)
    {
        url += L'[';
        for (wchar_t c : location.host)
            url += c == L'%' ? std::wstring(L"%25") : std::wstring(1, c);
        url += L']';
    }
    else
        url += smb_detail::Encode(location.host);
    if (location.port != 0)
        url += L":" + std::to_wstring(location.port);
    url += L"/";
    return url + smb_detail::Encode(location.share);
}

inline std::wstring SmbWithoutPassword(const std::wstring& text)
{
    size_t at = smb_detail::Start(text);
    if (text.size() - at < 4 || !smb_detail::EqualNoCase(text.substr(at, 4), L"smb:"))
        return text;
    for (at += 4; at < text.size() && smb_detail::IsSeparator(text[at]);)
        at++;
    const smb_detail::PasswordSpan span = smb_detail::FindPassword(text, at);
    return span.colon == std::wstring::npos ? text : text.substr(0, span.colon) + text.substr(span.end);
}

inline SmbParse SmbUrlToUnc(std::wstring& text)
{
    if (!SmbIsUrl(text))
    {
        text = SmbWithoutPassword(text);
        return SmbParse::NotSmb;
    }
    SmbLocation location;
    std::wstring unc;
    if (SmbParseUrl(SmbTrimUrl(text), location) == SmbParse::Ok)
        unc = SmbUncPath(location);
    text = unc.empty() ? SmbWithoutPassword(text) : unc;
    return unc.empty() ? SmbParse::Invalid : SmbParse::Ok;
}

inline void SmbSplitUser(const std::wstring& typed, std::wstring& domain, std::wstring& user)
{
    const size_t slash = typed.find_first_of(L"\\/");
    domain = slash == std::wstring::npos ? std::wstring() : typed.substr(0, slash);
    user = slash == std::wstring::npos ? typed : typed.substr(slash + 1);
}

struct SmbMount
{
    std::wstring source;
    std::wstring point;
    std::wstring user;
    std::wstring domain = {};
};

inline std::wstring SmbMountedPath(const std::vector<SmbMount>& mounts, const SmbLocation& location)
{
    using smb_detail::EqualNoCase;
    if (location.share.empty())
        return std::wstring();
    std::wstring best;
    size_t bestDepth = 0;
    for (const SmbMount& mount : mounts)
    {
        SmbLocation held;
        if (mount.source.compare(0, 2, L"//") != 0 || SmbParseUrl(L"smb:" + mount.source, held) != SmbParse::Ok)
            continue;
        const std::wstring& user = mount.user.empty() ? held.user : mount.user;
        const std::wstring& domain = mount.domain.empty() ? held.domain : mount.domain;
        if (!EqualNoCase(held.host, location.host) || held.port != location.port || !EqualNoCase(held.share, location.share) ||
            (!location.user.empty() && !user.empty() && !EqualNoCase(user, location.user)) ||
            (!location.domain.empty() && !domain.empty() && !EqualNoCase(domain, location.domain)) ||
            held.folders.size() > location.folders.size())
            continue;
        bool inside = true;
        for (size_t i = 0; i < held.folders.size(); i++)
            inside = inside && EqualNoCase(held.folders[i], location.folders[i]);
        if (!inside || (!best.empty() && held.folders.size() <= bestDepth))
            continue;
        best = mount.point;
        bestDepth = held.folders.size();
        for (size_t i = held.folders.size(); i < location.folders.size(); i++)
            best += L"/" + location.folders[i];
    }
    return best;
}
