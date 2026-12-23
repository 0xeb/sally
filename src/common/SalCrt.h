// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifndef _WIN32
#include <cctype>
#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <ctime>
#include <cwctype>
#include <string>
#include <vector>

typedef int errno_t;

inline int _fseeki64(FILE* stream, int64_t offset, int origin)
{
    static_assert(sizeof(off_t) >= sizeof(offset), "64-bit stream offsets required");
    return fseeko(stream, offset, origin);
}
inline int64_t _ftelli64(FILE* stream) { return ftello(stream); }
#ifndef _TRUNCATE
#define _TRUNCATE ((size_t)-1)
#endif
#ifndef __int64
#ifdef __INT64_TYPE__
#define __int64 __INT64_TYPE__
#else
#define __int64 long long
#endif
#endif

template <typename T, size_t N> char (&SalCountofHelper(T (&)[N]))[N];
#define _countof(array) (sizeof(SalCountofHelper(array)))

namespace sal_crt_detail
{
template <typename Char> inline bool IsOneOf(Char c, const char* set)
{
    return c > 0 && c < 128 && std::strchr(set, char(c)) != nullptr;
}
template <typename Char> std::basic_string<Char> Translate(const Char* format, bool wideFormat)
{
    std::basic_string<Char> out;
    if (format == nullptr)
        return out;
    const Char* p = format;
    while (*p != 0)
    {
        if (*p != '%')
        {
            out += *p++;
            continue;
        }
        out += *p++;
        if (*p == '%')
        {
            out += *p++;
            continue;
        }
        while (IsOneOf(*p, "-+ #0'"))
            out += *p++;
        while (*p == '*' || (*p >= '0' && *p <= '9'))
            out += *p++;
        if (*p == '.')
        {
            out += *p++;
            while (*p == '*' || (*p >= '0' && *p <= '9'))
                out += *p++;
        }
        enum { None, Narrow, Wide, Other } width = None;
        if (p[0] == 'I' && p[1] == '6' && p[2] == '4')
        {
            out += 'l';
            out += 'l';
            p += 3;
            width = Other;
        }
        else if (p[0] == 'I' && p[1] == '3' && p[2] == '2')
        {
            p += 3;
            width = Other;
        }
        else if (p[0] == 'I')
        {
            out += 'z';
            p++;
            width = Other;
        }
        else if (p[0] == 'h' && p[1] != 'h' && (p[1] == 's' || p[1] == 'c' || p[1] == 'S' || p[1] == 'C'))
        {
            p++;
            width = Narrow;
        }
        else if ((p[0] == 'l' || p[0] == 'w') && (p[1] == 's' || p[1] == 'c' || p[1] == 'S' || p[1] == 'C'))
        {
            p++;
            width = Wide;
        }
        else
        {
            while (IsOneOf(*p, "hlLqjzt"))
                out += *p++;
            width = Other;
        }
        if (*p == 0)
            break;
        Char conversion = *p++;
        if (conversion == 's' || conversion == 'c' || conversion == 'S' || conversion == 'C')
        {
            const bool capital = conversion == 'S' || conversion == 'C';
            const Char base = conversion == 's' || conversion == 'S' ? Char('s') : Char('c');
            bool wide;
            if (width == Narrow)
                wide = false;
            else if (width == Wide)
                wide = true;
            else
                wide = wideFormat != capital;
            if (wide)
                out += 'l';
            out += base;
        }
        else
            out += conversion;
    }
    return out;
}

inline int Format(wchar_t* buffer, size_t count, const wchar_t* format, va_list args)
{
    const std::wstring translated = Translate(format, true);
    return std::vswprintf(buffer, count, translated.c_str(), args);
}
inline int Format(char* buffer, size_t count, const char* format, va_list args)
{
    const std::string translated = Translate(format, false);
    return std::vsnprintf(buffer, count, translated.c_str(), args);
}
inline int Measure(const wchar_t* format, va_list args)
{
    const std::wstring translated = Translate(format, true);
    std::vector<wchar_t> buffer(256);
    for (;;)
    {
        va_list copy;
        va_copy(copy, args);
        const int n = std::vswprintf(buffer.data(), buffer.size(), translated.c_str(), copy);
        va_end(copy);
        if (n >= 0)
            return n;
        if (buffer.size() > (1u << 26))
            return -1;
        buffer.resize(buffer.size() * 4);
    }
}
inline int Measure(const char* format, va_list args)
{
    const std::string translated = Translate(format, false);
    return std::vsnprintf(nullptr, 0, translated.c_str(), args);
}
template <typename Char>
inline int FormatSecure(Char* buffer, size_t size, size_t count, const Char* format, va_list args)
{
    if (buffer == nullptr || size == 0 || format == nullptr)
    {
        errno = EINVAL;
        return -1;
    }
    const size_t limit = count == _TRUNCATE || count + 1 > size ? size : count + 1;
    va_list measureArgs, renderArgs;
    va_copy(measureArgs, args);
    va_copy(renderArgs, args);
    const int needed = Measure(format, measureArgs);
    va_end(measureArgs);
    const int written = Format(buffer, limit, format, args);
    if (needed < 0 || written < 0 || size_t(needed) >= limit)
    {
        if (written < 0 && needed >= 0)
        {
            std::vector<Char> full(size_t(needed) + 1);
            Format(full.data(), full.size(), format, renderArgs);
            std::memcpy(buffer, full.data(), (limit - 1) * sizeof(Char));
        }
        va_end(renderArgs);
        buffer[limit - 1] = 0;
        if (count != _TRUNCATE && size_t(needed) + 1 > size)
            errno = ERANGE;
        return -1;
    }
    va_end(renderArgs);
    return written;
}
}

