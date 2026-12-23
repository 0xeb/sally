// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <string>

namespace sally::tasks
{
enum class TaskCommand
{
    Highlight = 1,
    Break = 2,
    Terminate = 3,
};

struct TaskProcess
{
    int pid = 0;
    std::uint64_t start = 0;
    std::uint64_t order = 0;
};

inline constexpr std::uint64_t RequestValidMs = 5000;

inline std::wstring TaskLineText(const std::wstring& format, const std::wstring& currentSuffix, int pid,
                                 const std::wstring& date, const std::wstring& time, bool current)
{
    std::wstring out;
    size_t argument = 0;
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'%' && i + 1 < format.size() && (format[i + 1] == L'd' || format[i + 1] == L's'))
        {
            const std::wstring values[] = {std::to_wstring(pid), date, time, current ? currentSuffix : std::wstring()};
            if (argument < 4)
                out += values[argument++];
            i++;
        }
        else
            out += format[i];
    }
    return out;
}

inline int TaskLinePid(const std::wstring& line)
{
    if (line.size() <= 4)
        return 0;
    int pid = 0;
    for (size_t i = 4; i < line.size() && line[i] >= L'0' && line[i] <= L'9'; i++)
        pid = pid * 10 + (line[i] - L'0');
    return pid;
}
}
