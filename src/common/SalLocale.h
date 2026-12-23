// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <string>

#ifdef _WIN32
inline int SalGetDateFormat(LCID locale, DWORD flags, const SYSTEMTIME* date, const wchar_t* format,
                            wchar_t* out, int capacity)
{
    return ::GetDateFormatW(locale, flags, date, format, out, capacity);
}
inline int SalGetTimeFormat(LCID locale, DWORD flags, const SYSTEMTIME* time, const wchar_t* format,
                            wchar_t* out, int capacity)
{
    return ::GetTimeFormatW(locale, flags, time, format, out, capacity);
}
inline int SalGetNumberFormat(LCID locale, DWORD flags, const wchar_t* value, const NUMBERFMTW* format,
                              wchar_t* out, int capacity)
{
    return ::GetNumberFormatW(locale, flags, value, format, out, capacity);
}
inline int SalGetLocaleInfo(LCID locale, LCTYPE type, wchar_t* out, int capacity)
{
    return ::GetLocaleInfoW(locale, type, out, capacity);
}
inline WORD SalGetUserDefaultUILanguage() { return ::GetUserDefaultUILanguage(); }
#else
#include <clocale>
#include <cstring>
#include <cwchar>
#include <string>

typedef DWORD LCID;
typedef DWORD LCTYPE;
typedef struct _numberfmtW
{
    unsigned NumDigits;
    unsigned LeadingZero;
    unsigned Grouping;
    wchar_t* lpDecimalSep;
    wchar_t* lpThousandSep;
    unsigned NegativeOrder;
} NUMBERFMTW;
#define LOCALE_SYSTEM_DEFAULT 0x0800u
#define LOCALE_INVARIANT 0x007Fu
#define DATE_SHORTDATE 0x1u
#define DATE_LONGDATE 0x2u
#define TIME_NOMINUTESORSECONDS 0x1u
#define TIME_NOSECONDS 0x2u
#define TIME_NOTIMEMARKER 0x4u
#define TIME_FORCE24HOURFORMAT 0x8u
#define LOCALE_ILZERO 0x12u
#define LOCALE_IDIGITS 0x11u
#define LOCALE_INEGNUMBER 0x1010u
#define LOCALE_SDECIMAL 0x0Eu
#define LOCALE_STHOUSAND 0x0Fu
#define LOCALE_SGROUPING 0x10u
#define LOCALE_SSHORTDATE 0x1Fu
#define LOCALE_SLONGDATE 0x20u
#define LOCALE_STIMEFORMAT 0x1003u
#define LOCALE_SLANGUAGE 0x2u
#define LOCALE_SENGLANGUAGE 0x1001u
#define LOCALE_SABBREVLANGNAME 0x3u
#define LOCALE_IDEFAULTANSICODEPAGE 0x1004u

#include "SalTimeConvert.h"