inline int _wcsnicmp(const wchar_t* a, const wchar_t* b, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        const wint_t ca = std::towlower(wint_t(a[i]));
        const wint_t cb = std::towlower(wint_t(b[i]));
        if (ca != cb)
            return ca < cb ? -1 : 1;
        if (ca == 0)
            return 0;
    }
    return 0;
}
inline int _wcsicmp(const wchar_t* a, const wchar_t* b) { return _wcsnicmp(a, b, size_t(-1)); }
inline int _strnicmp(const char* a, const char* b, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        const int ca = std::tolower(static_cast<unsigned char>(a[i]));
        const int cb = std::tolower(static_cast<unsigned char>(b[i]));
        if (ca != cb)
            return ca - cb;
        if (ca == 0)
            return 0;
    }
    return 0;
}
inline int _stricmp(const char* a, const char* b) { return _strnicmp(a, b, size_t(-1)); }
inline int _memicmp(const void* a, const void* b, size_t n)
{
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (size_t i = 0; i < n; i++)
    {
        const int cx = std::tolower(x[i]);
        const int cy = std::tolower(y[i]);
        if (cx != cy)
            return cx - cy;
    }
    return 0;
}
inline wchar_t* _wcsdup(const wchar_t* s) { return s == nullptr ? nullptr : ::wcsdup(s); }
inline char* _strdup(const char* s) { return s == nullptr ? nullptr : ::strdup(s); }
inline char* _strlwr(char* s)
{
    for (char* p = s; *p != 0; p++)
        *p = char(std::tolower(static_cast<unsigned char>(*p)));
    return s;
}
inline char* _strupr(char* s)
{
    for (char* p = s; *p != 0; p++)
        *p = char(std::toupper(static_cast<unsigned char>(*p)));
    return s;
}
inline wchar_t* _wcslwr(wchar_t* s)
{
    for (wchar_t* p = s; *p != 0; p++)
        *p = wchar_t(std::towlower(wint_t(*p)));
    return s;
}
inline wchar_t* _wcsupr(wchar_t* s)
{
    for (wchar_t* p = s; *p != 0; p++)
        *p = wchar_t(std::towupper(wint_t(*p)));
    return s;
}

