// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalLocale.h"

#ifdef _WIN32
extern "C" __declspec(dllimport) int __stdcall StrCmpLogicalW(const wchar_t* psz1, const wchar_t* psz2);
extern "C" __declspec(dllimport) wchar_t* __stdcall StrStrIW(const wchar_t* pszFirst, const wchar_t* pszSrch);
#pragma comment(lib, "shlwapi.lib")

inline int SalStrCmp(const wchar_t* a, const wchar_t* b) { return ::lstrcmpW(a, b); }
inline int SalStrCmp(const char* a, const char* b) { return ::lstrcmpA(a, b); }
inline int SalStrCmpI(const wchar_t* a, const wchar_t* b) { return ::lstrcmpiW(a, b); }
inline int SalStrCmpI(const char* a, const char* b) { return ::lstrcmpiA(a, b); }
inline int SalCompareString(LCID locale, DWORD flags, const wchar_t* a, int na, const wchar_t* b, int nb)
{
    return ::CompareStringW(locale, flags, a, na, b, nb);
}
inline int SalCompareStringA(LCID locale, DWORD flags, const char* a, int na, const char* b, int nb)
{
    return ::CompareStringA(locale, flags, a, na, b, nb);
}
inline int SalCompareStringOrdinal(const wchar_t* a, int na, const wchar_t* b, int nb, BOOL ignoreCase)
{
    return ::CompareStringOrdinal(a, na, b, nb, ignoreCase);
}
inline wchar_t* SalCharUpper(wchar_t* textOrChar) { return ::CharUpperW(textOrChar); }
inline wchar_t* SalCharLower(wchar_t* textOrChar) { return ::CharLowerW(textOrChar); }
inline char* SalCharUpperA(char* textOrChar) { return ::CharUpperA(textOrChar); }
inline char* SalCharLowerA(char* textOrChar) { return ::CharLowerA(textOrChar); }
inline DWORD SalCharUpperBuff(wchar_t* text, DWORD length) { return ::CharUpperBuffW(text, length); }
inline DWORD SalCharLowerBuff(wchar_t* text, DWORD length) { return ::CharLowerBuffW(text, length); }
inline DWORD SalCharUpperBuffA(char* text, DWORD length) { return ::CharUpperBuffA(text, length); }
inline BOOL SalIsCharAlpha(wchar_t c) { return ::IsCharAlphaW(c); }
inline BOOL SalIsCharAlphaNumeric(wchar_t c) { return ::IsCharAlphaNumericW(c); }
inline wchar_t* SalCharNext(const wchar_t* p) { return ::CharNextW(p); }
inline wchar_t* SalCharPrev(const wchar_t* start, const wchar_t* p) { return ::CharPrevW(start, p); }
inline char* SalCharNextA(const char* p) { return ::CharNextA(p); }
inline char* SalCharPrevA(const char* start, const char* p) { return ::CharPrevA(start, p); }
inline int SalLCMapString(LCID locale, DWORD flags, const wchar_t* src, int n, wchar_t* dst, int capacity)
{
    return ::LCMapStringW(locale, flags, src, n, dst, capacity);
}
inline int SalLCMapStringEx(const wchar_t* localeName, DWORD flags, const wchar_t* src, int n, wchar_t* dst,
                            int capacity, void* versionInfo, void* reserved, LPARAM sortHandle)
{
    return ::LCMapStringEx(localeName, flags, src, n, dst, capacity, (LPNLSVERSIONINFO)versionInfo, reserved,
                           sortHandle);
}
inline int SalFoldString(DWORD flags, const wchar_t* src, int n, wchar_t* dst, int capacity)
{
    return ::FoldStringW(flags, src, n, dst, capacity);
}
inline BOOL SalGetStringType(DWORD infoType, const wchar_t* src, int n, WORD* types)
{
    return ::GetStringTypeW(infoType, src, n, types);
}
inline int SalStrCmpLogical(const wchar_t* a, const wchar_t* b) { return ::StrCmpLogicalW(a, b); }
inline const wchar_t* SalStrStrI(const wchar_t* text, const wchar_t* needle) { return ::StrStrIW(text, needle); }
inline wchar_t* SalStrStrI(wchar_t* text, const wchar_t* needle) { return ::StrStrIW(text, needle); }
#else
#include <clocale>
#include <cstdint>
#include <cwctype>
#include <locale.h>
#include <wctype.h>
#ifdef __APPLE__
#include <xlocale.h>
#endif

