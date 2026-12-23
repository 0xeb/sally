// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>

// Raw DWORD-wise comparator over the packed sort keys of CIconCache (CIconData::NameAndData)
// and CAssociations (CAssociationData::ExtensionAndData). It is NOT lexicographic (it compares
// four bytes at a time as a little-endian DWORD) -- it is a consistent arbitrary total order,
// which is all the sort and the binary search need, provided both use it. 'lengthBytes' is the
// BYTE length of the first key, derived from wcslen().
//
// The loop reads a whole DWORD AT the end offset too, so for a key of an even number of
// characters it reads the terminator plus one more wchar_t. Stored keys are allocated
// DWORD-aligned with zero padding; LOOKUP keys must come from MakeDwordCompareKey.
inline int CompareDWORDS(const void* p1, const void* p2, int lengthBytes)
{
    const char* s1 = (const char*)p1;
    const char* s2 = (const char*)p2;
    const char* end = s1 + lengthBytes;
    while (s1 <= end)
    {
        std::uint32_t d1, d2;
        std::memcpy(&d1, s1, sizeof(d1));
        std::memcpy(&d2, s2, sizeof(d2));
        //    if ((res = d1 - d2) != 0) return res;  // this doesn't work (try 0x8 and 0x0 in 4-bit numbers)
        if (d1 > d2)
            return 1;
        if (d1 < d2)
            return -1;
        s1 += sizeof(std::uint32_t);
        s2 += sizeof(std::uint32_t);
    }
    return 0;
}

// A lookup key for CIconCache::GetIndex or CAssociations::GetIndex. std::wstring
// guarantees only one wide NUL, so an even-length name left CompareDWORDS reading an
// uninitialized wchar_t past it: the lookup then failed at random and the panel painted the
// generic icon instead of the file's own, changing from one repaint to the next. Two wide NULs
// make that final DWORD zero, as the pre-Unicode code did with *(DWORD*)(name + len) = 0.
inline std::wstring MakeDwordCompareKey(const wchar_t* text, size_t length)
{
    std::wstring key(text, length);
    key.append(2, L'\0');
    return key;
}

inline std::wstring MakeDwordCompareKey(const std::wstring& text)
{
    return MakeDwordCompareKey(text.data(), text.size());
}

// The binary search of CIconCache::GetIndex and CAssociations::GetIndex over their keys sorted with
// CompareDWORDS ('keyAt(i)': the stored key of item i, 0 <= i < count). The lookup key is padded here,
// whatever the caller passed: a plain std::wstring of an even length longer than its inline buffer (an
// extension of 8 characters or more) left the extra wchar_t to whatever the heap held, and the lookup
// failed at random. True with 'index' at the match; false with 'index' where the key belongs.
template <class KeyAt>
bool FindDwordCompareKey(int count, KeyAt keyAt, const wchar_t* name, int& index)
{
    if (count <= 0)
    {
        index = 0;
        return false;
    }
    const std::wstring key = MakeDwordCompareKey(name, std::wcslen(name));
    const int length = (int)((key.size() - 2) * sizeof(wchar_t));
    int l = 0, r = count - 1;
    while (true)
    {
        const int m = (l + r) / 2;
        const int res = CompareDWORDS(keyAt(m), key.c_str(), length);
        if (res == 0)
        {
            index = m;
            return true;
        }
        if (res > 0)
        {
            if (l == r || l > m - 1)
            {
                index = m; // it belongs here
                return false;
            }
            r = m - 1;
        }
        else
        {
            if (l == r)
            {
                index = m + 1; // it belongs after this one
                return false;
            }
            l = m + 1;
        }
    }
}