inline int _wtoi(const wchar_t* s) { return int(std::wcstol(s, nullptr, 10)); }
inline long _wtol(const wchar_t* s) { return std::wcstol(s, nullptr, 10); }
inline long long _wtoi64(const wchar_t* s) { return std::wcstoll(s, nullptr, 10); }
inline long long _atoi64(const char* s) { return std::strtoll(s, nullptr, 10); }
inline long long _wcstoi64(const wchar_t* s, wchar_t** end, int radix) { return std::wcstoll(s, end, radix); }
inline unsigned long long _wcstoui64(const wchar_t* s, wchar_t** end, int radix) { return std::wcstoull(s, end, radix); }
inline long long _strtoi64(const char* s, char** end, int radix) { return std::strtoll(s, end, radix); }
inline unsigned long long _strtoui64(const char* s, char** end, int radix) { return std::strtoull(s, end, radix); }

namespace sal_crt_detail
{
template <typename Char> inline size_t ToText(unsigned long long magnitude, bool negative, int radix, Char* out)
{
    Char digits[72];
    size_t n = 0;
    do
    {
        const unsigned d = unsigned(magnitude % unsigned(radix));
        digits[n++] = Char(d < 10 ? '0' + d : 'a' + d - 10);
        magnitude /= unsigned(radix);
    } while (magnitude != 0);
    size_t len = 0;
    if (negative)
        out[len++] = '-';
    while (n > 0)
        out[len++] = digits[--n];
    out[len] = 0;
    return len;
}
template <typename Char> inline errno_t ToTextSecure(unsigned long long magnitude, bool negative, int radix, Char* out, size_t size)
{
    if (out == nullptr || size == 0 || radix < 2 || radix > 36)
        return EINVAL;
    Char tmp[72];
    const size_t len = ToText(magnitude, negative, radix, tmp);
    if (len + 1 > size)
    {
        out[0] = 0;
        return ERANGE;
    }
    std::memcpy(out, tmp, (len + 1) * sizeof(Char));
    return 0;
}
inline unsigned long long Magnitude(long long value, int radix, unsigned long long bitsMask, bool& negative)
{
    negative = radix == 10 && value < 0;
    return negative ? 0ull - (unsigned long long)value : ((unsigned long long)value & bitsMask);
}
}

inline wchar_t* _itow(int value, wchar_t* out, int radix)
{
    bool negative;
    const unsigned long long magnitude = sal_crt_detail::Magnitude(value, radix, 0xFFFFFFFFull, negative);
    sal_crt_detail::ToText(magnitude, negative, radix, out);
    return out;
}
inline char* _itoa(int value, char* out, int radix)
{
    bool negative;
    const unsigned long long magnitude = sal_crt_detail::Magnitude(value, radix, 0xFFFFFFFFull, negative);
    sal_crt_detail::ToText(magnitude, negative, radix, out);
    return out;
}
inline char* _i64toa(long long value, char* out, int radix)
{
    bool negative;
    const unsigned long long magnitude = sal_crt_detail::Magnitude(value, radix, ~0ull, negative);
    sal_crt_detail::ToText(magnitude, negative, radix, out);
    return out;
}
inline wchar_t* _i64tow(long long value, wchar_t* out, int radix)
{
    bool negative;
    const unsigned long long magnitude = sal_crt_detail::Magnitude(value, radix, ~0ull, negative);
    sal_crt_detail::ToText(magnitude, negative, radix, out);
    return out;
}
inline wchar_t* _ui64tow(unsigned long long value, wchar_t* out, int radix)
{
    sal_crt_detail::ToText(value, false, radix, out);
    return out;
}
inline char* _ui64toa(unsigned long long value, char* out, int radix)
{
    sal_crt_detail::ToText(value, false, radix, out);
    return out;
}
inline errno_t _itow_s(int value, wchar_t* out, size_t size, int radix)
{
    bool negative;
    const unsigned long long magnitude = sal_crt_detail::Magnitude(value, radix, 0xFFFFFFFFull, negative);
    return sal_crt_detail::ToTextSecure(magnitude, negative, radix, out, size);
}
inline errno_t _itoa_s(int value, char* out, size_t size, int radix)
{
    bool negative;
    const unsigned long long magnitude = sal_crt_detail::Magnitude(value, radix, 0xFFFFFFFFull, negative);
    return sal_crt_detail::ToTextSecure(magnitude, negative, radix, out, size);
}
inline errno_t _i64tow_s(long long value, wchar_t* out, size_t size, int radix)
{
    bool negative;
    const unsigned long long magnitude = sal_crt_detail::Magnitude(value, radix, ~0ull, negative);
    return sal_crt_detail::ToTextSecure(magnitude, negative, radix, out, size);
}
inline errno_t _ui64tow_s(unsigned long long value, wchar_t* out, size_t size, int radix)
{
    return sal_crt_detail::ToTextSecure(value, false, radix, out, size);
}
inline errno_t _ui64toa_s(unsigned long long value, char* out, size_t size, int radix)
{
    return sal_crt_detail::ToTextSecure(value, false, radix, out, size);
}
template <size_t N> inline errno_t _itow_s(int value, wchar_t (&out)[N], int radix) { return _itow_s(value, out, N, radix); }
template <size_t N> inline errno_t _itoa_s(int value, char (&out)[N], int radix) { return _itoa_s(value, out, N, radix); }
template <size_t N> inline errno_t _ui64tow_s(unsigned long long value, wchar_t (&out)[N], int radix) { return _ui64tow_s(value, out, N, radix); }
template <size_t N> inline errno_t _i64tow_s(long long value, wchar_t (&out)[N], int radix) { return _i64tow_s(value, out, N, radix); }

