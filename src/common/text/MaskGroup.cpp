// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// MaskGroup - see MaskGroup.h. Compiles without the native core (no precomp.h).

#include "MaskGroup.h"

#include <cwchar>

void MaskPrepareInto(wchar_t* mask, const wchar_t* src)
{
    wchar_t* begMask = mask;
    wchar_t lastChar = 0;
    while (*src == L' ') // spaces at the beginning
        src++;
    while (*src != 0)
    {
        if (*src == L'*' && lastChar == L'*')
            src++; // "**" -> "*"
        else if (*src == L'?' && lastChar == L'*') // "*?" -> "?*"
        {
            *(mask - 1) = L'?';
            *mask++ = L'*';
            src++;
        }
        else
            *mask++ = (lastChar = *src++);
    }
    while (mask > begMask && *(mask - 1) == L' ') // spaces at the end
        mask--;
    *mask = 0;
}

bool MaskAgree(const wchar_t* filename, const wchar_t* mask, bool hasExtension, bool extendedMode,
               const MaskFolds& folds)
{
    while (*filename != 0)
    {
        if (*mask == 0)
            return false; // the mask is too short
        const bool agree = folds.foldChar(*filename) == folds.foldChar(*mask) || *mask == L'?' ||
                           (extendedMode && *mask == L'#' && *filename >= L'0' && *filename <= L'9');
        if (agree)
        {
            filename++;
            mask++;
        }
        else if (*mask == L'*') // any run of characters, the empty one too
        {
            mask++;
            while (*filename != 0)
            {
                if (MaskAgree(filename, mask, hasExtension, extendedMode, folds))
                    return true; // the rest of the mask matches
                filename++;
            }
            break; // the end of the name
        }
        else
            return false;
    }
    if (*mask == L'*')
        mask++; // a '*' after the name stands for ""
    if (!hasExtension && *mask == L'.') // a name without an extension still matches "*.*"
        return *(mask + 1) == 0 || (*(mask + 1) == L'*' && *(mask + 2) == 0);
    return *mask == 0;
}

bool MaskGroup::Prepare(const std::wstring& masks, bool extendedMode, int& errorPos)
{
    items_.clear();
    extendedMode_ = extendedMode;
    const wchar_t* const begin = masks.c_str();
    const wchar_t* s = begin;
    std::wstring maskStore(masks.size() + 1, L'\0'), bufStore(masks.size() + 1, L'\0');
    wchar_t* maskBuf = &maskStore[0];
    wchar_t* buf = &bufStore[0];
    int excludePos = -1; // set: the masks after it exclude
    for (;;)
    {
        // one mask: up to ';' (";;" is a literal ';'), '|' or a character no name can hold
        wchar_t* mask = maskBuf;
        while (*s != 0 && *s > 31 && *s != L'\\' && *s != L'/' && *s != L'<' && *s != L'>' && *s != L':' &&
               *s != L'"')
        {
            if (*s == L'|')
                break;
            if (*s == L';')
            {
                if (*(s + 1) == L';')
                    s++;
                else
                    break;
            }
            *mask++ = *s++;
        }
        *mask = 0;
        if (*s != 0 && *s != L';' && (*s != L'|' || excludePos != -1)) // '|' may come once
        {
            errorPos = static_cast<int>(s - begin);
            return false;
        }
        while (--mask >= maskBuf && *mask <= L' ')
            ;
        *(mask + 1) = 0;
        mask = maskBuf;
        while (*mask != 0 && *mask <= L' ')
            mask++;
        if (*mask != 0)
        {
            MaskPrepareInto(buf, mask);
            if (buf[0] != 0)
            {
                Item item;
                item.mask = buf;
                item.exclude = excludePos != -1;
                const size_t l = item.mask.size() + 1;
                if (item.mask == L"*" || item.mask == L"*.*")
                    item.optimize = OptimizeAll;
                else if (l > 3 && buf[0] == L'*' && buf[1] == L'.') // "*.ext"
                {
                    const wchar_t* iter = buf + 2;
                    while (*iter != 0 && *iter != L'*' && *iter != L'?' && *iter != L'.' && !(extendedMode && *iter == L'#'))
                        iter++;
                    if (*iter == 0)
                        item.optimize = OptimizeExtension;
                }
                if (item.exclude)
                    items_.insert(items_.begin(), std::move(item));
                else
                    items_.push_back(std::move(item));
            }
        }
        if (*s == 0)
        {
            if (excludePos != -1 && (items_.empty() || !items_[0].exclude))
            {
                errorPos = excludePos; // '|' with no mask after it
                return false;
            }
            return true;
        }
        if (*s == L'|')
        {
            if (items_.empty()) // nothing before '|': every name, then the exclusions
            {
                Item all;
                all.mask = L"*";
                all.optimize = OptimizeAll;
                items_.push_back(all);
            }
            excludePos = static_cast<int>(s - begin);
        }
        s++;
    }
}

bool MaskGroup::Agree(const wchar_t* fileName, const wchar_t* fileExt, const MaskFolds& folds) const
{
    if (fileExt == nullptr)
    {
        const size_t len = wcslen(fileName);
        fileExt = fileName + len;
        while (--fileExt >= fileName && *fileExt != L'.')
            ;
        fileExt = fileExt < fileName ? fileName + len : fileExt + 1; // ".cvspass" has an extension
    }
    const wchar_t* ext = fileExt;
    if (*ext == 0 && *fileName == L'.' && *(ext - 1) != L'.') // ".cvspass" given without its extension; ".." has none
        ext = fileName + 1;
    for (const Item& item : items_)
    {
        bool match;
        if (item.optimize == OptimizeAll)
            match = true;
        else if (item.optimize == OptimizeExtension)
            match = folds.compareNoCase(ext, item.mask.c_str() + 2) == 0;
        else
            match = MaskAgree(fileName, item.mask.c_str(), *fileExt != 0, extendedMode_, folds);
        if (match)
            return !item.exclude;
    }
    return false;
}