typedef intptr_t LPARAM;
#define CSTR_LESS_THAN 1
#define CSTR_EQUAL 2
#define CSTR_GREATER_THAN 3
#define NORM_IGNORENONSPACE 0x00000002u
#define NORM_IGNORESYMBOLS 0x00000004u
#define SORT_STRINGSORT 0x00001000u
#define LINGUISTIC_IGNORECASE 0x00000010u
#define LCMAP_LOWERCASE 0x00000100u
#define LCMAP_UPPERCASE 0x00000200u
#define LOCALE_NAME_USER_DEFAULT nullptr
#define MAP_COMPOSITE 0x00000040u
#define MAP_PRECOMPOSED 0x00000020u
#define CT_CTYPE1 0x00000001u
#define CT_CTYPE2 0x00000002u
#define C1_UPPER 0x0001
#define C1_LOWER 0x0002
#define C1_DIGIT 0x0004
#define C1_SPACE 0x0008
#define C1_PUNCT 0x0010
#define C1_CNTRL 0x0020
#define C1_BLANK 0x0040
#define C1_XDIGIT 0x0080
#define C1_ALPHA 0x0100
#define C1_DEFINED 0x0200
#define C3_NONSPACING 0x0001
#define C3_DIACRITIC 0x0002
#define C3_SYMBOL 0x0008
#define C3_ALPHA 0x8000

namespace sal_text_detail
{
inline wchar_t Upper(wchar_t c) { return wchar_t(std::towupper(wint_t(c))); }
inline wchar_t Lower(wchar_t c) { return wchar_t(std::towlower(wint_t(c))); }
inline char UpperA(char c) { return (c >= 'a' && c <= 'z') ? char(c - 'a' + 'A') : c; }
inline char LowerA(char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; }
template <typename Char> inline int Length(const Char* s, int n)
{
    if (n >= 0)
        return n;
    int len = 0;
    while (s[len] != 0)
        len++;
    return len;
}
template <typename Char, typename Fold>
inline int Compare(const Char* a, int na, const Char* b, int nb, Fold fold)
{
    na = Length(a, na);
    nb = Length(b, nb);
    for (int i = 0; i < na && i < nb; i++)
    {
        const auto ca = fold(a[i]);
        const auto cb = fold(b[i]);
        if (ca != cb)
            return ca < cb ? CSTR_LESS_THAN : CSTR_GREATER_THAN;
    }
    return na == nb ? CSTR_EQUAL : (na < nb ? CSTR_LESS_THAN : CSTR_GREATER_THAN);
}
inline bool IsSingleChar(const void* p) { return (uintptr_t(p) >> 16) == 0; }
}

inline int SalCompareString(LCID, DWORD flags, const wchar_t* a, int na, const wchar_t* b, int nb)
{
    if (flags & (NORM_IGNORECASE | LINGUISTIC_IGNORECASE))
        return sal_text_detail::Compare(a, na, b, nb, [](wchar_t c) { return uint32_t(sal_text_detail::Lower(c)); });
    return sal_text_detail::Compare(a, na, b, nb, [](wchar_t c) { return uint32_t(c); });
}
inline int SalCompareStringA(LCID, DWORD flags, const char* a, int na, const char* b, int nb)
{
    if (flags & (NORM_IGNORECASE | LINGUISTIC_IGNORECASE))
        return sal_text_detail::Compare(a, na, b, nb, [](char c) { return unsigned(uint8_t(sal_text_detail::LowerA(c))); });
    return sal_text_detail::Compare(a, na, b, nb, [](char c) { return unsigned(uint8_t(c)); });
}
inline int SalCompareStringOrdinal(const wchar_t* a, int na, const wchar_t* b, int nb, BOOL ignoreCase)
{
    if (ignoreCase)
        return sal_text_detail::Compare(a, na, b, nb, [](wchar_t c) { return uint32_t(sal_text_detail::Upper(c)); });
    return sal_text_detail::Compare(a, na, b, nb, [](wchar_t c) { return uint32_t(c); });
}
inline int SalStrCmp(const wchar_t* a, const wchar_t* b) { return SalCompareString(0, 0, a, -1, b, -1) - CSTR_EQUAL; }
inline int SalStrCmp(const char* a, const char* b) { return SalCompareStringA(0, 0, a, -1, b, -1) - CSTR_EQUAL; }
inline int SalStrCmpI(const wchar_t* a, const wchar_t* b)
{
    return SalCompareString(0, NORM_IGNORECASE, a, -1, b, -1) - CSTR_EQUAL;
}
inline int SalStrCmpI(const char* a, const char* b)
{
    return SalCompareStringA(0, NORM_IGNORECASE, a, -1, b, -1) - CSTR_EQUAL;
}