#ifndef STRUNCATE
#define STRUNCATE 80
#endif
namespace sal_crt_detail
{
template <typename Char> inline size_t Length(const Char* s)
{
    size_t n = 0;
    while (s[n] != 0)
        n++;
    return n;
}
template <typename Char> inline errno_t Copy(Char* dst, size_t size, const Char* src)
{
    if (dst == nullptr || size == 0)
        return EINVAL;
    if (src == nullptr)
    {
        dst[0] = 0;
        return EINVAL;
    }
    const size_t n = Length(src);
    if (n >= size)
    {
        dst[0] = 0;
        return ERANGE;
    }
    std::memcpy(dst, src, (n + 1) * sizeof(Char));
    return 0;
}
template <typename Char> inline errno_t Append(Char* dst, size_t size, const Char* src)
{
    if (dst == nullptr || size == 0)
        return EINVAL;
    size_t used = 0;
    while (used < size && dst[used] != 0)
        used++;
    if (used == size || src == nullptr)
    {
        dst[0] = 0;
        return EINVAL;
    }
    const size_t n = Length(src);
    if (used + n >= size)
    {
        dst[0] = 0;
        return ERANGE;
    }
    std::memcpy(dst + used, src, (n + 1) * sizeof(Char));
    return 0;
}
template <typename Char> inline errno_t CopyN(Char* dst, size_t size, const Char* src, size_t count)
{
    if (dst == nullptr || size == 0)
        return EINVAL;
    if (src == nullptr)
    {
        dst[0] = 0;
        return count == 0 ? 0 : EINVAL;
    }
    size_t n = 0;
    while (n < count && src[n] != 0)
        n++;
    if (count == _TRUNCATE && n >= size)
    {
        std::memcpy(dst, src, (size - 1) * sizeof(Char));
        dst[size - 1] = 0;
        return STRUNCATE;
    }
    if (n >= size)
    {
        dst[0] = 0;
        return ERANGE;
    }
    std::memcpy(dst, src, n * sizeof(Char));
    dst[n] = 0;
    return 0;
}
}

