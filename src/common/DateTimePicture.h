// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

struct DateTimePictureValue
{
    int year = 0, month = 0, day = 0;
    int hour = 0, minute = 0, second = 0;
};

inline bool FormatDateTimePicture(const std::wstring& picture, const DateTimePictureValue& v, const std::wstring& am,
                                  const std::wstring& pm, std::wstring& out)
{
    out.clear();
    auto number = [&out](int value, bool twoDigits) {
        if (twoDigits && value < 10)
            out += L'0';
        out += std::to_wstring(value);
    };
    for (size_t i = 0; i < picture.size();)
    {
        const wchar_t c = picture[i];
        if (c == L'\'')
        {
            size_t j = i + 1;
            for (; j < picture.size(); j++)
            {
                if (picture[j] == L'\'')
                {
                    if (j + 1 < picture.size() && picture[j + 1] == L'\'')
                    {
                        out += L'\'';
                        j++;
                        continue;
                    }
                    break;
                }
                out += picture[j];
            }
            i = j + 1;
            continue;
        }
        size_t count = 1;
        while (i + count < picture.size() && picture[i + count] == c)
            count++;
        switch (c)
        {
        case L'd':
            if (count > 2)
                return false;
            number(v.day, count == 2);
            break;
        case L'M':
            if (count > 2)
                return false;
            number(v.month, count == 2);
            break;
        case L'y':
            if (count >= 3)
                out += std::to_wstring(v.year);
            else
                number(v.year % 100, true);
            break;
        case L'g':
            return false;
        case L'h':
            number(v.hour % 12 == 0 ? 12 : v.hour % 12, count >= 2);
            break;
        case L'H':
            number(v.hour, count >= 2);
            break;
        case L'm':
            number(v.minute, count >= 2);
            break;
        case L's':
            number(v.second, count >= 2);
            break;
        case L't':
        {
            const std::wstring& designator = v.hour < 12 ? am : pm;
            if (count == 1)
            {
                if (!designator.empty())
                    out += designator[0];
            }
            else
                out += designator;
            break;
        }
        default:
            out.append(count, c);
            break;
        }
        i += count;
    }
    return true;
}
