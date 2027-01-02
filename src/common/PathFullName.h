// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PathModel.h"
#include "texts.rh2"

#include <cstddef>
#include <cwctype>
#include <functional>
#include <string>

inline bool PathRemovePoints(PathFlavor flavor, std::wstring& path, std::size_t afterRoot)
{
    const wchar_t sep = PathSeparator(flavor);
    auto at = [&path](std::size_t i) -> wchar_t { return i < path.size() ? path[i] : L'\0'; };
    std::size_t d = afterRoot;
    while (at(d) != 0)
    {
        while (at(d) != 0 && at(d) != L'.')
            d++;
        if (at(d) == L'.')
        {
            if (d == afterRoot || (d > afterRoot && path[d - 1] == sep))
            {
                if (at(d + 1) == L'.' && (at(d + 2) == sep || at(d + 2) == 0))
                {
                    std::ptrdiff_t l = static_cast<std::ptrdiff_t>(d) - 1;
                    while (l > static_cast<std::ptrdiff_t>(afterRoot) && path[static_cast<std::size_t>(l) - 1] != sep)
                        l--;
                    if (l < static_cast<std::ptrdiff_t>(afterRoot))
                        return false;
                    const std::size_t from = static_cast<std::size_t>(l);
                    if (at(d + 2) == 0)
                        path.resize(from);
                    else
                        path.erase(from, d + 3 - from);
                    d = from;
                }
                else if (at(d + 1) == sep || at(d + 1) == 0)
                {
                    if (at(d + 1) == 0)
                        path.resize(d);
                    else
                        path.erase(d, 2);
                }
                else
                    d++;
            }
            else
                d++;
        }
    }
    return true;
}