inline errno_t strcpy_s(char* dst, size_t size, const char* src) { return sal_crt_detail::Copy(dst, size, src); }
inline errno_t wcscpy_s(wchar_t* dst, size_t size, const wchar_t* src) { return sal_crt_detail::Copy(dst, size, src); }
inline errno_t strcat_s(char* dst, size_t size, const char* src) { return sal_crt_detail::Append(dst, size, src); }
inline errno_t wcscat_s(wchar_t* dst, size_t size, const wchar_t* src) { return sal_crt_detail::Append(dst, size, src); }
inline errno_t strncpy_s(char* dst, size_t size, const char* src, size_t count) { return sal_crt_detail::CopyN(dst, size, src, count); }
inline errno_t wcsncpy_s(wchar_t* dst, size_t size, const wchar_t* src, size_t count) { return sal_crt_detail::CopyN(dst, size, src, count); }
template <size_t N> inline errno_t strcpy_s(char (&dst)[N], const char* src) { return strcpy_s(dst, N, src); }
template <size_t N> inline errno_t wcscpy_s(wchar_t (&dst)[N], const wchar_t* src) { return wcscpy_s(dst, N, src); }
template <size_t N> inline errno_t strcat_s(char (&dst)[N], const char* src) { return strcat_s(dst, N, src); }
template <size_t N> inline errno_t wcscat_s(wchar_t (&dst)[N], const wchar_t* src) { return wcscat_s(dst, N, src); }
template <size_t N> inline errno_t strncpy_s(char (&dst)[N], const char* src, size_t count) { return strncpy_s(dst, N, src, count); }
template <size_t N> inline errno_t wcsncpy_s(wchar_t (&dst)[N], const wchar_t* src, size_t count) { return wcsncpy_s(dst, N, src, count); }
inline errno_t memcpy_s(void* dst, size_t size, const void* src, size_t count)
{
    if (count == 0)
        return 0;
    if (dst == nullptr)
        return EINVAL;
    if (src == nullptr || count > size)
    {
        std::memset(dst, 0, size);
        return src == nullptr ? EINVAL : ERANGE;
    }
    std::memcpy(dst, src, count);
    return 0;
}
inline errno_t memmove_s(void* dst, size_t size, const void* src, size_t count)
{
    if (count == 0)
        return 0;
    if (dst == nullptr || src == nullptr)
        return EINVAL;
    if (count > size)
        return ERANGE;
    std::memmove(dst, src, count);
    return 0;
}
inline size_t wcsnlen_s(const wchar_t* s, size_t max)
{
    if (s == nullptr)
        return 0;
    size_t n = 0;
    while (n < max && s[n] != 0)
        n++;
    return n;
}
inline size_t strnlen_s(const char* s, size_t max)
{
    if (s == nullptr)
        return 0;
    size_t n = 0;
    while (n < max && s[n] != 0)
        n++;
    return n;
}

