// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalLocale.h"
#include "SalText.h"

#ifdef _WIN32
inline int SalMultiByteToWideChar(UINT codePage, DWORD flags, const char* bytes, int length, wchar_t* out,
                                  int capacity)
{
    return ::MultiByteToWideChar(codePage, flags, bytes, length, out, capacity);
}
inline int SalWideCharToMultiByte(UINT codePage, DWORD flags, const wchar_t* text, int length, char* out,
                                  int capacity, const char* defaultChar, BOOL* usedDefaultChar)
{
    return ::WideCharToMultiByte(codePage, flags, text, length, out, capacity, defaultChar, usedDefaultChar);
}
inline UINT SalGetACP() { return ::GetACP(); }
inline UINT SalGetOEMCP() { return ::GetOEMCP(); }
inline BOOL SalIsValidCodePage(UINT codePage) { return ::IsValidCodePage(codePage); }
inline BOOL SalIsDBCSLeadByteEx(UINT codePage, BYTE value) { return ::IsDBCSLeadByteEx(codePage, value); }
inline BOOL SalCharToOemBuffA(const char* src, char* dst, DWORD length) { return ::CharToOemBuffA(src, dst, length); }
inline BOOL SalOemToCharBuffA(const char* src, char* dst, DWORD length) { return ::OemToCharBuffA(src, dst, length); }
inline BOOL SalCharToOemA(const char* src, char* dst) { return ::CharToOemA(src, dst); }
inline BOOL SalOemToCharA(const char* src, char* dst) { return ::OemToCharA(src, dst); }
inline BOOL SalGetStringTypeA(LCID locale, DWORD infoType, const char* src, int n, WORD* types)
{
    return ::GetStringTypeA(locale, infoType, src, n, types);
}
inline int SalGetLocaleInfoA(LCID locale, LCTYPE type, char* out, int capacity)
{
    return ::GetLocaleInfoA(locale, type, out, capacity);
}
inline int SalGetDateFormatA(LCID locale, DWORD flags, const SYSTEMTIME* date, const char* format, char* out,
                             int capacity)
{
    return ::GetDateFormatA(locale, flags, date, format, out, capacity);
}
inline int SalGetTimeFormatA(LCID locale, DWORD flags, const SYSTEMTIME* time, const char* format, char* out,
                             int capacity)
{
    return ::GetTimeFormatA(locale, flags, time, format, out, capacity);
}
#else
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <iconv.h>
#include <string>

#define CP_MACCP 2u
#define CP_THREAD_ACP 3u
#define CP_UTF7 65000u
#define MB_PRECOMPOSED 0x00000001u
#define MB_COMPOSITE 0x00000002u
#define MB_USEGLYPHCHARS 0x00000004u
#define MB_ERR_INVALID_CHARS 0x00000008u
#define WC_COMPOSITECHECK 0x00000200u
#define WC_DISCARDNS 0x00000010u
#define WC_SEPCHARS 0x00000020u
#define WC_DEFAULTCHAR 0x00000040u
#define WC_ERR_INVALID_CHARS 0x00000080u
#define WC_NO_BEST_FIT_CHARS 0x00000400u

