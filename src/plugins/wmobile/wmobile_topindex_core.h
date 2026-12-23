// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <string>

namespace wmobile
{

using PathCompareN = int (*)(const wchar_t* a, const wchar_t* b, size_t count);

constexpr int kTopIndexMemSize = 50;

class TopIndexMemory
{
public:
    explicit TopIndexMemory(PathCompareN compare);

    void Clear();

    void Push(const wchar_t* path, int topIndex);

    bool FindAndPop(const wchar_t* path, int& topIndex);

    const wchar_t* RememberedPath() const { return m_path.c_str(); }
    int Depth() const { return m_count; }

private:
    PathCompareN m_compare;
    std::wstring m_path;
    int m_indexes[kTopIndexMemSize];
    int m_count;
};

}
