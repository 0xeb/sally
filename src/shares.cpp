// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include <lm.h>

#include "common/SalGetFullName.h"    // SalGetFullNameW
#include "common/SalPathWide.h"       // SalPathAddBackslashW

//****************************************************************************
//
// CSharesItem
//

CSharesItem::CSharesItem(const wchar_t* localPath, const wchar_t* remoteName, const wchar_t* comment)
{
    Cleanup();

    if (localPath != NULL && localPath[0] != 0 && localPath[1] == L':')
    {
        std::wstring buff(localPath);
        SalPathAddBackslashW(buff);       // in case it's just L"c:", so that root is created
        if (SalGetFullNameW(buff))        // root "c:\\", others without '\\' at the end
        {
            LocalPathW = buff;
            RemoteNameW = remoteName != NULL ? remoteName : L"";
            CommentW = comment != NULL ? comment : L"";

            const size_t slash = LocalPathW.find_last_of(L'\\');
            if (slash == std::wstring::npos || slash + 1 >= LocalPathW.length())
                LocalNameOffsetW = 0; // root path; npos is just for safety, but can never occur
            else
                LocalNameOffsetW = slash + 1;
        }
        else
            TRACE_E("Unexpected path (1) in CSharesItem::CSharesItem()");
    }
    else
        TRACE_E("Unexpected path (2) in CSharesItem::CSharesItem()");
}

CSharesItem::~CSharesItem()
{
    // Nothing to release: the three std::wstrings own their storage.
    // Destroy() existed only to free the deleted second mirror's malloc'd copies.
}

void CSharesItem::Cleanup()
{
    LocalPathW.clear();
    RemoteNameW.clear();
    CommentW.clear();
    LocalNameOffsetW = 0;
}

//****************************************************************************
//
// CShares
//

/* Share loading section */

void CShares::Refresh()
{
    CS.Enter();
    Wanted.DestroyMembers();
    Data.DestroyMembers();

    std::vector<NetworkShareEntry> shares;
    DWORD res;
    try
    {
        res = gNetworkResources->EnumShares(shares);
    }
    catch (const std::bad_alloc&)
    {
        res = ERROR_NOT_ENOUGH_MEMORY;
    }
    if (res == ERROR_SUCCESS)
    {
        for (const NetworkShareEntry& share : shares)
        {
            // we don't want special shares because Explorer doesn't show them
            BOOL include = share.type == 0;
            if (!SubsetOnly && share.type == 0x80000000) // special
                include = TRUE;
            // The share fields are wide (NetShareEnum has no ANSI form) and go in unmodified:
            // a share whose name or path the code page cannot spell still matches its real
            // directory (share overlay in the panel) and Copy UNC Name builds an openable path.
            if (include && !share.name.empty() && !share.path.empty())
            {
                // adding the shared path to the Data array
                CSharesItem* item = new CSharesItem(share.path.c_str(), share.name.c_str(), share.remark.c_str());
                if (item != NULL && item->IsGood())
                {
                    Data.Add(item);
                    if (Data.IsGood())
                        item = NULL; // successfully added
                    else
                    {
                        delete item;
                        Data.ResetState();
                        Data.DestroyMembers();
                        break; // error, no point continuing with enum
                    }
                }
                if (item != NULL)
                    delete item;
            }
        }
    }
    else
        TRACE_IW(L"Error getting shares: (" << res << L") " << GetErrorTextOwned(res).c_str());
    CS.Leave();
}

CShares::CShares(BOOL subsetOnly)
    : Data(10, 10), Wanted(10, 10, dtNoDelete)
{
    SubsetOnly = subsetOnly;
}

CShares::~CShares()
{
}

BOOL CShares::GetWantedIndexW(const wchar_t* name, int& index)
{
    if (Wanted.Count == 0)
    {
        index = 0;
        return FALSE;
    }

    int l = 0, r = Wanted.Count - 1, m;
    while (1)
    {
        m = (l + r) / 2;
        const wchar_t* hw = Wanted[m]->GetLocalNameW();
        int res = StrICmpW(hw, name);
        if (res == 0) // found
        {
            index = m;
            return TRUE;
        }
        else
        {
            if (res > 0)
            {
                if (l == r || l > m - 1) // not found
                {
                    index = m; // should be at this position
                    return FALSE;
                }
                r = m - 1;
            }
            else
            {
                if (l == r) // not found
                {
                    index = m + 1; // should be after this position
                    return FALSE;
                }
                l = m + 1;
            }
        }
    }
}