namespace sal_codepage_detail
{
inline UINT Resolve(UINT codePage)
{
    switch (codePage)
    {
    case CP_ACP:
    case CP_THREAD_ACP:
        return CP_UTF8;
    case CP_OEMCP:
        return 437;
    case CP_MACCP:
        return 10000;
    default:
        return codePage;
    }
}
inline const char* IconvWide()
{
    static_assert(sizeof(wchar_t) == 4, "wchar_t is UTF-32 on POSIX");
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return "UTF-32BE";
#else
    return "UTF-32LE";
#endif
}
inline std::string IconvName(UINT codePage)
{
    if (codePage >= 28591 && codePage <= 28606)
        return "ISO-8859-" + std::to_string(codePage - 28590);
    switch (codePage)
    {
    case 20127: return "ASCII";
    case 20866: return "KOI8-R";
    case 21866: return "KOI8-U";
    case 51932: return "EUC-JP";
    case 51949: return "EUC-KR";
    case 54936: return "GB18030";
    case 50220: return "ISO-2022-JP";
    case 10000: return "MACINTOSH";
    case 65001: return "UTF-8";
    default: return "CP" + std::to_string(codePage);
    }
}
struct Iconv
{
    iconv_t cd;
    Iconv(const std::string& to, const std::string& from) : cd(iconv_open(to.c_str(), from.c_str())) {}
    ~Iconv()
    {
        if (valid())
            iconv_close(cd);
    }
    Iconv(const Iconv&) = delete;
    Iconv& operator=(const Iconv&) = delete;
    bool valid() const { return cd != reinterpret_cast<iconv_t>(-1); }
};
inline int Fail(DWORD error)
{
    SalSetLastError(error);
    return 0;
}
inline bool Decode(UINT cp, const char* bytes, size_t length, bool strict, std::wstring& out, DWORD& error)
{
    out.clear();
    if (cp == CP_UTF8)
    {
        const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes);
        const unsigned char* end = p + length;
        while (p < end)
        {
            unsigned c = *p;
            unsigned need = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : 99;
            unsigned cp32 = need == 0 ? c : need == 1 ? (c & 0x1F) : need == 2 ? (c & 0x0F) : (c & 0x07);
            bool ok = need != 99 && size_t(end - p) > need;
            for (unsigned i = 1; ok && i <= need; i++)
            {
                if ((p[i] & 0xC0) != 0x80)
                    ok = false;
                else
                    cp32 = (cp32 << 6) | (p[i] & 0x3F);
            }
            static const unsigned minimum[] = {0, 0x80, 0x800, 0x10000};
            if (ok && (cp32 < minimum[need] || cp32 > 0x10FFFF || (cp32 >= 0xD800 && cp32 <= 0xDFFF)))
                ok = false;
            if (!ok)
            {
                if (strict)
                {
                    error = ERROR_NO_UNICODE_TRANSLATION;
                    return false;
                }
                out += wchar_t(0xFFFD);
                p++;
                continue;
            }
            out += wchar_t(cp32);
            p += need + 1;
        }
        return true;
    }
    Iconv conv(IconvWide(), IconvName(cp));
    if (!conv.valid())
    {
        error = ERROR_INVALID_PARAMETER;
        return false;
    }
    char* in = const_cast<char*>(bytes);
    size_t inLeft = length;
    while (inLeft > 0)
    {
        wchar_t chunk[256];
        char* outPtr = reinterpret_cast<char*>(chunk);
        size_t outLeft = sizeof(chunk);
        const size_t r = iconv(conv.cd, &in, &inLeft, &outPtr, &outLeft);
        out.append(chunk, (sizeof(chunk) - outLeft) / sizeof(wchar_t));
        if (r == size_t(-1) && errno != E2BIG)
        {
            if (strict)
            {
                error = ERROR_NO_UNICODE_TRANSLATION;
                return false;
            }
            out += wchar_t(0xFFFD);
            in++;
            inLeft--;
        }
    }
    return true;
}

inline bool Encode(UINT cp, const wchar_t* text, size_t length, bool strict, char defaultChar, std::string& out,
                   bool& usedDefault, DWORD& error)
{
    out.clear();
    usedDefault = false;
    if (cp == CP_UTF8)
    {
        for (size_t i = 0; i < length; i++)
        {
            unsigned c = unsigned(text[i]);
            if (sizeof(wchar_t) == 2 && c >= 0xD800 && c <= 0xDBFF && i + 1 < length &&
                unsigned(text[i + 1]) >= 0xDC00 && unsigned(text[i + 1]) <= 0xDFFF)
                c = 0x10000 + ((c - 0xD800) << 10) + (unsigned(text[++i]) - 0xDC00);
            if ((c >= 0xD800 && c <= 0xDFFF) || c > 0x10FFFF)
            {
                if (strict)
                {
                    error = ERROR_NO_UNICODE_TRANSLATION;
                    return false;
                }
                c = 0xFFFD;
            }
            if (c < 0x80)
                out += char(c);
            else if (c < 0x800)
            {
                out += char(0xC0 | (c >> 6));
                out += char(0x80 | (c & 0x3F));
            }
            else if (c < 0x10000)
            {
                out += char(0xE0 | (c >> 12));
                out += char(0x80 | ((c >> 6) & 0x3F));
                out += char(0x80 | (c & 0x3F));
            }
            else
            {
                out += char(0xF0 | (c >> 18));
                out += char(0x80 | ((c >> 12) & 0x3F));
                out += char(0x80 | ((c >> 6) & 0x3F));
                out += char(0x80 | (c & 0x3F));
            }
        }
        return true;
    }
    Iconv conv(IconvName(cp), IconvWide());
    if (!conv.valid())
    {
        error = ERROR_INVALID_PARAMETER;
        return false;
    }
    char* in = reinterpret_cast<char*>(const_cast<wchar_t*>(text));
    size_t inLeft = length * sizeof(wchar_t);
    while (inLeft > 0)
    {
        char chunk[512];
        char* outPtr = chunk;
        size_t outLeft = sizeof(chunk);
        const size_t r = iconv(conv.cd, &in, &inLeft, &outPtr, &outLeft);
        out.append(chunk, sizeof(chunk) - outLeft);
        if (r == size_t(-1) && errno != E2BIG)
        {
            out += defaultChar;
            usedDefault = true;
            in += sizeof(wchar_t);
            inLeft -= sizeof(wchar_t);
        }
    }
    char tail[32];
    char* outPtr = tail;
    size_t outLeft = sizeof(tail);
    iconv(conv.cd, nullptr, nullptr, &outPtr, &outLeft);
    out.append(tail, sizeof(tail) - outLeft);
    return true;
}
}