inline int _vsnwprintf_s(wchar_t* buffer, size_t size, size_t count, const wchar_t* format, va_list args)
{
    return sal_crt_detail::FormatSecure(buffer, size, count, format, args);
}
inline int _vsnprintf_s(char* buffer, size_t size, size_t count, const char* format, va_list args)
{
    return sal_crt_detail::FormatSecure(buffer, size, count, format, args);
}
inline int vswprintf_s(wchar_t* buffer, size_t size, const wchar_t* format, va_list args)
{
    return sal_crt_detail::FormatSecure(buffer, size, _TRUNCATE, format, args);
}
inline int vsprintf_s(char* buffer, size_t size, const char* format, va_list args)
{
    return sal_crt_detail::FormatSecure(buffer, size, _TRUNCATE, format, args);
}
inline int _snwprintf_s(wchar_t* buffer, size_t size, size_t count, const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = _vsnwprintf_s(buffer, size, count, format, args);
    va_end(args);
    return r;
}
inline int _snprintf_s(char* buffer, size_t size, size_t count, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = _vsnprintf_s(buffer, size, count, format, args);
    va_end(args);
    return r;
}
inline int swprintf_s(wchar_t* buffer, size_t size, const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = vswprintf_s(buffer, size, format, args);
    va_end(args);
    return r;
}
inline int sprintf_s(char* buffer, size_t size, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = vsprintf_s(buffer, size, format, args);
    va_end(args);
    return r;
}
template <size_t N> inline int _snwprintf_s(wchar_t (&buffer)[N], size_t count, const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = _vsnwprintf_s(buffer, N, count, format, args);
    va_end(args);
    return r;
}
template <size_t N> inline int _snprintf_s(char (&buffer)[N], size_t count, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = _vsnprintf_s(buffer, N, count, format, args);
    va_end(args);
    return r;
}
template <size_t N> inline int swprintf_s(wchar_t (&buffer)[N], const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = vswprintf_s(buffer, N, format, args);
    va_end(args);
    return r;
}
template <size_t N> inline int sprintf_s(char (&buffer)[N], const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = vsprintf_s(buffer, N, format, args);
    va_end(args);
    return r;
}
inline int _vsnwprintf(wchar_t* buffer, size_t count, const wchar_t* format, va_list args)
{
    va_list copy;
    va_copy(copy, args);
    const int needed = sal_crt_detail::Measure(format, copy);
    va_end(copy);
    if (needed < 0)
        return -1;
    std::vector<wchar_t> full(size_t(needed) + 1);
    sal_crt_detail::Format(full.data(), full.size(), format, args);
    const size_t n = size_t(needed) < count ? size_t(needed) + 1 : count;
    std::memcpy(buffer, full.data(), n * sizeof(wchar_t));
    return size_t(needed) <= count ? needed : -1;
}
inline int _vsnprintf(char* buffer, size_t count, const char* format, va_list args)
{
    va_list copy;
    va_copy(copy, args);
    const int needed = sal_crt_detail::Measure(format, copy);
    va_end(copy);
    if (needed < 0)
        return -1;
    std::vector<char> full(size_t(needed) + 1);
    sal_crt_detail::Format(full.data(), full.size(), format, args);
    const size_t n = size_t(needed) < count ? size_t(needed) + 1 : count;
    std::memcpy(buffer, full.data(), n);
    return size_t(needed) <= count ? needed : -1;
}
inline int _snwprintf(wchar_t* buffer, size_t count, const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = _vsnwprintf(buffer, count, format, args);
    va_end(args);
    return r;
}
inline int _snprintf(char* buffer, size_t count, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = _vsnprintf(buffer, count, format, args);
    va_end(args);
    return r;
}
inline int _vscwprintf(const wchar_t* format, va_list args) { return sal_crt_detail::Measure(format, args); }
inline int _vscprintf(const char* format, va_list args) { return sal_crt_detail::Measure(format, args); }
inline int _scwprintf(const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = _vscwprintf(format, args);
    va_end(args);
    return r;
}
inline int _scprintf(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = _vscprintf(format, args);
    va_end(args);
    return r;
}
inline int SalSwprintf(wchar_t* buffer, size_t count, const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    const int r = sal_crt_detail::Format(buffer, count, format, args);
    va_end(args);
    return r;
}
inline int SalVswprintf(wchar_t* buffer, size_t count, const wchar_t* format, va_list args)
{
    return sal_crt_detail::Format(buffer, count, format, args);
}
#define swprintf SalSwprintf
#define vswprintf SalVswprintf

#ifdef __APPLE__
#include <malloc/malloc.h>
#else
#include <malloc.h>
#endif
#include <unistd.h>

