// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <list>
#include <string>
#include <utility>

template <class Char>
Char* RetainBoundedText(std::basic_string<Char>&& text)
{
    static thread_local std::list<std::basic_string<Char>> values;
    static thread_local size_t retained = 0;
    retained += text.size() + 1;
    values.emplace_back(std::move(text));

    const size_t retentionBudget = 10000;
    const size_t minRetained = 16;
    while (retained > retentionBudget && values.size() > minRetained)
    {
        retained -= values.front().size() + 1;
        values.pop_front();
    }
    return values.back().data();
}