void CShares::PrepareSearchW(const wchar_t* path)
{
    CS.Enter();
    // empty the Wanted array
    Wanted.DestroyMembers();

    // add only those shares that lie on the requested path
    std::wstring buff(path != NULL ? path : L"");
    if (!buff.empty())              // if searching for shares from this_computer we must not append backslash
        SalPathAddBackslashW(buff); // we want backslash at the end
    int pathLen = (int)buff.length();

    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CSharesItem* item = Data[i];
        int itemNameLen = (int)item->LocalNameOffsetW;
        if (pathLen == itemNameLen && StrNICmpW(item->LocalPathW.c_str(), buff.c_str(), itemNameLen) == 0)
        {
            int index;
            if (!GetWantedIndexW(item->GetLocalNameW(), index)) // add matching share to Wanted array only if not already there
            {
                Wanted.Insert(index, item);
            }
        }
    }
    CS.Leave();
}

BOOL CShares::SearchW(const wchar_t* name)
{
    CS.Enter();
    int index;
    BOOL ret = GetWantedIndexW(name, index);
    CS.Leave();
    return ret;
}

BOOL CShares::GetUNCPathW(const wchar_t* path, std::wstring& uncPath)
{
    CS.Enter();
    const std::wstring original(path != NULL ? path : L"");
    std::wstring buff(original);
    SalPathAddBackslashW(buff); // we want backslash at the end

    int longestIndex = -1; // index into Data array where the longest matching share is located

    int i;
    for (i = 0; i < Data.Count; i++)
    {
        CSharesItem* item = Data[i];
        int itemNameLen = (int)item->LocalPathW.length();
        if (StrNICmpW(buff.c_str(), item->LocalPathW.c_str(), itemNameLen) == 0)
        {
            // look for the longest possible share that still matches the requested 'path'
            if (longestIndex == -1 || (int)Data[longestIndex]->LocalPathW.length() < itemNameLen)
                longestIndex = i;
        }
    }
    if (longestIndex != -1)
    {
        CSharesItem* item = Data[longestIndex];
        // insert the name of our computer
        std::wstring computer; // empty if the name cannot be read
        if (!gEnvironment->GetComputerName(computer).success)
            computer.clear();
        std::wstring unc = L"\\\\";
        unc += computer;
        unc += L'\\';
        // append the share name
        unc += item->RemoteNameW;
        SalPathAddBackslashW(unc); // we want backslash at the end
        // from the original path, append directories from the share onwards
        if (item->LocalPathW.length() < original.length())
        {
            const wchar_t* s = original.c_str() + item->LocalPathW.length();
            if (*s == L'\\')
                s++; // skip any backslash
            unc += s;
        }
        if (!SalGetFullNameW(unc)) // root "c:\\", others without '\\' at the end
        {
            TRACE_E("Unexpected path in CSharesItem::GetUNCPathW()");
            CS.Leave();
            return FALSE;
        }

        uncPath = unc;
        CS.Leave();
        return TRUE;
    }
    else
    {
        CS.Leave();
        return FALSE;
    }
}

BOOL CShares::GetItemW(int index, const wchar_t** localPath, const wchar_t** remoteName, const wchar_t** comment)
{
    CS.Enter();
    if (index < 0 || index >= Data.Count)
    {
        TRACE_E("CShares::GetItemW index=" << index);
        CS.Leave();
        return FALSE;
    }
    CSharesItem* item = Data[index];
    if (localPath != NULL)
        *localPath = item->LocalPathW.c_str();
    if (remoteName != NULL)
        *remoteName = item->RemoteNameW.c_str();
    if (comment != NULL)
        *comment = item->CommentW.c_str();
    CS.Leave();
    return TRUE;
}