namespace sal_locale_detail
{
inline int Deliver(const std::wstring& text, wchar_t* out, int capacity)
{
    const int needed = int(text.size()) + 1;
    if (capacity == 0)
        return needed;
    if (out == nullptr || capacity < needed)
        return 0;
    std::wmemcpy(out, text.c_str(), size_t(needed));
    return needed;
}
inline std::wstring Number(unsigned value, int width)
{
    std::wstring digits = std::to_wstring(value);
    while (int(digits.size()) < width)
        digits.insert(digits.begin(), L'0');
    return digits;
}
inline const wchar_t* MonthName(int month, bool abbreviated)
{
    static const wchar_t* full[] = {L"January", L"February", L"March", L"April", L"May", L"June", L"July",
                                    L"August", L"September", L"October", L"November", L"December"};
    static const wchar_t* shortNames[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul",
                                          L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    return month >= 1 && month <= 12 ? (abbreviated ? shortNames : full)[month - 1] : L"";
}
inline const wchar_t* DayName(int day, bool abbreviated)
{
    static const wchar_t* full[] = {L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday"};
    static const wchar_t* shortNames[] = {L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat"};
    return day >= 0 && day <= 6 ? (abbreviated ? shortNames : full)[day] : L"";
}
inline std::wstring Render(const wchar_t* picture, const SYSTEMTIME& t, bool forceTwentyFour, bool noMarker)
{
    std::wstring out;
    for (const wchar_t* p = picture; *p != 0;)
    {
        const wchar_t c = *p;
        if (c == L'\'')
        {
            p++;
            while (*p != 0)
            {
                if (*p == L'\'')
                {
                    if (p[1] == L'\'')
                    {
                        out += L'\'';
                        p += 2;
                        continue;
                    }
                    p++;
                    break;
                }
                out += *p++;
            }
            continue;
        }
        int run = 0;
        while (p[run] == c)
            run++;
        switch (c)
        {
        case L'd':
            out += run == 1 ? Number(t.wDay, 1) : run == 2 ? Number(t.wDay, 2) : DayName(t.wDayOfWeek, run == 3);
            break;
        case L'M':
            out += run == 1 ? Number(t.wMonth, 1) : run == 2 ? Number(t.wMonth, 2) : MonthName(t.wMonth, run == 3);
            break;
        case L'y':
            out += run <= 2 ? Number(t.wYear % 100, run) : Number(t.wYear, 4);
            break;
        case L'H':
            out += Number(t.wHour, run >= 2 ? 2 : 1);
            break;
        case L'h':
        {
            const unsigned hour = forceTwentyFour ? t.wHour : (t.wHour % 12 == 0 ? 12 : t.wHour % 12);
            out += Number(hour, run >= 2 ? 2 : 1);
            break;
        }
        case L'm':
            out += Number(t.wMinute, run >= 2 ? 2 : 1);
            break;
        case L's':
            out += Number(t.wSecond, run >= 2 ? 2 : 1);
            break;
        case L't':
            if (!noMarker && !forceTwentyFour)
                out += run == 1 ? (t.wHour < 12 ? L"A" : L"P") : (t.wHour < 12 ? L"AM" : L"PM");
            break;
        case L'g':
            break;
        default:
            out.append(size_t(run), c);
            break;
        }
        p += run;
    }
    return out;
}
inline std::wstring Widen(const char* text)
{
    std::wstring out;
    for (; text != nullptr && *text != 0; text++)
        out += wchar_t(static_cast<unsigned char>(*text));
    return out;
}
inline std::wstring DecimalSeparator()
{
    const std::lconv* conv = std::localeconv();
    const std::wstring sep = Widen(conv != nullptr ? conv->decimal_point : ".");
    return sep.empty() ? L"." : sep;
}
inline std::wstring ThousandSeparator()
{
    const std::lconv* conv = std::localeconv();
    const std::wstring sep = Widen(conv != nullptr ? conv->thousands_sep : ",");
    return sep.empty() ? L"," : sep;
}
inline SYSTEMTIME NowLocal()
{
    SYSTEMTIME now;
    SalGetLocalTime(&now);
    return now;
}
}

inline int SalGetDateFormat(LCID locale, DWORD flags, const SYSTEMTIME* date, const wchar_t* format,
                            wchar_t* out, int capacity)
{
    (void)locale;
    const SYSTEMTIME t = date != nullptr ? *date : sal_locale_detail::NowLocal();
    const wchar_t* picture = format != nullptr ? format : ((flags & DATE_LONGDATE) ? L"dddd, d MMMM yyyy" : L"yyyy-MM-dd");
    return sal_locale_detail::Deliver(sal_locale_detail::Render(picture, t, true, true), out, capacity);
}
inline int SalGetTimeFormat(LCID locale, DWORD flags, const SYSTEMTIME* time, const wchar_t* format,
                            wchar_t* out, int capacity)
{
    (void)locale;
    const SYSTEMTIME t = time != nullptr ? *time : sal_locale_detail::NowLocal();
    const wchar_t* picture = format != nullptr ? format
                             : (flags & TIME_NOMINUTESORSECONDS) ? L"HH"
                             : (flags & TIME_NOSECONDS)          ? L"HH:mm"
                                                                 : L"HH:mm:ss";
    const bool twentyFour = format == nullptr || (flags & TIME_FORCE24HOURFORMAT) != 0;
    return sal_locale_detail::Deliver(
        sal_locale_detail::Render(picture, t, twentyFour, (flags & TIME_NOTIMEMARKER) != 0), out, capacity);
}
inline int SalGetNumberFormat(LCID locale, DWORD flags, const wchar_t* value, const NUMBERFMTW* format,
                              wchar_t* out, int capacity)
{
    (void)locale;
    (void)flags;
    if (value == nullptr)
        return 0;
    std::wstring number(value);
    bool negative = !number.empty() && number[0] == L'-';
    if (negative)
        number.erase(0, 1);
    const size_t point = number.find(L'.');
    std::wstring integer = number.substr(0, point);
    std::wstring fraction = point == std::wstring::npos ? L"" : number.substr(point + 1);
    for (wchar_t c : integer + fraction)
        if (c < L'0' || c > L'9')
            return 0;
    const unsigned digits = format != nullptr ? format->NumDigits : 2;
    const unsigned grouping = format != nullptr ? format->Grouping : 3;
    const std::wstring decimal = format != nullptr && format->lpDecimalSep ? format->lpDecimalSep : sal_locale_detail::DecimalSeparator();
    const std::wstring thousand = format != nullptr && format->lpThousandSep ? format->lpThousandSep : sal_locale_detail::ThousandSeparator();
    fraction.resize(digits, L'0');
    if (integer.empty() && (format == nullptr || format->LeadingZero))
        integer = L"0";
    std::wstring grouped;
    for (size_t i = 0; i < integer.size(); i++)
    {
        if (grouping != 0 && i != 0 && (integer.size() - i) % grouping == 0)
            grouped += thousand;
        grouped += integer[i];
    }
    std::wstring text = grouped + (digits != 0 ? decimal + fraction : L"");
    if (negative)
        text = L"-" + text;
    return sal_locale_detail::Deliver(text, out, capacity);
}
inline int SalGetLocaleInfo(LCID locale, LCTYPE type, wchar_t* out, int capacity)
{
    (void)locale;
    std::wstring value;
    switch (type & 0xFFFFu)
    {
    case LOCALE_SDECIMAL: value = sal_locale_detail::DecimalSeparator(); break;
    case LOCALE_STHOUSAND: value = sal_locale_detail::ThousandSeparator(); break;
    case LOCALE_SGROUPING: value = L"3;0"; break;
    case LOCALE_IDIGITS: value = L"2"; break;
    case LOCALE_ILZERO: value = L"1"; break;
    case LOCALE_INEGNUMBER: value = L"1"; break;
    case LOCALE_SSHORTDATE: value = L"yyyy-MM-dd"; break;
    case LOCALE_SLONGDATE: value = L"dddd, d MMMM yyyy"; break;
    case LOCALE_STIMEFORMAT: value = L"HH:mm:ss"; break;
    case LOCALE_SLANGUAGE:
    case LOCALE_SENGLANGUAGE: value = L"English"; break;
    case LOCALE_SABBREVLANGNAME: value = L"ENU"; break;
    case LOCALE_IDEFAULTANSICODEPAGE: value = L"65001"; break;
    default: return 0;
    }
    return sal_locale_detail::Deliver(value, out, capacity);
}
inline WORD SalGetUserDefaultUILanguage() { return 0x0409; }
#endif

inline std::wstring SalUserLocaleText(LCTYPE type, const wchar_t* fallback)
{
    const int required = SalGetLocaleInfo(LOCALE_USER_DEFAULT, type, NULL, 0);
    if (required <= 1)
        return std::wstring(fallback);
    std::wstring value(static_cast<size_t>(required), L'\0');
    const int written = SalGetLocaleInfo(LOCALE_USER_DEFAULT, type, &value[0], required);
    if (written <= 1)
        return std::wstring(fallback);
    value.resize(static_cast<size_t>(written - 1));
    return value;
}
