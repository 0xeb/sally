// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cwctype>
#include <string>
#include <vector>

enum class DateTimeFieldKind
{
    Literal,
    Year4,
    Year2,
    Month,
    Day,
    Hour12,
    Hour24,
    Minute,
    Second,
    AmPm,
    MonthName,
    Name,
};

struct DateTimeFieldValue
{
    int year = 2000, month = 1, day = 1, hour = 0, minute = 0, second = 0;
};

struct DateTimeField
{
    DateTimeFieldKind kind = DateTimeFieldKind::Literal;
    std::wstring text;
};

inline DateTimeFieldValue DateTimeFieldProbe()
{
    return DateTimeFieldValue{2033, 11, 22, 13, 44, 55};
}

inline int DateTimeMonthLength(int month, int year)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12)
        return 31;
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return month == 2 && leap ? 29 : days[month - 1];
}

inline bool DateTimeFieldValid(const DateTimeFieldValue& v)
{
    if (v.month < 1 || v.month > 12 || v.day < 1 || v.day > DateTimeMonthLength(v.month, v.year) || v.hour < 0 ||
        v.hour > 23 || v.minute < 0 || v.minute > 59 || v.second < 0 || v.second > 59 || v.year > 9999)
        return false;
    return 10000 * v.year + 100 * v.month + v.day >= 17520914;
}

namespace date_time_fields_detail
{
inline int Kind(wchar_t c)
{
    return c >= L'0' && c <= L'9' ? 0 : std::iswalpha(static_cast<wint_t>(c)) ? 1 : 2;
}

inline std::vector<std::wstring> Runs(const std::wstring& text)
{
    std::vector<std::wstring> runs;
    for (size_t i = 0; i < text.size();)
    {
        size_t j = i;
        while (j < text.size() && Kind(text[j]) == Kind(text[i]))
            j++;
        runs.push_back(text.substr(i, j - i));
        i = j;
    }
    return runs;
}
}

inline DateTimeFieldValue DateTimeFieldMonthProbe()
{
    return DateTimeFieldValue{2033, 10, 25, 13, 44, 55};
}

inline std::vector<DateTimeField> DateTimeFieldsOf(const std::wstring& shown, const std::wstring& probe, bool time,
                                                   const std::wstring& monthProbe = std::wstring())
{
    using namespace date_time_fields_detail;
    const std::vector<std::wstring> runs = Runs(shown), probes = Runs(probe), months = Runs(monthProbe);
    std::vector<DateTimeField> fields;
    for (size_t i = 0; i < runs.size(); i++)
    {
        DateTimeField field;
        field.text = runs[i];
        const wchar_t first = runs[i][0];
        if (Kind(first) == 1)
            field.kind = time                                                         ? DateTimeFieldKind::AmPm
                         : i < probes.size() && i < months.size() && probes[i] != months[i] ? DateTimeFieldKind::MonthName
                                                                                            : DateTimeFieldKind::Name;
        else if (Kind(first) == 0)
        {
            const std::wstring p = i < probes.size() ? probes[i] : std::wstring();
            int n = 0;
            for (wchar_t c : p)
                n = c >= L'0' && c <= L'9' ? n * 10 + (c - L'0') : n;
            field.kind = n == 2033 ? DateTimeFieldKind::Year4
                         : n == 33 ? DateTimeFieldKind::Year2
                         : n == 11 ? DateTimeFieldKind::Month
                         : n == 22 ? DateTimeFieldKind::Day
                         : n == 13 ? DateTimeFieldKind::Hour24
                         : n == 1  ? DateTimeFieldKind::Hour12
                         : n == 44 ? DateTimeFieldKind::Minute
                         : n == 55 ? DateTimeFieldKind::Second
                                   : DateTimeFieldKind::Literal;
        }
        fields.push_back(field);
    }
    return fields;
}

inline int DateTimeFieldMove(const std::vector<DateTimeField>& fields, int select, int direction)
{
    const int count = static_cast<int>(fields.size());
    if (count == 0)
        return select;
    int at = select < 0 ? (direction > 0 ? -1 : count) : select;
    for (int step = 0; step < count; step++)
    {
        at = (at + direction + count) % count;
        if (fields[static_cast<size_t>(at)].kind != DateTimeFieldKind::Literal)
            return at;
    }
    return select;
}