inline BOOL SalIsValidCodePage(UINT codePage)
{
    if (codePage == CP_UTF8)
        return TRUE;
    if (codePage == CP_ACP || codePage == CP_OEMCP || codePage == CP_MACCP || codePage == CP_THREAD_ACP ||
        codePage == 1200 || codePage == 1201)
        return FALSE;
    sal_codepage_detail::Iconv conv(sal_codepage_detail::IconvWide(), sal_codepage_detail::IconvName(codePage));
    return conv.valid() ? TRUE : FALSE;
}
inline UINT SalGetACP() { return CP_UTF8; }
inline UINT SalGetOEMCP() { return 437; }

inline int SalMultiByteToWideChar(UINT codePage, DWORD flags, const char* bytes, int length, wchar_t* out,
                                  int capacity)
{
    using namespace sal_codepage_detail;
    if (bytes == nullptr || length == 0 || capacity < 0 || (capacity > 0 && out == nullptr))
        return Fail(ERROR_INVALID_PARAMETER);
    const UINT cp = Resolve(codePage);
    if (cp == CP_UTF8 && (flags & ~MB_ERR_INVALID_CHARS) != 0)
        return Fail(ERROR_INVALID_FLAGS);
    const size_t n = length < 0 ? std::strlen(bytes) + 1 : size_t(length);
    std::wstring text;
    DWORD error = 0;
    if (!Decode(cp, bytes, n, (flags & MB_ERR_INVALID_CHARS) != 0, text, error))
        return Fail(error);
    if (capacity == 0)
        return int(text.size());
    if (size_t(capacity) < text.size())
        return Fail(ERROR_INSUFFICIENT_BUFFER);
    std::wmemcpy(out, text.data(), text.size());
    return int(text.size());
}
inline int SalWideCharToMultiByte(UINT codePage, DWORD flags, const wchar_t* text, int length, char* out,
                                  int capacity, const char* defaultChar, BOOL* usedDefaultChar)
{
    using namespace sal_codepage_detail;
    if (text == nullptr || length == 0 || capacity < 0 || (capacity > 0 && out == nullptr))
        return Fail(ERROR_INVALID_PARAMETER);
    const UINT cp = Resolve(codePage);
    if (cp == CP_UTF8)
    {
        if ((flags & ~WC_ERR_INVALID_CHARS) != 0)
            return Fail(ERROR_INVALID_FLAGS);
        if (defaultChar != nullptr || usedDefaultChar != nullptr)
            return Fail(ERROR_INVALID_PARAMETER);
    }
    const size_t n = length < 0 ? std::wcslen(text) + 1 : size_t(length);
    std::string bytes;
    bool used = false;
    DWORD error = 0;
    if (!Encode(cp, text, n, (flags & WC_ERR_INVALID_CHARS) != 0, defaultChar != nullptr ? *defaultChar : '?', bytes,
                used, error))
        return Fail(error);
    if (usedDefaultChar != nullptr)
        *usedDefaultChar = used ? TRUE : FALSE;
    if (capacity == 0)
        return int(bytes.size());
    if (size_t(capacity) < bytes.size())
        return Fail(ERROR_INSUFFICIENT_BUFFER);
    std::memcpy(out, bytes.data(), bytes.size());
    return int(bytes.size());
}
inline BOOL SalIsDBCSLeadByteEx(UINT codePage, BYTE value)
{
    switch (sal_codepage_detail::Resolve(codePage))
    {
    case 932: return (value >= 0x81 && value <= 0x9F) || (value >= 0xE0 && value <= 0xFC);
    case 936:
    case 949:
    case 950: return value >= 0x81 && value <= 0xFE;
    default: return FALSE;
    }
}

