// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Quick search's mask, toolkit-neutral (masks.cpp's IsQSWildChar, PrepareQSMask, AgreeQSMask):
// what the user typed matched against a name from its start, case folded one character at a time
// by the caller's fold (native: FoldCharW; the Qt panes: the platform's). '/' stands for any run
// of characters (like '*' in a standard mask); '\' and '<' are typed for it too.

#include <string>

// A wildcard standing for '*': a character not allowed in file names, and easy to type (the '<'
// on the German keyboard; its backslash needs AltGr+\)
inline bool QuickSearchIsWildChar(wchar_t ch)
{
    return ch == L'/' || ch == L'\\' || ch == L'<';
}

// The typed text as the matcher takes it: every wildcard a '/', runs of them one, a trailing one
// dropped (it means nothing here)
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
            return true; // the end of the mask: 'offset' is how far it reaches into the name
        }
        if (foldChar(*filename) == foldChar(*mask))
        {
            filename++;
            mask++;
        }
        else if (*mask == L'/') // '/' stands for a run of characters (maybe none)
        {
            mask++;
            while (*filename != 0)
            {
                if (Agree(filename, hasExtension, filenameBase, mask, wholeString, offset, foldChar))
                    return true; // the rest of the mask matches
                filename++;
            }
            break; // the end of the name
        }
        else
            return false;
    }
    // the whole name matched: a dot ending the mask is tolerated for a name without an extension
    if (*mask == 0 || (!hasExtension && *mask == L'.' && *(mask + 1) == 0))
    {
        offset = static_cast<int>(filename - filenameBase);
        return true;
    }
    return false;
}
} // namespace quick_search_detail

// Whether 'filename' matches the prepared 'mask' from its start (the whole name with
// 'wholeString'); 'offset' is where the match ended in the name
inline bool QuickSearchAgree(const wchar_t* filename, bool hasExtension, const wchar_t* mask, bool wholeString,
                             int& offset, wchar_t (*foldChar)(wchar_t))
{
    offset = 0;
    return quick_search_detail::Agree(filename, hasExtension, filename, mask, wholeString, offset, foldChar);
}