inline int DateTimeFieldMaxChars(DateTimeFieldKind kind, const std::wstring& entered)
{
    if (kind == DateTimeFieldKind::Year4)
        return 4;
    if ((kind == DateTimeFieldKind::Hour12 || kind == DateTimeFieldKind::Hour24) && entered.size() == 1 && entered[0] >= L'3')
        return 1;
    return 2;
}

inline bool DateTimeFieldApply(DateTimeFieldKind kind, const std::wstring& entered, DateTimeFieldValue& value)
{
    if (entered.empty())
        return false;
    DateTimeFieldValue v = value;
    int n = 0;
    for (wchar_t c : entered)
        n = n * 10 + (c - L'0');
    bool clampDay = false;
    switch (kind)
    {
    case DateTimeFieldKind::Year2:
        v.year = v.year - v.year % 100 + n;
        clampDay = true;
        break;
    case DateTimeFieldKind::Year4:
        v.year = n;
        clampDay = true;
        break;
    case DateTimeFieldKind::Month:
        v.month = n;
        clampDay = true;
        break;
    case DateTimeFieldKind::Day: v.day = n; break;
    case DateTimeFieldKind::Hour12:
        if (n >= 24)
            n -= 20;
        if (n >= 13)
            v.hour = n;
        else if (n != 0)
            v.hour = value.hour >= 12 ? (n == 12 ? 12 : n + 12) : (n == 12 ? 0 : n);
        break;
    case DateTimeFieldKind::Hour24: v.hour = n; break;
    case DateTimeFieldKind::Minute: v.minute = n; break;
    case DateTimeFieldKind::Second: v.second = n; break;
    case DateTimeFieldKind::AmPm:
    {
        const wchar_t c = entered[0];
        if ((c == L'a' || c == L'A') && v.hour >= 12)
            v.hour -= 12;
        else if ((c == L'p' || c == L'P') && v.hour < 12)
            v.hour += 12;
        break;
    }
    default: return false;
    }
    if (clampDay && v.month >= 1 && v.month <= 12 && v.day > DateTimeMonthLength(v.month, v.year))
        v.day = DateTimeMonthLength(v.month, v.year);
    if (!DateTimeFieldValid(v))
        return false;
    value = v;
    return true;
}

inline void DateTimeFieldStep(DateTimeFieldKind kind, int delta, DateTimeFieldValue& v)
{
    auto wrap = [](int value, int d, int lo, int hi) {
        value += d;
        return value < lo ? hi : value > hi ? lo : value;
    };
    switch (kind)
    {
    case DateTimeFieldKind::Year2:
    case DateTimeFieldKind::Year4:
        v.year = v.year + delta > 9999 ? 9999 : v.year + delta < 1752 ? 1752 : v.year + delta;
        if (v.day > DateTimeMonthLength(v.month, v.year))
            v.day = DateTimeMonthLength(v.month, v.year);
        break;
    case DateTimeFieldKind::Month:
    case DateTimeFieldKind::MonthName:
        v.month = wrap(v.month, delta, 1, 12);
        v.day = wrap(v.day, 0, 1, DateTimeMonthLength(v.month, v.year));
        break;
    case DateTimeFieldKind::Day:
    case DateTimeFieldKind::Name: v.day = wrap(v.day, delta, 1, DateTimeMonthLength(v.month, v.year)); break;
    case DateTimeFieldKind::AmPm: v.hour = wrap(v.hour, delta * 12, 0, 23); break;
    case DateTimeFieldKind::Hour12:
    case DateTimeFieldKind::Hour24: v.hour = wrap(v.hour, delta, 0, 23); break;
    case DateTimeFieldKind::Minute: v.minute = wrap(v.minute, delta, 0, 59); break;
    case DateTimeFieldKind::Second: v.second = wrap(v.second, delta, 0, 59); break;
    default: break;
    }
    if (10000 * v.year + 100 * v.month + v.day < 17520914)
        v = DateTimeFieldValue{1752, 9, 14, 0, 0, 0};
}
