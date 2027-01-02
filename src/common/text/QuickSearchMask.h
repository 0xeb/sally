// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

inline bool QuickSearchIsWildChar(wchar_t ch)
{
    return ch == L'/' || ch == L'\\' || ch == L'<';
}

inline std::wstring QuickSearchPrepareMask(const wchar_t* src)
{
    std::wstring mask;
    wchar_t lastChar = 0;
    while (*src != 0)
    {
        if (QuickSearchIsWildChar(*src))
        {
            if (lastChar == L'/')
                src++;
            else
            {
                src++;
                mask.push_back(lastChar = L'/');
            }
        }
        else
        {
            lastChar = *src++;
            mask.push_back(lastChar);
        }
    }
    if (!mask.empty() && mask.back() == L'/')
        mask.pop_back();
    return mask;
}

namespace quick_search_detail
{
inline bool Agree(const wchar_t* filename, bool hasExtension, const wchar_t* filenameBase, const wchar_t* mask,
                  bool wholeString, int& offset, wchar_t (*foldChar)(wchar_t))
{
    while (*filename != 0)
    {
        if (!wholeString && *mask == 0)
        {
            offset = static_cast<int>(filename - filenameBase);
            return true;
        }
        if (foldChar(*filename) == foldChar(*mask))
        {
            filename++;
            mask++;
        }
        else if (*mask == L'/')
        {
            mask++;
            while (*filename != 0)
            {
                if (Agree(filename, hasExtension, filenameBase, mask, wholeString, offset, foldChar))
                    return true;
                filename++;
            }
            break;
        }
        else
            return false;
    }
    if (*mask == 0 || (!hasExtension && *mask == L'.' && *(mask + 1) == 0))
    {
        offset = static_cast<int>(filename - filenameBase);
        return true;
    }
    return false;
}
}

inline bool QuickSearchAgree(const wchar_t* filename, bool hasExtension, const wchar_t* mask, bool wholeString,
                             int& offset, wchar_t (*foldChar)(wchar_t))
{
    offset = 0;
    return quick_search_detail::Agree(filename, hasExtension, filename, mask, wholeString, offset, foldChar);
}