inline int PathFullName(PathFlavor flavor, std::wstring& name, const wchar_t* curDir, std::wstring* nextFocus,
                        bool* callNethood, bool allowRelPathWithSpaces,
                        const std::function<std::wstring(wchar_t)>& defaultDirForDrive)
{
    int err = 0;
    if (flavor == PathFlavor::Posix)
    {
        if (name.empty())
            err = IDS_EMPTYNAMENOTALLOWED;
        else if (name[0] != L'/')
        {
            if (curDir == nullptr)
                err = IDS_INCOMLETEFILENAME;
            else
            {
                if (nextFocus != nullptr && name.find(L'/') == std::wstring::npos)
                    *nextFocus = name;
                std::wstring dir = curDir;
                if (dir.empty() || dir.back() != L'/')
                    dir += L'/';
                name = dir + name;
            }
        }
        std::wstring removed = name;
        if (err == 0 && !PathRemovePoints(flavor, removed, 1))
            err = IDS_PATHISINVALID;
        else if (err == 0)
            name = removed.c_str();
        if (err == 0)
            name = PathTrimTrailingSeparators(flavor, name);
        return err;
    }

    std::size_t rootOffset = 3;
    std::size_t sOff = 0;

    while (sOff < name.length() && name[sOff] >= 1 && name[sOff] <= L' ')
        sOff++;

    if (sOff < name.length() && name[sOff] == L'\\' && sOff + 1 < name.length() && name[sOff + 1] == L'\\')
    {
        if (sOff > 0)
            name.erase(0, sOff);
        sOff = 2;
        if (sOff < name.length() && (name[sOff] == L'.' || name[sOff] == L'?'))
            err = IDS_PATHISINVALID;
        else
        {
            if (sOff >= name.length() || name[sOff] == L'\\')
            {
                if (callNethood != nullptr)
                    *callNethood = (sOff >= name.length());
                err = IDS_SERVERNAMEMISSING;
            }
            else
            {
                while (sOff < name.length() && name[sOff] != L'\\')
                    sOff++;
                if (sOff < name.length() && name[sOff] == L'\\')
                    sOff++;
                if (sOff >= name.length() || name[sOff] == L'\\')
                {
                    if (callNethood != nullptr)
                        *callNethood = (sOff >= name.length()) &&
                                       (sOff < 2 || name[sOff - 1] != L'.' || name[sOff - 2] != L'\\') &&
                                       (sOff < 3 || name[sOff - 1] != L'\\' || name[sOff - 2] != L'.' || name[sOff - 3] != L'\\');
                    err = IDS_SHARENAMEMISSING;
                }
                else
                {
                    while (sOff < name.length() && name[sOff] != L'\\')
                        sOff++;
                    if (sOff < name.length() && name[sOff] == L'\\')
                        sOff++;
                }
            }
        }
    }
    else
    {
        if (sOff < name.length())
        {
            const wchar_t ch = name[sOff];
            if (sOff + 1 < name.length() && name[sOff + 1] == L':')
            {
                if (sOff + 2 < name.length() && name[sOff + 2] == L'\\')
                {
                    if (sOff > 0)
                        name.erase(0, sOff);
                }
                else
                {
                    const std::wstring remainder = name.substr(sOff + 2);
                    const wchar_t lower = static_cast<wchar_t>(std::towlower(ch));
                    if (lower >= L'a' && lower <= L'z')
                    {
                        std::wstring head;
                        if (curDir != nullptr && static_cast<wchar_t>(std::towlower(curDir[0])) == lower)
                            head = curDir;
                        else if (defaultDirForDrive)
                            head = defaultDirForDrive(lower);
                        else
                            head = {ch, L':', L'\\'};
                        if (!head.empty() && head.back() != L'\\')
                            head += L'\\';
                        name = head + remainder;
                    }
                    else
                        err = IDS_INVALIDDRIVE;
                }
            }
            else
            {
                if (curDir != nullptr)
                {
                    if (allowRelPathWithSpaces && sOff < name.length() && name[sOff] != L'\\')
                        sOff = 0;
                    const std::wstring tail = name.substr(sOff);

                    if (!tail.empty() && tail[0] == L'\\')
                    {
                        const std::wstring dir = curDir;
                        if (dir.length() >= 2 && dir[0] == L'\\' && dir[1] == L'\\')
                        {
                            std::size_t root = 2;
                            while (root < dir.length() && dir[root] != L'\\')
                                root++;
                            root++;
                            while (root < dir.length() && dir[root] != L'\\')
                                root++;
                            name = dir.substr(0, root) + tail;
                            rootOffset = root + 1;
                        }
                        else
                        {
                            name.clear();
                            name += dir[0];
                            name += L':';
                            name += tail;
                        }
                    }
                    else
                    {
                        if (nextFocus != nullptr && tail.find(L'\\') == std::wstring::npos)
                            *nextFocus = tail;
                        std::wstring dir = curDir;
                        if (!dir.empty() && dir.back() != L'\\')
                            dir += L'\\';
                        name = dir + tail;
                    }
                }
                else
                    err = IDS_INCOMLETEFILENAME;
            }
            sOff = rootOffset;
        }
        else
        {
            name.clear();
            err = IDS_EMPTYNAMENOTALLOWED;
        }
    }

    if (err == 0 && sOff <= name.length())
    {
        std::wstring removed = name;
        if (PathRemovePoints(flavor, removed, sOff))
            name = removed.c_str();
        else
            err = IDS_PATHISINVALID;
    }

    if (err == 0)
    {
        const std::size_t l = name.length();
        if (l > 1 && name[1] == L':')
        {
            if (l > 3)
            {
                if (name[l - 1] == L'\\')
                    name.resize(l - 1);
            }
            else
            {
                name.resize(3);
                name[2] = L'\\';
            }
        }
        else if (l >= 7 && name[0] == L'\\' && name[1] == L'\\' && name[2] == L'.' && name[3] == L'\\' &&
                 name[4] != 0 && name[5] == L':')
        {
            if (l > 7)
            {
                if (name[l - 1] == L'\\')
                    name.resize(l - 1);
            }
            else
            {
                name.resize(7);
                name[6] = L'\\';
            }
        }
        else if (l > 0 && name[l - 1] == L'\\')
            name.resize(l - 1);
    }
    return err;
}