inline DWORD SalCharUpperBuff(wchar_t* text, DWORD length)
{
    for (DWORD i = 0; i < length; i++)
        text[i] = sal_text_detail::Upper(text[i]);
    return length;
}
inline DWORD SalCharLowerBuff(wchar_t* text, DWORD length)
{
    for (DWORD i = 0; i < length; i++)
        text[i] = sal_text_detail::Lower(text[i]);
    return length;
}
inline DWORD SalCharUpperBuffA(char* text, DWORD length)
{
    for (DWORD i = 0; i < length; i++)
        text[i] = sal_text_detail::UpperA(text[i]);
    return length;
}
inline wchar_t* SalCharUpper(wchar_t* textOrChar)
{
    if (sal_text_detail::IsSingleChar(textOrChar))
        return reinterpret_cast<wchar_t*>(uintptr_t(sal_text_detail::Upper(wchar_t(uintptr_t(textOrChar)))));
    for (wchar_t* p = textOrChar; *p != 0; p++)
        *p = sal_text_detail::Upper(*p);
    return textOrChar;
}
inline wchar_t* SalCharLower(wchar_t* textOrChar)
{
    if (sal_text_detail::IsSingleChar(textOrChar))
        return reinterpret_cast<wchar_t*>(uintptr_t(sal_text_detail::Lower(wchar_t(uintptr_t(textOrChar)))));
    for (wchar_t* p = textOrChar; *p != 0; p++)
        *p = sal_text_detail::Lower(*p);
    return textOrChar;
}
inline char* SalCharUpperA(char* textOrChar)
{
    if (sal_text_detail::IsSingleChar(textOrChar))
        return reinterpret_cast<char*>(uintptr_t(uint8_t(sal_text_detail::UpperA(char(uintptr_t(textOrChar))))));
    for (char* p = textOrChar; *p != 0; p++)
        *p = sal_text_detail::UpperA(*p);
    return textOrChar;
}
inline char* SalCharLowerA(char* textOrChar)
{
    if (sal_text_detail::IsSingleChar(textOrChar))
        return reinterpret_cast<char*>(uintptr_t(uint8_t(sal_text_detail::LowerA(char(uintptr_t(textOrChar))))));
    for (char* p = textOrChar; *p != 0; p++)
        *p = sal_text_detail::LowerA(*p);
    return textOrChar;
}
namespace sal_text_detail
{
inline locale_t UnicodeCharacters()
{
    static const locale_t characters = [] {
        for (const char* name : {"C.UTF-8", "UTF-8", "en_US.UTF-8"})
            if (const locale_t found = newlocale(LC_CTYPE_MASK, name, locale_t(0)))
                return found;
        return locale_t(0);
    }();
    return characters;
}
}
inline BOOL SalIsCharAlpha(wchar_t c)
{
    const locale_t unicode = sal_text_detail::UnicodeCharacters();
    return (unicode != locale_t(0) ? iswalpha_l(wint_t(c), unicode) : std::iswalpha(wint_t(c))) ? TRUE : FALSE;
}
inline BOOL SalIsCharAlphaNumeric(wchar_t c)
{
    const locale_t unicode = sal_text_detail::UnicodeCharacters();
    return (unicode != locale_t(0) ? iswalnum_l(wint_t(c), unicode) : std::iswalnum(wint_t(c))) ? TRUE : FALSE;
}
inline wchar_t* SalCharNext(const wchar_t* p) { return const_cast<wchar_t*>(*p != 0 ? p + 1 : p); }
inline wchar_t* SalCharPrev(const wchar_t* start, const wchar_t* p) { return const_cast<wchar_t*>(p > start ? p - 1 : start); }
inline char* SalCharNextA(const char* p) { return const_cast<char*>(*p != 0 ? p + 1 : p); }
inline char* SalCharPrevA(const char* start, const char* p) { return const_cast<char*>(p > start ? p - 1 : start); }