namespace sal_crt_detail
{
inline std::string Utf8(const wchar_t* text)
{
    std::string out;
    for (; text != nullptr && *text != 0; text++)
    {
        const unsigned c = unsigned(*text);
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
    return out;
}
inline std::string Mode(const wchar_t* mode)
{
    std::string out;
    for (; mode != nullptr && *mode != 0 && *mode != L','; mode++)
        if (std::wcschr(L"rwa+bx", *mode) != nullptr)
            out += char(*mode);
    return out;
}
}

inline FILE* _wfopen(const wchar_t* path, const wchar_t* mode)
{
    return std::fopen(sal_crt_detail::Utf8(path).c_str(), sal_crt_detail::Mode(mode).c_str());
}
inline errno_t _wfopen_s(FILE** file, const wchar_t* path, const wchar_t* mode)
{
    if (file == nullptr)
        return EINVAL;
    *file = _wfopen(path, mode);
    return *file != nullptr ? 0 : errno;
}
inline errno_t fopen_s(FILE** file, const char* path, const char* mode)
{
    if (file == nullptr)
        return EINVAL;
    *file = std::fopen(path, mode);
    return *file != nullptr ? 0 : errno;
}
inline int _getpid() { return int(::getpid()); }
inline struct tm* _gmtime32(const int32_t* time)
{
    const time_t t = time_t(*time);
    return std::gmtime(&t);
}
#ifdef __APPLE__
inline size_t _msize(void* block) { return ::malloc_size(block); }
#else
inline size_t _msize(void* block) { return ::malloc_usable_size(block); }
#endif
#ifndef _alloca
#define _alloca alloca
#endif

inline unsigned short _byteswap_ushort(unsigned short v) { return __builtin_bswap16(v); }
inline unsigned long _byteswap_ulong(unsigned long v) { return (unsigned long)__builtin_bswap32(uint32_t(v)); }
inline unsigned long long _byteswap_uint64(unsigned long long v) { return __builtin_bswap64(v); }
inline unsigned char _BitScanForward(unsigned long* index, unsigned long mask)
{
    if (mask == 0)
        return 0;
    *index = (unsigned long)__builtin_ctzl(mask);
    return 1;
}
inline unsigned char _BitScanReverse(unsigned long* index, unsigned long mask)
{
    if (mask == 0)
        return 0;
    *index = (unsigned long)(sizeof(unsigned long) * 8 - 1 - __builtin_clzl(mask));
    return 1;
}
inline unsigned int _rotl(unsigned int v, int s) { return (v << (s & 31)) | (v >> ((32 - s) & 31)); }
inline unsigned int _rotr(unsigned int v, int s) { return (v >> (s & 31)) | (v << ((32 - s) & 31)); }
inline void __cpuid(int info[4], int function)
{
#if defined(__x86_64__) || defined(__i386__)
    __asm__ __volatile__("cpuid" : "=a"(info[0]), "=b"(info[1]), "=c"(info[2]), "=d"(info[3]) : "a"(function), "c"(0));
#else
    info[0] = info[1] = info[2] = info[3] = 0;
    (void)function;
#endif
}

#define _NORMAL_BLOCK 1
#define _CLIENT_BLOCK 4
#define _CRTDBG_ALLOC_MEM_DF 0x01
#define _CRTDBG_CHECK_ALWAYS_DF 0x04
#define _CRTDBG_LEAK_CHECK_DF 0x20
#define _CRTDBG_REPORT_FLAG (-1)
struct _CrtMemState
{
    int unused;
};
typedef int (*_CRT_REPORT_HOOK)(int, char*, int*);
inline int _CrtCheckMemory() { return 1; }
inline int _CrtSetDbgFlag(int) { return 0; }
inline void _CrtMemCheckpoint(_CrtMemState*) {}
inline int _CrtMemDifference(_CrtMemState*, const _CrtMemState*, const _CrtMemState*) { return 0; }
inline void _CrtMemDumpAllObjectsSince(const _CrtMemState*) {}
inline void _CrtMemDumpStatistics(const _CrtMemState*) {}
inline int _CrtDumpMemoryLeaks() { return 0; }
inline long _CrtSetBreakAlloc(long) { return 0; }
inline _CRT_REPORT_HOOK _CrtSetReportHook(_CRT_REPORT_HOOK) { return nullptr; }
inline void* _malloc_dbg(size_t size, int, const char*, int) { return std::malloc(size); }
inline void _free_dbg(void* block, int) { std::free(block); }

#include <new>
typedef int (*_PNH)(size_t);
namespace sal_crt_detail
{
inline _PNH& NewHandler()
{
    static _PNH handler = nullptr;
    return handler;
}
inline void CallNewHandler()
{
    _PNH handler = NewHandler();
    if (handler == nullptr || handler(0) == 0)
        throw std::bad_alloc();
}
}
inline _PNH _set_new_handler(_PNH handler)
{
    const _PNH previous = sal_crt_detail::NewHandler();
    sal_crt_detail::NewHandler() = handler;
    std::set_new_handler(handler != nullptr ? sal_crt_detail::CallNewHandler : nullptr);
    return previous;
}
inline int _set_new_mode(int) { return 0; }
#endif
