// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "wmobile_topindex_core.h"

#include <cwchar>

namespace wmobile
{

namespace
{

size_t LengthWithoutTrailingSeparator(const wchar_t* path)
{
    size_t len = wcslen(path);
    if (len > 0 && path[len - 1] == L'\\')
        len--;
    return len;
}

size_t ParentLength(const wchar_t* path)
{
    const wchar_t* s = path + wcslen(path);
    if (s > path && *(s - 1) == L'\\')
        s--;
    if (s == path)
        return 0;
    if (s > path && *s == L'\\')
        s--;
    while (s > path && *s != L'\\')
        s--;
    return (size_t)(s - path);
}

}

TopIndexMemory::TopIndexMemory(PathCompareN compare)
    : m_compare(compare), m_count(0)
{
}

void TopIndexMemory::Clear()
{
    m_path.clear();
    m_count = 0;
}

void TopIndexMemory::Push(const wchar_t* path, int topIndex)
{
    if (path == nullptr)
        return;

    bool isChild = false;
    size_t length = wcslen(path);
    if (length > 0 && path[length - 1] == L'\\')
        length--;
    if (length != 0)
    {
        const size_t parent = ParentLength(path);
        const size_t remembered = LengthWithoutTrailingSeparator(m_path.c_str());
        isChild = parent == remembered &&
                  (parent == 0 || m_compare(path, m_path.c_str(), parent) == 0);
    }

    if (isChild)
    {
        if (m_count == kTopIndexMemSize)
        {
            for (int i = 0; i < kTopIndexMemSize - 1; i++)
                m_indexes[i] = m_indexes[i + 1];
            m_count--;
        }
        m_indexes[m_count++] = topIndex;
    }
    else
    {
        m_count = 1;
        m_indexes[0] = topIndex;
    }

    m_path = path;
}

bool TopIndexMemory::FindAndPop(const wchar_t* path, int& topIndex)
{
    if (path == nullptr)
    {
        Clear();
        return false;
    }

    const size_t asked = LengthWithoutTrailingSeparator(path);
    const size_t remembered = LengthWithoutTrailingSeparator(m_path.c_str());

    if (asked != remembered || (asked != 0 && m_compare(path, m_path.c_str(), asked) != 0))
    {
        Clear();
        return false;
    }

    if (m_count <= 0)
    {
        Clear();
        return false;
    }

    m_path.resize(ParentLength(m_path.c_str()));
    topIndex = m_indexes[--m_count];
    return true;
}

}