inline int SalLCMapStringEx(const wchar_t*, DWORD flags, const wchar_t* src, int n, wchar_t* dst, int capacity,
                            void*, void*, LPARAM)
{
    if ((flags & ~(LCMAP_UPPERCASE | LCMAP_LOWERCASE)) != 0 || (flags & LCMAP_UPPERCASE && flags & LCMAP_LOWERCASE))
        return 0;
    const bool terminated = n < 0;
    const int length = sal_text_detail::Length(src, n) + (terminated ? 1 : 0);
    if (capacity == 0)
        return length;
    if (dst == nullptr || capacity < length)
        return 0;
    for (int i = 0; i < length; i++)
        dst[i] = flags & LCMAP_UPPERCASE ? sal_text_detail::Upper(src[i])
                 : flags & LCMAP_LOWERCASE ? sal_text_detail::Lower(src[i])
                                           : src[i];
    return length;
}
inline int SalLCMapString(LCID, DWORD flags, const wchar_t* src, int n, wchar_t* dst, int capacity)
{
    return SalLCMapStringEx(nullptr, flags, src, n, dst, capacity, nullptr, nullptr, 0);
}
inline int SalFoldString(DWORD, const wchar_t* src, int n, wchar_t* dst, int capacity)
{
    return SalLCMapStringEx(nullptr, 0, src, n, dst, capacity, nullptr, nullptr, 0);
}
inline BOOL SalGetStringType(DWORD infoType, const wchar_t* src, int n, WORD* types)
{
    n = sal_text_detail::Length(src, n);
    for (int i = 0; i < n; i++)
    {
        const wint_t c = wint_t(src[i]);
        WORD t = 0;
        if (infoType == CT_CTYPE1)
        {
            t |= std::iswupper(c) ? C1_UPPER : 0;
            t |= std::iswlower(c) ? C1_LOWER : 0;
            t |= std::iswdigit(c) ? C1_DIGIT : 0;
            t |= std::iswspace(c) ? C1_SPACE : 0;
            t |= std::iswpunct(c) ? C1_PUNCT : 0;
            t |= std::iswcntrl(c) ? C1_CNTRL : 0;
            t |= std::iswblank(c) ? C1_BLANK : 0;
            t |= std::iswxdigit(c) ? C1_XDIGIT : 0;
            t |= std::iswalpha(c) ? C1_ALPHA : 0;
            t |= c != 0 ? C1_DEFINED : 0;
        }
        else if (infoType == CT_CTYPE3)
        {
            const bool combining = (c >= 0x0300 && c <= 0x036F) || (c >= 0x1AB0 && c <= 0x1AFF) ||
                                   (c >= 0x1DC0 && c <= 0x1DFF) || (c >= 0x20D0 && c <= 0x20FF) ||
                                   (c >= 0xFE20 && c <= 0xFE2F);
            t |= combining ? (C3_NONSPACING | C3_DIACRITIC) : 0;
            t |= std::iswalpha(c) ? C3_ALPHA : 0;
            t |= std::iswpunct(c) ? C3_SYMBOL : 0;
        }
        else if (infoType != CT_CTYPE2)
            return FALSE;
        types[i] = t;
    }
    return TRUE;
}
inline int SalStrCmpLogical(const wchar_t* a, const wchar_t* b)
{
    while (*a != 0 && *b != 0)
    {
        if (std::iswdigit(wint_t(*a)) && std::iswdigit(wint_t(*b)))
        {
            while (*a == L'0')
                a++;
            while (*b == L'0')
                b++;
            const wchar_t* ea = a;
            const wchar_t* eb = b;
            while (std::iswdigit(wint_t(*ea)))
                ea++;
            while (std::iswdigit(wint_t(*eb)))
                eb++;
            if (ea - a != eb - b)
                return ea - a < eb - b ? -1 : 1;
            for (; a < ea; a++, b++)
                if (*a != *b)
                    return *a < *b ? -1 : 1;
            continue;
        }
        const wchar_t ca = sal_text_detail::Lower(*a);
        const wchar_t cb = sal_text_detail::Lower(*b);
        if (ca != cb)
            return ca < cb ? -1 : 1;
        a++;
        b++;
    }
    return *a == 0 ? (*b == 0 ? 0 : -1) : 1;
}
inline const wchar_t* SalStrStrI(const wchar_t* text, const wchar_t* needle)
{
    const int n = sal_text_detail::Length(needle, -1);
    for (const wchar_t* p = text; *p != 0; p++)
        if (SalCompareString(0, NORM_IGNORECASE, p, sal_text_detail::Length(p, -1) < n ? -1 : n, needle, n) == CSTR_EQUAL)
            return p;
    return n == 0 ? text : nullptr;
}
inline wchar_t* SalStrStrI(wchar_t* text, const wchar_t* needle)
{
    return const_cast<wchar_t*>(SalStrStrI(static_cast<const wchar_t*>(text), needle));
}
#endif
