// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

template <typename Icmp>
inline int CompareExtInfoNames(const wchar_t* leftName, bool leftIsDir, int leftItemNumber,
                               const wchar_t* rightName, bool rightIsDir, int rightItemNumber,
                               bool unix, Icmp icmp)
{
    if (leftIsDir)
    {
        if (rightIsDir)
        {
            int ret = unix ? wcscmp(leftName, rightName) : icmp(leftName, rightName);
            return ret ? ret : (leftItemNumber < rightItemNumber ? -1 : (leftItemNumber == rightItemNumber ? 0 : 1));
        }
        return -1;
    }
    if (rightIsDir)
        return 1;

    int ret = wcscmp(leftName, rightName);
    return ret ? ret : (leftItemNumber < rightItemNumber ? -1 : (leftItemNumber == rightItemNumber ? 0 : 1));
}

template <typename Icmp>
inline int CompareSearchName(const wchar_t* name, const wchar_t* candidateName, bool respectCase, Icmp icmp)
{
    return respectCase ? wcscmp(name, candidateName) : icmp(name, candidateName);
}