namespace sal_codepage_detail
{
inline void Recode(UINT from, UINT to, const char* src, char* dst, size_t length)
{
    for (size_t i = 0; i < length; i++)
    {
        std::wstring w;
        std::string b;
        DWORD error = 0;
        bool used = false;
        if (Decode(from, src + i, 1, true, w, error) && w.size() == 1 && Encode(to, w.data(), 1, false, '?', b, used, error) &&
            b.size() == 1)
            dst[i] = b[0];
        else
            dst[i] = static_cast<unsigned char>(src[i]) < 0x80 ? src[i] : '?';
    }
}
}

inline BOOL SalCharToOemBuffA(const char* src, char* dst, DWORD length)
{
    if (src == nullptr || dst == nullptr)
        return FALSE;
    sal_codepage_detail::Recode(1252, 437, src, dst, length);
    return TRUE;
}
inline BOOL SalOemToCharBuffA(const char* src, char* dst, DWORD length)
{
    if (src == nullptr || dst == nullptr)
        return FALSE;
    sal_codepage_detail::Recode(437, 1252, src, dst, length);
    return TRUE;
}
inline BOOL SalCharToOemA(const char* src, char* dst)
{
    return src != nullptr && SalCharToOemBuffA(src, dst, DWORD(std::strlen(src) + 1));
}
inline BOOL SalOemToCharA(const char* src, char* dst)
{
    return src != nullptr && SalOemToCharBuffA(src, dst, DWORD(std::strlen(src) + 1));
}
inline BOOL SalGetStringTypeA(LCID, DWORD infoType, const char* src, int n, WORD* types)
{
    if (src == nullptr || types == nullptr)
        return FALSE;
    if (n < 0)
        n = int(std::strlen(src)) + 1;
    for (int i = 0; i < n; i++)
    {
        std::wstring w;
        DWORD error = 0;
        const wchar_t c = sal_codepage_detail::Decode(1252, src + i, 1, true, w, error) && w.size() == 1
                              ? w[0]
                              : wchar_t(static_cast<unsigned char>(src[i]));
        if (!SalGetStringType(infoType, &c, 1, &types[i]))
            return FALSE;
    }
    return TRUE;
}

namespace sal_codepage_detail
{
template <typename Format> inline int Narrowed(Format format, char* out, int capacity)
{
    const int wide = format(nullptr, 0);
    if (wide <= 0)
        return 0;
    std::wstring text(size_t(wide), L'\0');
    if (format(&text[0], wide) != wide)
        return 0;
    return SalWideCharToMultiByte(CP_ACP, 0, text.c_str(), wide, out, capacity, nullptr, nullptr);
}
inline std::wstring Widened(const char* text)
{
    std::wstring wide;
    DWORD error = 0;
    if (text != nullptr)
        Decode(CP_UTF8, text, std::strlen(text), false, wide, error);
    return wide;
}
}

inline int SalGetLocaleInfoA(LCID locale, LCTYPE type, char* out, int capacity)
{
    return sal_codepage_detail::Narrowed(
        [&](wchar_t* w, int n) { return SalGetLocaleInfo(locale, type, w, n); }, out, capacity);
}
inline int SalGetDateFormatA(LCID locale, DWORD flags, const SYSTEMTIME* date, const char* format, char* out,
                             int capacity)
{
    const std::wstring picture = sal_codepage_detail::Widened(format);
    return sal_codepage_detail::Narrowed(
        [&](wchar_t* w, int n) { return SalGetDateFormat(locale, flags, date, format ? picture.c_str() : nullptr, w, n); },
        out, capacity);
}
inline int SalGetTimeFormatA(LCID locale, DWORD flags, const SYSTEMTIME* time, const char* format, char* out,
                             int capacity)
{
    const std::wstring picture = sal_codepage_detail::Widened(format);
    return sal_codepage_detail::Narrowed(
        [&](wchar_t* w, int n) { return SalGetTimeFormat(locale, flags, time, format ? picture.c_str() : nullptr, w, n); },
        out, capacity);
}
#endif
